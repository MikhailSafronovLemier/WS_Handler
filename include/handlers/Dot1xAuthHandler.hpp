#pragma once
#include <string>
#include <nlohmann/json.hpp>

class Dot1xAuthHandler {
public:
    static std::string handleRequest(const nlohmann::json& request);
};