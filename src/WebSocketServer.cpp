#include "../include/WebSocketServer.hpp"
#include "../include/RequestHandler.hpp"
#include <iostream>
#include <csignal>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

std::atomic<bool> graceful_shutdown{false};

namespace {
std::string ts() {
    using namespace std::chrono;
    auto now = system_clock::now();
    std::time_t t = system_clock::to_time_t(now);
    auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm, "%F %T") << '.'
        << std::setw(3) << std::setfill('0') << ms.count();
    return oss.str();
}

std::string endpoint_to_string(const boost::asio::ip::tcp::endpoint& ep) {
    std::ostringstream oss;
    oss << ep.address().to_string() << ":" << ep.port();
    return oss.str();
}

/* Универсально получаем строку адреса клиента для любого типа WebSocket stream. */
template <class WS>
std::string peer_of(WS& ws) {
    boost::system::error_code ec;
    // Пытаемся спуститься до TCP-сокета. Для разных версий Beast это либо next_layer().socket(), либо next_layer().
    // Вариант 1: next_layer().socket()
    // Вариант 2: next_layer()
    // Используем SFINAE через if constexpr недоступен без traits, поэтому просто пробуем по очереди.
    // Но у нас нет перегрузок; сделаем через try/catch с компиляцией:
    // Решение: для basic_stream_socket есть метод remote_endpoint(ec) прямо на next_layer().
    auto ep = ws.next_layer().remote_endpoint(ec);
    if (ec) return "<unknown>";
    return endpoint_to_string(ep);
}
} // namespace

/* ===================== WebSocketSession ===================== */

WebSocketSession::WebSocketSession(tcp::socket socket)
    : ws_(std::move(socket)) {}

void WebSocketSession::run() {
    try {
        std::cout << "[" << ts() << "] [WS] accepting connection from " << peer_of(ws_) << std::endl;

        ws_.async_accept(
            beast::bind_front_handler(
                &WebSocketSession::onAccept,
                shared_from_this()));
    } catch (const std::exception& e) {
        std::cerr << "[" << ts() << "] Error in WebSocketSession::run: " << e.what() << std::endl;
    }
}

void WebSocketSession::onAccept(beast::error_code ec) {
    if (ec) {
        if (ec != boost::asio::error::operation_aborted) {
            std::cerr << "[" << ts() << "] Accept error from " << peer_of(ws_) << ": " << ec.message() << std::endl;
        }
        return;
    }

    std::cout << "[" << ts() << "] [WS] accepted " << peer_of(ws_) << std::endl;

    if (graceful_shutdown) {
        try {
            std::cout << "[" << ts() << "] [WS] graceful shutdown: closing " << peer_of(ws_) << std::endl;
            ws_.close(websocket::close_code::normal);
        } catch (...) {}
        return;
    }

    doRead();
}

void WebSocketSession::doRead() {
    if (graceful_shutdown) return;

    try {
        ws_.async_read(
            buffer_,
            beast::bind_front_handler(
                &WebSocketSession::onRead,
                shared_from_this()));
    } catch (const std::exception& e) {
        std::cerr << "[" << ts() << "] Error in doRead: " << e.what() << std::endl;
        try {
            ws_.close(websocket::close_code::internal_error);
        } catch (...) {}
    }
}

void WebSocketSession::onRead(beast::error_code ec, std::size_t bytes_transferred) {
    (void)bytes_transferred;

    if (graceful_shutdown) return;

    if (ec == websocket::error::closed) {
        std::cout << "[" << ts() << "] [WS] connection closed by client " << peer_of(ws_) << " (normal close)" << std::endl;
        return;
    }

    if (ec == boost::asio::error::operation_aborted) {
        std::cout << "[" << ts() << "] [WS] read operation aborted for " << peer_of(ws_) << std::endl;
        return;
    }

    if (ec) {
        std::cerr << "[" << ts() << "] Read error from " << peer_of(ws_) << ": " << ec.message() << std::endl;
        try {
            ws_.close(websocket::close_code::normal);
        } catch (...) {}
        return;
    }

    try {
        std::string message = beast::buffers_to_string(buffer_.data());
        std::cout << "[" << ts() << "] [WS <=] from " << peer_of(ws_) << " : " << message << std::endl;

        std::string response = RequestHandler::handleRequest(message);
        std::cout << "[" << ts() << "] [WS =>] to   " << peer_of(ws_) << " : " << response << std::endl;

        ws_.text(ws_.got_text());
        ws_.async_write(
            net::buffer(response),
            beast::bind_front_handler(
                &WebSocketSession::onWrite,
                shared_from_this()));
    } catch (const std::exception& e) {
        std::cerr << "[" << ts() << "] Error processing message from " << peer_of(ws_) << ": " << e.what() << std::endl;
        try {
            ws_.close(websocket::close_code::internal_error);
        } catch (...) {}
    }
}

void WebSocketSession::onWrite(beast::error_code ec, std::size_t bytes_transferred) {
    (void)bytes_transferred;

    if (graceful_shutdown) return;

    if (ec == boost::asio::error::operation_aborted) {
        std::cout << "[" << ts() << "] [WS] write operation aborted for " << peer_of(ws_) << std::endl;
        return;
    }

    if (ec) {
        std::cerr << "[" << ts() << "] Write error to " << peer_of(ws_) << ": " << ec.message() << std::endl;
        return;
    }

    std::cout << "[" << ts() << "] [WS] response sent to " << peer_of(ws_) << std::endl;

    try {
        buffer_.consume(buffer_.size());
        doRead();
    } catch (const std::exception& e) {
        std::cerr << "[" << ts() << "] Error in onWrite: " << e.what() << std::endl;
    }
}

/* ===================== WebSocketServer ===================== */

WebSocketServer::WebSocketServer(net::io_context& ioc, const tcp::endpoint& endpoint)
    : ioc_(ioc), acceptor_(ioc, endpoint) {
    acceptor_.set_option(net::socket_base::reuse_address(true));
    boost::asio::socket_base::linger linger_opt(true, 0);
    acceptor_.set_option(linger_opt);
    doAccept();
}

void WebSocketServer::run() {
    try {
        std::cout << "[" << ts() << "] [WS] io_context run()" << std::endl;
        ioc_.run();
        std::cout << "[" << ts() << "] [WS] io_context finished" << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "[" << ts() << "] Error in io_context run: " << e.what() << std::endl;
        throw;
    }
}

void WebSocketServer::doAccept() {
    if (graceful_shutdown) return;

    try {
        acceptor_.async_accept(
            [this](beast::error_code ec, tcp::socket socket) {
                if (!ec) {
                    boost::system::error_code e2;
                    auto ep = socket.remote_endpoint(e2);
                    if (!e2) {
                        std::cout << "[" << ts() << "] [WS] incoming from " << endpoint_to_string(ep) << std::endl;
                    } else {
                        std::cout << "[" << ts() << "] [WS] incoming from <unknown>" << std::endl;
                    }
                }
                onAccept(ec, std::move(socket));
            });
    } catch (const std::exception& e) {
        std::cerr << "[" << ts() << "] Error in doAccept: " << e.what() << std::endl;
    }
}

void WebSocketServer::onAccept(beast::error_code ec, tcp::socket socket) {
    if (ec) {
        if (ec != boost::asio::error::operation_aborted) {
            std::cerr << "[" << ts() << "] Accept error: " << ec.message() << std::endl;
        }
        return;
    }

    if (graceful_shutdown) {
        try { socket.close(); } catch (...) {}
        return;
    }

    try {
        std::make_shared<WebSocketSession>(std::move(socket))->run();
    } catch (const std::exception& e) {
        std::cerr << "[" << ts() << "] Error creating WebSocketSession: " << e.what() << std::endl;
    }

    if (!graceful_shutdown) {
        doAccept();
    }
}
