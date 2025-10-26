#ifndef GATEWAY_SETTINGS_HANDLER_HPP
#define GATEWAY_SETTINGS_HANDLER_HPP

#include <string>
#include <memory>
#include <atomic>
#include <thread>
#include <mutex>
#include <vector>

#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <nlohmann/json.hpp>

namespace beast = boost::beast;
namespace net   = boost::asio;
using tcp       = net::ip::tcp;

class GatewaySettingsHandler {
public:
    static std::string handleRequest(const nlohmann::json& request);
    static void        stopAllServers();

private:
    /* ---------- TCP-сервер ---------- */
    struct TcpGateway;
    static std::unique_ptr<TcpGateway> g_tcp;

    static bool startTCPServer(uint16_t port);
    static void stopTCPServer();

    /* ---------- COM-порт ---------- */
    static std::atomic<bool> servers_running;
    static std::thread         com_read_thread;
    static int                 com_port_fd;
    static std::atomic<bool>   com_port_available;

    static std::vector<uint8_t> com_read_buffer;
    static std::mutex           com_port_mutex;

    /* ---------- вспомогательное ---------- */
    static std::string handleGetRequest();
    static std::string handleSetRequest(const nlohmann::json& settings);

    static bool        openCOMPort();
    static void        writeToCOMPort(const std::vector<uint8_t>& data);
    static void        broadcastToTCPClients(const std::vector<uint8_t>& data);

    /* клиенты TCP */
    static std::mutex                          tcp_clients_mutex;
    static std::vector<std::shared_ptr<tcp::socket>> tcp_clients;
    static void        onNewClient(std::shared_ptr<tcp::socket> sock);
    static void        handleTCPClient(std::shared_ptr<tcp::socket> sock);
};

#endif // GATEWAY_SETTINGS_HANDLER_HPP
