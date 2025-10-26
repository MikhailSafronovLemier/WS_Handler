#include "../../include/handlers/GatewaySettingsHandler.hpp"
#include "../../include/SettingsStorage.hpp"

#include <iostream>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <errno.h>
#include <cstring>
#include <algorithm>
#include <iomanip>
#include <vector>
#include <memory>
#include <thread>
#include <mutex>
#include <queue>
#include <condition_variable>
#include <chrono>
#include <sys/select.h>

/* ---------- COM-переменные ---------- */
static int                                      com_fd = -1;
static std::atomic<bool>                        com_ok{false};
static std::thread                              com_thread;

/* ---------- Очередь для TCP→COM ---------- */
static std::queue<std::vector<uint8_t>>         tx_queue;
static std::mutex                               tx_mtx;
static std::condition_variable                  tx_cv;
static std::atomic<bool>                        tx_ok{false};
static std::thread                              tx_thread;

/* ---------- TCP-класс (без висячих ссылок) ---------- */
class TcpServer {
public:
    explicit TcpServer(uint16_t port)
      : acc(ioc, {boost::asio::ip::make_address("0.0.0.0"), port}) {}

    void start(){
        ioc_th = std::thread([this]{ ioc.run(); });
        do_accept();
    }
    void stop(){
        ioc.stop();
        if(ioc_th.joinable()) ioc_th.join();
    }
    /* публичная рассылка всем клиентам */
    void broadcast(const std::vector<uint8_t>& data){
        std::lock_guard<std::mutex> lk(mtx);
        for(auto& s : clients)
            if(s->is_open())
                s->async_send(boost::asio::buffer(data),
                              [](boost::system::error_code, size_t){});
    }
private:
    boost::asio::io_context                         ioc;
    boost::asio::ip::tcp::acceptor                  acc{ioc};
    std::thread                                     ioc_th;
    std::vector<std::shared_ptr<boost::asio::ip::tcp::socket>> clients;
    std::mutex                                      mtx;

    void do_accept(){
        auto sock = std::make_shared<boost::asio::ip::tcp::socket>(ioc);
        acc.async_accept(*sock, [this, sock](boost::system::error_code ec){
            if(!ec){
                std::lock_guard<std::mutex> lk(mtx);
                clients.push_back(sock);
                std::cout << "TCP client connected\n";
                read_loop(sock);
            }
            do_accept();                 // следующий клиент
        });
    }
    void read_loop(std::shared_ptr<boost::asio::ip::tcp::socket> s){
        auto buf = std::make_shared<std::vector<uint8_t>>(4096);
        s->async_read_some(boost::asio::buffer(*buf),
            [this, s, buf](boost::system::error_code ec, size_t n){
                if(!ec && n){
                    std::vector<uint8_t> data(buf->begin(), buf->begin()+n);

                    /* дамп и постановка в очередь для COM (без смешивания сообщений) */
                    std::cout << "TCP→COM enqueue " << data.size() << " B  ";
                    for(size_t i=0;i<std::min(data.size(),size_t(16));++i)
                        std::cout << std::hex << std::setw(2) << std::setfill('0') << int(data[i]) << ' ';
                    if(data.size()>16) std::cout << "...";
                    std::cout << std::dec << '\n';

                    {
                        std::lock_guard<std::mutex> lk(tx_mtx);
                        tx_queue.push(std::move(data));
                    }
                    tx_cv.notify_one();

                    read_loop(s);               // следующий кусок
                }else{
                    std::lock_guard<std::mutex> lk(mtx);
                    clients.erase(std::remove(clients.begin(),clients.end(),s),clients.end());
                    std::cout << "TCP client gone\n";
                }
            });
    }
};

static std::unique_ptr<TcpServer> g_tcp_srv;   // живёт до вызова stopAllServers()

/* ---------- утилита записи всего буфера в COM ---------- */
static bool write_all_to_com(const uint8_t* data, size_t len, int fd, int timeout_ms = 2000){
    size_t sent = 0;
    while(sent < len){
        ssize_t w = ::write(fd, data + sent, len - sent);
        if(w > 0){
            sent += static_cast<size_t>(w);
            continue;
        }
        if(w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)){
            // ждём, когда fd станет готов к записи
            fd_set wfds;
            FD_ZERO(&wfds);
            FD_SET(fd, &wfds);
            struct timeval tv{};
            tv.tv_sec  = timeout_ms / 1000;
            tv.tv_usec = (timeout_ms % 1000) * 1000;
            int r = select(fd + 1, nullptr, &wfds, nullptr, &tv);
            if(r <= 0){
                std::cerr << "COM write select timeout/error: " << strerror(errno) << '\n';
                return false;
            }
            continue; // пробуем снова
        }
        std::cerr << "COM write error: " << strerror(errno) << '\n';
        return false;
    }
    return true;
}

/* ---------- поток отправки TCP→COM ---------- */
static void tx_worker(){
    while(tx_ok){
        std::vector<uint8_t> msg;
        {
            std::unique_lock<std::mutex> lk(tx_mtx);
            tx_cv.wait(lk, []{ return !tx_ok || !tx_queue.empty(); });
            if(!tx_ok) break;
            msg = std::move(tx_queue.front());
            tx_queue.pop();
        }
        if(com_fd >= 0 && !msg.empty()){
            bool ok = write_all_to_com(msg.data(), msg.size(), com_fd);
            if(!ok){
                std::cerr << "Failed to write message to COM (" << msg.size() << " bytes)\n";
            }
        }
    }
    // дренируем очередь при остановке (опционально — сбрасываем)
    std::lock_guard<std::mutex> lk(tx_mtx);
    std::queue<std::vector<uint8_t>> empty;
    std::swap(tx_queue, empty);
}

/* ---------- COM-функции ---------- */
static bool apply_termios_from_settings(int fd){
    auto& st = SettingsStorage::getInstance();
    int baud = st.getRS232Settings().value("baud_rate", 9600);
    int data_bits = st.getRS232Settings().value("data_bits", 8);
    int stop_bits = st.getRS232Settings().value("stop_bits", 1);
    std::string parity = st.getRS232Settings().value("parity", "none");
    std::string flow = st.getRS232Settings().value("flow_control", "none");

    struct termios tio{};
    if(tcgetattr(fd, &tio) != 0){
        std::cerr << "tcgetattr: " << strerror(errno) << '\n';
        return false;
    }

    cfmakeraw(&tio);
    // скорость
    speed_t spd = B9600;
    switch(baud){
        case 1200: spd = B1200; break;
        case 2400: spd = B2400; break;
        case 4800: spd = B4800; break;
        case 9600: spd = B9600; break;
        case 19200: spd = B19200; break;
        case 38400: spd = B38400; break;
        case 57600: spd = B57600; break;
        case 115200: spd = B115200; break;
#ifdef B230400
        case 230400: spd = B230400; break;
#endif
        default:   spd = B9600; break;
    }
    cfsetispeed(&tio, spd);
    cfsetospeed(&tio, spd);

    // биты данных
    tio.c_cflag &= ~CSIZE;
    switch(data_bits){
        case 5: tio.c_cflag |= CS5; break;
        case 6: tio.c_cflag |= CS6; break;
        case 7: tio.c_cflag |= CS7; break;
        default: tio.c_cflag |= CS8; break;
    }

    // стоп-биты
    if(stop_bits == 2) tio.c_cflag |= CSTOPB; else tio.c_cflag &= ~CSTOPB;

    // чётность
    if(parity == "even"){ tio.c_cflag |= PARENB; tio.c_cflag &= ~PARODD; }
    else if(parity == "odd"){ tio.c_cflag |= PARENB; tio.c_cflag |= PARODD; }
    else { tio.c_cflag &= ~PARENB; }

    // flow control
#ifdef CRTSCTS
    if(flow == "rts_cts") tio.c_cflag |= CRTSCTS;
    else                  tio.c_cflag &= ~CRTSCTS;
#endif

    tio.c_cflag |= (CLOCAL | CREAD);
    tio.c_lflag = tio.c_iflag = tio.c_oflag = 0;
    tio.c_cc[VMIN]  = 0;
    tio.c_cc[VTIME] = 0;

    tcflush(fd, TCIOFLUSH);
    if(tcsetattr(fd, TCSANOW, &tio) != 0){
        std::cerr << "tcsetattr: " << strerror(errno) << '\n';
        return false;
    }

    // поднять DTR/RTS
    int ctl = TIOCM_DTR | TIOCM_RTS;
    ioctl(fd, TIOCMBIS, &ctl);

    return true;
}

static bool open_com(){
    com_fd = ::open("/dev/ttyS3", O_RDWR | O_NOCTTY | O_NONBLOCK);
    if(com_fd < 0){ std::cerr << "open(/dev/ttyS3): " << strerror(errno) << '\n'; return false; }

    if(!apply_termios_from_settings(com_fd)){
        close(com_fd); com_fd = -1; return false;
    }

    com_ok = true;

    // поток чтения из COM → в TCP
    com_thread = std::thread([]{
        std::vector<uint8_t> buf(4096);
        while(com_ok){
            ssize_t n = read(com_fd, buf.data(), buf.size());
            if(n > 0){
                std::vector<uint8_t> data(buf.begin(), buf.begin() + n);
                std::cout << "COM→TCP " << data.size() << " B  ";
                for(size_t i=0;i<std::min(data.size(),size_t(16));++i)
                    std::cout << std::hex << std::setw(2) << std::setfill('0') << int(data[i]) << ' ';
                if(data.size()>16) std::cout << "...";
                std::cout << std::dec << '\n';
                if(g_tcp_srv) g_tcp_srv->broadcast(data);
                continue;
            }
            if(n < 0 && errno != EAGAIN && errno != EWOULDBLOCK){
                std::cerr << "COM read error: " << strerror(errno) << '\n';
                break;
            }
            // n==0 или EAGAIN — просто цикл
        }
        std::cout << "COM-port read thread stopped\n";
    });

    // поток записи TCP→COM (из очереди)
    tx_ok = true;
    tx_thread = std::thread(tx_worker);

    return true;
}

static void close_com(){
    // остановить воркер записи
    tx_ok = false;
    tx_cv.notify_all();
    if(tx_thread.joinable()) tx_thread.join();

    com_ok = false;
    if(com_thread.joinable()) com_thread.join();

    if(com_fd>=0){ close(com_fd); com_fd=-1; }
}

/* ---------- TCP-acceptor ---------- */
static void start_tcp(uint16_t port){
    g_tcp_srv = std::make_unique<TcpServer>(port);
    g_tcp_srv->start();
}

/* ---------- публичное API ---------- */
std::string GatewaySettingsHandler::handleRequest(const nlohmann::json& req){
    if(req.contains("get_gateway_settings"))
        return SettingsStorage::getInstance().getGatewaySettings().dump();

    if(req.contains("set_gateway_settings")){
        uint16_t port = req["set_gateway_settings"].value("local_port", 5021);
        std::string st = req["set_gateway_settings"].value("status", "stopped");

        // Сохраняем настройки
        nlohmann::json settings_to_save = {
            {"local_port", port},
            {"status", st}
        };
        if (req["set_gateway_settings"].contains("mode")) {
            settings_to_save["mode"] = req["set_gateway_settings"]["mode"];
        }
        SettingsStorage::getInstance().setGatewaySettings(settings_to_save);

        // Перезапускаем подсистемы по требованию
        close_com();             // остановить всё, чтобы не было гонок
        if(st == "OK"){
            start_tcp(port);     // слушаем TCP
            bool ok = open_com(); // открываем COM с актуальными RS232-настройками
            std::cout << "✅ Gateway TCP:" << port << " COM:" << (ok?"ok":"fail") << "\n";
        }
        return SettingsStorage::getInstance().getGatewaySettings().dump();
    }
    return R"({"error":"unknown cmd"})";
}

void GatewaySettingsHandler::stopAllServers(){
    close_com();
    if(g_tcp_srv) g_tcp_srv->stop();
    g_tcp_srv.reset();
}
