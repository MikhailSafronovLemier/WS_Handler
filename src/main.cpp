#include "../include/WebSocketServer.hpp"
#include "../include/handlers/GatewaySettingsHandler.hpp"
#include "../include/handlers/RS232SettingsHandler.hpp"
#include "../include/handlers/NetworkSettingsHandler.hpp"
#include "../include/SettingsStorage.hpp"

#include <iostream>
#include <csignal>
#include <atomic>
#include <thread>
#include <chrono>
#include <fstream>

namespace net = boost::asio;
using tcp = boost::asio::ip::tcp;

std::atomic<bool> shutdown_requested{false};

static bool isWSL() {
    std::ifstream f("/proc/sys/kernel/osrelease");
    if (!f.is_open()) return false;
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return s.find("Microsoft") != std::string::npos || s.find("WSL") != std::string::npos;
}

void signal_handler(int signal) {
    std::cout << "Received signal: " << signal << ", shutting down gracefully..." << std::endl;
    shutdown_requested = true;
}

bool cleanupPort(unsigned short port) {
    // Очищаем только порт WebSocket сервера (4321), не трогаем gateway порты
    if (port != 4321) {
        std::cout << " Skipping cleanup for non-WebSocket port: " << port << std::endl;
        return true;
    }

    std::cout << " Cleaning up WebSocket port " << port << "..." << std::endl;

    std::string kill_cmd = "fuser -k " + std::to_string(port) + "/tcp > /dev/null 2>&1";
    int result = std::system(kill_cmd.c_str());

    if (result != 0) {
        std::string lsof_kill_cmd = "lsof -ti:" + std::to_string(port) + " | xargs kill -9 > /dev/null 2>&1";
        std::system(lsof_kill_cmd.c_str());
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    std::string check_cmd = "lsof -ti:" + std::to_string(port) + " > /dev/null 2>&1";
    result = std::system(check_cmd.c_str());

    if (result == 0) {
        std::cerr << " Port " << port << " is still in use after cleanup" << std::endl;
        return false;
    }

    std::cout << " Port " << port << " cleaned up successfully" << std::endl;
    return true;
}

/* --- важное: применяем сохранённые настройки в отдельном потоке после старта WS --- */
static void applyPersistedSettingsAsync() {
    std::thread([]{
        try {
            // даём серверу подняться
            std::this_thread::sleep_for(std::chrono::milliseconds(200));

            auto& storage = SettingsStorage::getInstance();

            // Сеть
            try {
                std::cout << "Start applying persisted network settings..." << std::endl;
                nlohmann::json netSettings = storage.getNetworkSettings();
                if (!netSettings.empty()) {
                    nlohmann::json req = { {"set_network_settings", netSettings} };
                    // Публичный API применит настройки. В WSL — безопасно пропустит системные вызовы.
                    std::string res = NetworkSettingsHandler::handleRequest(req);
                    std::cout << "Persisted network apply result: " << res << std::endl;
                } else {
                    std::cout << "No persisted network settings found" << std::endl;
                }
            } catch (const std::exception &e) {
                std::cerr << "Startup: failed to apply network settings: " << e.what() << std::endl;
            }

            // RS232 — если потребуется, можно инициировать reopen через GatewaySettingsHandler
            // Текущая логика: RS232 настраивается при открытии COM в GatewaySettingsHandler::open_com()

        } catch (const std::exception& e) {
            std::cerr << "applyPersistedSettingsAsync exception: " << e.what() << std::endl;
        }
    }).detach();
}

void run_server() {
    try {
        auto const address = net::ip::make_address("0.0.0.0");
        auto const port = static_cast<unsigned short>(4321);

        // Очищаем порт перед запуском
        if (!cleanupPort(port)) {
            std::cerr << "Failed to cleanup port " << port << ", retrying in 1 second..." << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(1));
            cleanupPort(port);
        }

        net::io_context ioc{1};

        WebSocketServer server{ioc, tcp::endpoint{address, port}};

        std::cout << "==================================================" << std::endl;
        std::cout << "WebSocket server started on ws://0.0.0.0:" << port << std::endl;
        std::cout << "SINGLE PROCESS MODE - All settings preserved!" << std::endl;
        std::cout << "Gateway and RS232 settings persist between client connections" << std::endl;
        std::cout << "Press Ctrl+C to stop" << std::endl;
        std::cout << "==================================================" << std::endl;

        // применяем сохранённые настройки уже после старта WS
        applyPersistedSettingsAsync();

        server.run();

    } catch (const std::exception& e) {
        std::cerr << "Server error: " << e.what() << std::endl;
        throw;
    }
}

int main() {
    std::cout << "Starting WebSocket Server (Single Process Mode)..." << std::endl;
    std::cout << "No process forking - Gateway and RS232 settings preserved between connections!" << std::endl;

    // Регистрируем обработчики сигналов
    struct sigaction sa;
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGQUIT, &sa, nullptr);

    // Игнорируем SIGPIPE чтобы не падать при broken pipe
    signal(SIGPIPE, SIG_IGN);

    // Запускаем сервер в основном процессе
    run_server();

    // Cleanup при завершении
    std::cout << "Shutting down system components..." << std::endl;
    GatewaySettingsHandler::stopAllServers();

    // Финальная очистка WebSocket порта
    cleanupPort(4321);

    std::cout << "Server stopped gracefully" << std::endl;
    return 0;
}
