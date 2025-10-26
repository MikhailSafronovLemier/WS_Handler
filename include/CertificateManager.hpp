#pragma once
#include <string>
#include <nlohmann/json.hpp>

class CertificateManager {
public:
    static bool configureDot1xCertificates(const nlohmann::json& request);
};