#pragma once
#include <string>
#include <nlohmann/json.hpp>

class Dot1xStatusHandler {
public:
    static std::string handleRequest(const nlohmann::json& request);
};