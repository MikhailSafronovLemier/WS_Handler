#include "../../include/handlers/NetworkSettingsHandler.hpp"
#include <iostream>
#include <string>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>
#include <memory>
#include <array>
#include <algorithm>
#include <sys/stat.h>

static const char* ETH_INTERFACE = "eth0";

/* ====================== ВСПОМОГАТЕЛЬНЫЕ ====================== */

static std::string runCommand(const std::string& cmd) {
    std::array<char, 256> buffer{};
    std::string result;
    std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd.c_str(), "r"), pclose);
    if (!pipe) return "";
    while (fgets(buffer.data(), buffer.size(), pipe.get())) result += buffer.data();
    while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) result.pop_back();
    return result;
}

static bool isWSL() {
    std::ifstream f("/proc/sys/kernel/osrelease");
    if (!f.is_open()) return false;
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return s.find("Microsoft") != std::string::npos || s.find("WSL") != std::string::npos;
}

static bool cmdExists(const char* path) {
    struct stat st{};
    return (stat(path, &st) == 0) && (st.st_mode & S_IXUSR);
}

static bool hasTimeoutBinary() {
    // наиболее частые пути
    return cmdExists("/usr/bin/timeout") || cmdExists("/bin/timeout");
}

static int runSystemWithTimeout(const std::string& cmd, int timeoutSec, bool log = true) {
    // Если timeout недоступен — чтобы гарантированно не зависнуть, просто логируем и пропускаем
    if (!hasTimeoutBinary()) {
        if (log) std::cout << "[exec] skip (no timeout binary): " << cmd << std::endl;
        return 0;
    }
    std::string full = "timeout " + std::to_string(timeoutSec) + "s " + cmd + " >/dev/null 2>&1";
    if (log) std::cout << "[exec] " << full << std::endl;
    int rc = std::system(full.c_str());
    if (rc == 124) {
        std::cerr << "[exec] timeout after " << timeoutSec << "s for: " << cmd << std::endl;
    } else if (rc != 0) {
        std::cerr << "[exec] exit code " << rc << " for: " << cmd << std::endl;
    }
    return rc;
}

static std::string getCurrentIPv4() {
    return runCommand("ip -4 addr show dev eth0 | awk '/inet /{print $2}' | cut -d/ -f1 | head -1");
}

static std::string getCurrentGateway() {
    return runCommand("ip route | awk '/default/ && $5==\"eth0\" {print $3; exit}'");
}

static std::vector<std::string> getCurrentDNS() {
    std::vector<std::string> dns;
    std::ifstream f("/etc/resolv.conf");
    if (!f.is_open()) return dns;
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream iss(line);
        std::string a, b;
        if (iss >> a >> b && a == "nameserver") dns.push_back(b);
    }
    return dns;
}

/* ====================== ПУБЛИЧНЫЙ API ====================== */

std::string NetworkSettingsHandler::handleRequest(const nlohmann::json& request) {
    std::cout << "NetworkSettingsHandler: Processing request" << std::endl;

    if (request.contains("get_network_settings")) {
        std::cout << "NetworkSettingsHandler: GET network settings request detected" << std::endl;
        return handleGetRequest();
    }
    else if (request.contains("set_network_settings")) {
        std::cout << "NetworkSettingsHandler: SET network settings request detected" << std::endl;
        return handleSetRequest(request["set_network_settings"]);
    }

    std::cerr << "NetworkSettingsHandler: Invalid network settings request" << std::endl;
    return nlohmann::json{{"error", "Invalid network settings request"}}.dump();
}

/* ====================== GET ====================== */

std::string NetworkSettingsHandler::handleGetRequest() {
    try {
        auto settings = SettingsStorage::getInstance().getNetworkSettings();
        nlohmann::json actual;
        actual["interface"] = ETH_INTERFACE;
        actual["current_ip"] = getCurrentIPv4();
        actual["current_gateway"] = getCurrentGateway();
        auto dns = getCurrentDNS();
        if (!dns.empty()) actual["current_dns_servers"] = dns;
        settings["actual"] = actual;
        return settings.dump(4);
    } catch (const std::exception& e) {
        std::cerr << "Error getting network settings: " << e.what() << std::endl;
        return nlohmann::json{{"error", "Failed to get network settings"}}.dump();
    }
}

/* ====================== SET ====================== */

std::string NetworkSettingsHandler::handleSetRequest(const nlohmann::json& settings) {
    try {
        if (SettingsStorage::getInstance().setNetworkSettings(settings)) {
            if (applyNetworkSettings(settings)) {
                std::cout << "NetworkSettingsHandler: Network settings applied successfully" << std::endl;
            } else {
                std::cerr << "NetworkSettingsHandler: Warning: Failed to apply network settings" << std::endl;
            }
            auto updatedSettings = SettingsStorage::getInstance().getNetworkSettings();
            return updatedSettings.dump(4);
        }
        return nlohmann::json{{"error", "Failed to set network settings"}}.dump();
    } catch (const std::exception& e) {
        std::cerr << "Error setting network settings: " << e.what() << std::endl;
        return nlohmann::json{{"error", e.what()}}.dump();
    }
}

/* ====================== ПРИМЕНЕНИЕ ====================== */

bool NetworkSettingsHandler::applyNetworkSettings(const nlohmann::json& settings) {
    try {
        std::string mode = settings.value("ip_mode", "static");
        std::cout << "applyNetworkSettings: ip_mode=" << mode << std::endl;

        if (isWSL()) {
            std::cout << "WSL detected: skipping netplan/systemd application (settings persisted only)" << std::endl;
            return true;
        }

        if (mode == "dhcp") return configureDHCP();
        if (mode == "static") return configureStaticIP(settings);

        std::cerr << "Unknown ip_mode: " << mode << std::endl;
        return false;
    } catch (const std::exception& e) {
        std::cerr << "applyNetworkSettings error: " << e.what() << std::endl;
        return false;
    }
}

/* ====================== DHCP ====================== */

bool NetworkSettingsHandler::configureDHCP() {
    try {
        std::cout << "Configuring DHCP for " << ETH_INTERFACE << std::endl;

        std::ofstream cfg("/etc/netplan/01-websocket-config.yaml");
        if (!cfg.is_open()) {
            std::cerr << "Cannot open netplan config for writing" << std::endl;
            return false;
        }

        cfg << "network:\n"
               "  version: 2\n"
               "  renderer: networkd\n"
               "  ethernets:\n"
               "    " << ETH_INTERFACE << ":\n"
               "      dhcp4: true\n";
        cfg.close();

        int r = runSystemWithTimeout("netplan generate && netplan apply", 10);
        if (r != 0) {
            std::cerr << "Failed to apply netplan (DHCP)" << std::endl;
            return false;
        }
        runSystemWithTimeout("systemctl restart systemd-networkd", 5);
        return true;
    } catch (const std::exception& e) {
        std::cerr << "DHCP configuration error: " << e.what() << std::endl;
        return false;
    }
}

/* ====================== STATIC ====================== */

bool NetworkSettingsHandler::configureStaticIP(const nlohmann::json& s) {
    try {
        std::string ip = s.value("ip_address", "");
        std::string mask = s.value("subnet_mask", "");
        std::string gw = s.value("gateway", "");
        std::string dns_servers = s.value("dns_servers", "");

        if (ip.empty() || mask.empty()) {
            std::cerr << "Missing ip_address or subnet_mask" << std::endl;
            return false;
        }

        std::cout << "Configuring static IP " << ip << "/" << mask << " on " << ETH_INTERFACE << std::endl;

        std::string config = "network:\n"
                             "  version: 2\n"
                             "  renderer: networkd\n"
                             "  ethernets:\n"
                             "    " + std::string(ETH_INTERFACE) + ":\n"
                             "      dhcp4: no\n"
                             "      addresses: [" + ip + "/" + getCIDRFromSubnetMask(mask) + "]\n";

        if (!gw.empty()) {
            config += "      routes:\n"
                      "        - to: default\n"
                      "          via: " + gw + "\n";
        }

        if (!dns_servers.empty()) {
            std::vector<std::string> dns_list;
            std::stringstream ss(dns_servers);
            std::string token;
            while (std::getline(ss, token, ',')) {
                std::stringstream ss2(token);
                std::string part;
                while (ss2 >> part) dns_list.push_back(part);
            }
            if (!dns_list.empty()) {
                config += "      nameservers:\n";
                config += "        addresses: [";
                for (size_t i = 0; i < dns_list.size(); ++i) {
                    if (i) config += ", ";
                    config += "\"" + dns_list[i] + "\"";
                }
                config += "]\n";
            }
        }

        std::ofstream cfg("/etc/netplan/01-websocket-config.yaml");
        if (!cfg.is_open()) {
            std::cerr << "Cannot open netplan config for writing" << std::endl;
            return false;
        }
        cfg << config;
        cfg.close();

        int r = runSystemWithTimeout("netplan generate && netplan apply", 10);
        if (r != 0) {
            std::cerr << "Failed to apply netplan (static)" << std::endl;
            return false;
        }
        runSystemWithTimeout("systemctl restart systemd-networkd", 5);
        return true;
    } catch (const std::exception& e) {
        std::cerr << "StaticIP config error: " << e.what() << std::endl;
        return false;
    }
}

/* ====================== CIDR ====================== */

std::string NetworkSettingsHandler::getCIDRFromSubnetMask(const std::string& mask) {
    if (mask == "255.255.255.0") return "24";
    if (mask == "255.255.0.0") return "16";
    if (mask == "255.0.0.0") return "8";
    if (mask == "255.255.255.128") return "25";
    if (mask == "255.255.255.192") return "26";
    if (mask == "255.255.255.224") return "27";
    if (mask == "255.255.255.240") return "28";
    if (mask == "255.255.255.248") return "29";
    if (mask == "255.255.255.252") return "30";
    return "24";
}
