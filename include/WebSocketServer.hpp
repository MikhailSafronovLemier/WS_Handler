#pragma once
#include <boost/beast.hpp>
#include <boost/asio.hpp>
#include <memory>
#include <string>

namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
namespace net = boost::asio;
using tcp = boost::asio::ip::tcp;

class WebSocketSession : public std::enable_shared_from_this<WebSocketSession> {
public:
    WebSocketSession(tcp::socket socket);
    void run();
    
private:
    websocket::stream<tcp::socket> ws_;
    beast::flat_buffer buffer_;
    
    void onAccept(beast::error_code ec);
    void doRead();
    void onRead(beast::error_code ec, std::size_t bytes_transferred);
    void onWrite(beast::error_code ec, std::size_t bytes_transferred);
};

class WebSocketServer {
public:
    WebSocketServer(net::io_context& ioc, const tcp::endpoint& endpoint);
    void run();
    
private:
    net::io_context& ioc_;
    tcp::acceptor acceptor_;
    
    void doAccept();
    void onAccept(beast::error_code ec, tcp::socket socket);
};