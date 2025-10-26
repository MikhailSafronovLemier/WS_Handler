#pragma once

#include <string>
#include <nlohmann/json.hpp>

// В проекте уже есть SettingsStorage.hpp, он даёт доступ к singleton-хранилищу.
#include "../SettingsStorage.hpp"

class NetworkSettingsHandler {
public:
    // Точка входа для обработки JSON-запросов
    static std::string handleRequest(const nlohmann::json& request);

private:
    // Обработка GET / SET
    static std::string handleGetRequest();
    static std::string handleSetRequest(const nlohmann::json& settings);

    // Применение сетевых настроек
    static bool applyNetworkSettings(const nlohmann::json& settings);
    static bool configureDHCP();                             // всегда для eth0
    static bool configureStaticIP(const nlohmann::json& s);  // всегда для eth0

    // Вспомогательное: перевод маски в CIDR
    static std::string getCIDRFromSubnetMask(const std::string& mask);
};
