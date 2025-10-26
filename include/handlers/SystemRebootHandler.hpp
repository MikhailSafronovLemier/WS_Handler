#pragma once
#include <string>
#include <nlohmann/json.hpp>

class SystemRebootHandler {
public:
    static std::string handleRequest(const nlohmann::json& request);
};