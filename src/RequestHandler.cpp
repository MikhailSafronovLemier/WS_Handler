#include "../include/RequestHandler.hpp"
#include "../include/handlers/RS232SettingsHandler.hpp"
#include "../include/handlers/GatewaySettingsHandler.hpp"
#include "../include/handlers/NetworkSettingsHandler.hpp"
#include "../include/handlers/SystemRebootHandler.hpp"
#include "../include/handlers/Dot1xAuthHandler.hpp"
#include "../include/handlers/Dot1xStatusHandler.hpp"
#include "../include/handlers/Dot1xDisableHandler.hpp"
#include <iostream>
#include <string>

using json = nlohmann::json;

std::string RequestHandler::handleRequest(const std::string& message) {
    try {
        auto request_json = json::parse(message);
        std::cout << "RequestHandler: Parsed JSON request: " << request_json.dump(2) << std::endl;
        
        if (request_json.contains("get_network_settings")) {
            return NetworkSettingsHandler::handleRequest(request_json);
        }
        else if (request_json.contains("set_network_settings")) {
            return NetworkSettingsHandler::handleRequest(request_json);
        }
        else if (request_json.contains("get_rs232_settings")) {
            return RS232SettingsHandler::handleRequest(request_json);
        }
        else if (request_json.contains("set_rs232_settings")) {
            return RS232SettingsHandler::handleRequest(request_json);
        }
        else if (request_json.contains("get_gateway_settings")) {
            return GatewaySettingsHandler::handleRequest(request_json);
        }
        else if (request_json.contains("set_gateway_settings")) {
            return GatewaySettingsHandler::handleRequest(request_json);
        }
        else if (request_json.contains("system_reboot")) {
            return SystemRebootHandler::handleRequest(request_json);
        }
        else if (request_json.contains("dot1x_auth")) {
            return Dot1xAuthHandler::handleRequest(request_json["dot1x_auth"]);
        }
        else if (request_json.contains("dot1x_status")) {
            return Dot1xStatusHandler::handleRequest(request_json);
        }
        else if (request_json.contains("dot1x_disable")) {
            return Dot1xDisableHandler::handleRequest(request_json);
        }
        else if (request_json.contains("ftp_srv") && request_json.contains("802_user")) {
            return Dot1xAuthHandler::handleRequest(request_json);
        }
        else {
            return createErrorResponse("Unknown request type");
        }
    }
    catch (const std::exception& e) {
        std::cerr << "Error parsing request: " << e.what() << std::endl;
        return createErrorResponse("Invalid JSON format");
    }
}

std::string RequestHandler::createErrorResponse(const std::string& message) {
    return json{{"error", message}}.dump();
}