#include "../../include/handlers/Dot1xDisableHandler.hpp"
#include "../../include/Dot1xConfigurator.hpp"
#include <iostream>
#include <string>

std::string Dot1xDisableHandler::handleRequest(const nlohmann::json& request) {
    if (request.contains("dot1x_disable") && request["dot1x_disable"].is_null()) {
        bool success = Dot1xConfigurator::disable8021x();
        
        if (success) {
            return nlohmann::json{{"eap-tls", "ok"}}.dump();
        } else {
            return nlohmann::json{
                {"eap-tls", "error"},
                {"error", "Failed to disable 802.1x authentication"}
            }.dump();
        }
    }
    return nlohmann::json{
        {"eap-tls", "error"},
        {"error", "Invalid dot1x_disable request"}
    }.dump();
}