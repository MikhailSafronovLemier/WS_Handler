#include "../../include/handlers/SystemRebootHandler.hpp"
#include <iostream>
#include <string>

std::string SystemRebootHandler::handleRequest(const nlohmann::json& request) {
    if (request.contains("system_reboot") && request["system_reboot"].is_null()) {
        std::cout << "System reboot requested" << std::endl;
        return nlohmann::json{{"reboot", "OK"}}.dump();
    }
    return nlohmann::json{{"error", "Invalid reboot request"}}.dump();
}