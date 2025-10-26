#ifndef DOT1X_CONFIGURATOR_HPP
#define DOT1X_CONFIGURATOR_HPP

#include <string>
#include <nlohmann/json.hpp>

class Dot1xConfigurator {
public:
    static bool configureEAPTLS(const nlohmann::json& config);
    static bool disable8021x();
    static std::string getStatus();
    static bool isInterfaceAvailable(const std::string& interface = "wlan0");
    
private:
    static bool writeWpaSupplicantConfig(const nlohmann::json& config);
    static bool stopWpaSupplicant();
    static bool startWpaSupplicant(const std::string& interface = "wlan0");
    static bool restartNetworkManager();
    static bool copyCertificatesToSystem(const nlohmann::json& config);
    static bool validateCertificates(const nlohmann::json& config);
    static void sleepSeconds(int seconds);
};

#endif