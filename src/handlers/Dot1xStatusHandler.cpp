#include "../../include/handlers/Dot1xStatusHandler.hpp"
#include "../../include/Dot1xConfigurator.hpp"
#include <iostream>
#include <string>

std::string Dot1xStatusHandler::handleRequest(const nlohmann::json& request) {
    if (request.contains("dot1x_status") && request["dot1x_status"].is_null()) {
        std::string status = Dot1xConfigurator::getStatus();
        
        if (status == "authenticated") {
            return nlohmann::json{{"eap-tls", "ok"}}.dump();
        } else {
            return nlohmann::json{
                {"eap-tls", "error"},
                {"error", "802.1x status: " + status}
            }.dump();
        }
    }
    return nlohmann::json{
        {"eap-tls", "error"},
        {"error", "Invalid dot1x_status request"}
    }.dump();
}