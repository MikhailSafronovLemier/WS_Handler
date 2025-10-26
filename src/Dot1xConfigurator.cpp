#include "../include/Dot1xConfigurator.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cstdlib>
#include <array>
#include <memory>
#include <thread>
#include <chrono>

namespace fs = std::filesystem;

void Dot1xConfigurator::sleepSeconds(int seconds) {
    std::this_thread::sleep_for(std::chrono::seconds(seconds));
}

bool Dot1xConfigurator::configureEAPTLS(const nlohmann::json& config) {
    std::cout << " Starting 802.1x EAP-TLS configuration..." << std::endl;
    
    try {
        // 1. Валидация входных данных
        if (!config.contains("certificates") || !config.contains("network_identity")) {
            std::cerr << " Invalid configuration: missing certificates or network_identity" << std::endl;
            return false;
        }
        
        // 2. Проверка сертификатов
        if (!validateCertificates(config)) {
            std::cerr << " Certificate validation failed" << std::endl;
            return false;
        }
        
        // 3. Копирование сертификатов в системную директорию
        if (!copyCertificatesToSystem(config)) {
            std::cerr << " Failed to copy certificates to system directory" << std::endl;
            return false;
        }
        
        // 4. Остановка текущего wpa_supplicant
        if (!stopWpaSupplicant()) {
            std::cerr << " Could not stop wpa_supplicant, continuing..." << std::endl;
        }
        
        // 5. Создание конфигурации wpa_supplicant
        if (!writeWpaSupplicantConfig(config)) {
            std::cerr << " Failed to write wpa_supplicant configuration" << std::endl;
            return false;
        }
        
        // 6. Запуск wpa_supplicant
        if (!startWpaSupplicant()) {
            std::cerr << " Failed to start wpa_supplicant" << std::endl;
            return false;
        }
        
        // 7. Перезапуск NetworkManager для применения изменений
        if (!restartNetworkManager()) {
            std::cerr << " Could not restart NetworkManager" << std::endl;
        }
        
        std::cout << " 802.1x EAP-TLS configuration completed successfully" << std::endl;
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "Configuration error: " << e.what() << std::endl;
        return false;
    }
}

bool Dot1xConfigurator::disable8021x() {
    std::cout << " Disabling 802.1x..." << std::endl;
    
    try {
        // 1. Остановка wpa_supplicant
        if (!stopWpaSupplicant()) {
            std::cerr << " Could not stop wpa_supplicant" << std::endl;
        }
        
        // 2. Удаление конфигурации
        std::string config_path = "/etc/wpa_supplicant/wpa_supplicant.conf";
        if (fs::exists(config_path)) {
            fs::remove(config_path);
            std::cout << "Removed wpa_supplicant configuration" << std::endl;
        }
        
        // 3. Перезапуск NetworkManager
        if (!restartNetworkManager()) {
            std::cerr << " Could not restart NetworkManager" << std::endl;
        }
        
        std::cout << " 802.1x disabled successfully" << std::endl;
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << " Disable error: " << e.what() << std::endl;
        return false;
    }
}

std::string Dot1xConfigurator::getStatus() {
    try {
        // Проверяем запущен ли wpa_supplicant
        int result = std::system("pgrep wpa_supplicant > /dev/null");
        
        if (result == 0) {
            // wpa_supplicant запущен, проверяем статус
            std::array<char, 128> buffer;
            std::string status;
            std::unique_ptr<FILE, decltype(&pclose)> pipe(
                popen("wpa_cli status 2>/dev/null | grep -E 'wpa_state|suppPortStatus'", "r"), pclose);
            
            if (!pipe) {
                return "unknown";
            }
            
            while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
                status += buffer.data();
            }
            
            if (status.find("COMPLETED") != std::string::npos) {
                return "authenticated";
            } else if (status.find("ASSOCIATED") != std::string::npos) {
                return "associated";
            } else if (status.find("SCANNING") != std::string::npos) {
                return "scanning";
            } else {
                return "connecting";
            }
        } else {
            return "disabled";
        }
        
    } catch (const std::exception& e) {
        std::cerr << " Status check error: " << e.what() << std::endl;
        return "error";
    }
}

bool Dot1xConfigurator::isInterfaceAvailable(const std::string& interface) {
    std::string command = "ip link show " + interface + " > /dev/null 2>&1";
    return std::system(command.c_str()) == 0;
}

bool Dot1xConfigurator::validateCertificates(const nlohmann::json& config) {
    try {
        auto certs = config["certificates"];
        std::string ca_cert = certs.value("ca_cert", "");
        std::string client_cert = certs.value("client_cert", "");
        std::string private_key = certs.value("private_key", "");
        
        // Проверяем существование файлов
        if (!fs::exists(ca_cert) || !fs::exists(client_cert) || !fs::exists(private_key)) {
            std::cerr << "Certificate files not found" << std::endl;
            return false;
        }
        
        // Проверяем размеры файлов (минимальная валидация)
        if (fs::file_size(ca_cert) == 0 || fs::file_size(client_cert) == 0 || fs::file_size(private_key) == 0) {
            std::cerr << " Certificate files are empty" << std::endl;
            return false;
        }
        
        // Проверяем формат CA сертификата
        std::string command = "openssl x509 -in \"" + ca_cert + "\" -noout -text > /dev/null 2>&1";
        if (std::system(command.c_str()) != 0) {
            std::cerr << " Invalid CA certificate format" << std::endl;
            return false;
        }
        
        // Проверяем формат клиентского сертификата
        command = "openssl x509 -in \"" + client_cert + "\" -noout -text > /dev/null 2>&1";
        if (std::system(command.c_str()) != 0) {
            std::cerr << " Invalid client certificate format" << std::endl;
            return false;
        }
        
        // Проверяем приватный ключ
        command = "openssl rsa -in \"" + private_key + "\" -check -noout > /dev/null 2>&1";
        if (std::system(command.c_str()) != 0) {
            std::cerr << " Invalid private key format" << std::endl;
            return false;
        }
        
        std::cout << " All certificates validated successfully" << std::endl;
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "Certificate validation error: " << e.what() << std::endl;
        return false;
    }
}

bool Dot1xConfigurator::copyCertificatesToSystem(const nlohmann::json& config) {
    try {
        // Создаем системную директорию для сертификатов
        std::string cert_dir = "/etc/ssl/certs/8021x";
        fs::create_directories(cert_dir);
        
        auto certs = config["certificates"];
        std::string ca_cert = certs.value("ca_cert", "");
        std::string client_cert = certs.value("client_cert", "");
        std::string private_key = certs.value("private_key", "");
        
        // Копируем файлы с правильными правами
        fs::copy_file(ca_cert, cert_dir + "/ca.pem", fs::copy_options::overwrite_existing);
        fs::copy_file(client_cert, cert_dir + "/client.pem", fs::copy_options::overwrite_existing);
        fs::copy_file(private_key, cert_dir + "/client.key", fs::copy_options::overwrite_existing);
        
        // Устанавливаем правильные права доступа
        fs::permissions(cert_dir + "/ca.pem", fs::perms::owner_read | fs::perms::group_read);
        fs::permissions(cert_dir + "/client.pem", fs::perms::owner_read | fs::perms::group_read);
        fs::permissions(cert_dir + "/client.key", fs::perms::owner_read);
        
        // Обновляем конфиг с системными путями
        const_cast<nlohmann::json&>(config)["system_certificates"] = {
            {"ca_cert", cert_dir + "/ca.pem"},
            {"client_cert", cert_dir + "/client.pem"},
            {"private_key", cert_dir + "/client.key"}
        };
        
        std::cout << " Certificates copied to system directory: " << cert_dir << std::endl;
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << " Certificate copy error: " << e.what() << std::endl;
        return false;
    }
}

bool Dot1xConfigurator::writeWpaSupplicantConfig(const nlohmann::json& config) {
    try {
        std::string network_identity = config.value("network_identity", "");
        auto system_certs = config["system_certificates"];
        
        std::string ca_cert = system_certs.value("ca_cert", "");
        std::string client_cert = system_certs.value("client_cert", "");
        std::string private_key = system_certs.value("private_key", "");
        
        // Создаем полную конфигурацию wpa_supplicant
        std::string config_content = R"(# 802.1x EAP-TLS configuration
# Generated by WebSocket API Server
ctrl_interface=/var/run/wpa_supplicant
ctrl_interface_group=0
update_config=1
eapol_version=2
ap_scan=1
fast_reauth=1

network={
    ssid="eduroam"  # или имя вашей enterprise сети
    key_mgmt=WPA-EAP
    eap=TLS
    identity=")" + network_identity + R"("
    anonymous_identity=")" + network_identity + R"("
    ca_cert=")" + ca_cert + R"("
    client_cert=")" + client_cert + R"("
    private_key=")" + private_key + R"("
    private_key_passwd=""
    phase1="fast_provisioning=1"
    phase2="auth=MSCHAPV2"
    priority=1
}
)";
        
        // Записываем конфигурацию
        std::ofstream config_file("/etc/wpa_supplicant/wpa_supplicant.conf");
        if (!config_file.is_open()) {
            std::cerr << " Cannot open wpa_supplicant config file for writing" << std::endl;
            return false;
        }
        
        config_file << config_content;
        config_file.close();
        
        // Устанавливаем правильные права
        fs::permissions("/etc/wpa_supplicant/wpa_supplicant.conf", 
                       fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read);
        
        std::cout << " wpa_supplicant configuration written" << std::endl;
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << " Config write error: " << e.what() << std::endl;
        return false;
    }
}

bool Dot1xConfigurator::stopWpaSupplicant() {
    try {
        // Останавливаем все процессы wpa_supplicant
        int result = std::system("killall wpa_supplicant > /dev/null 2>&1");
        
        // Даем процессам время завершиться
        sleepSeconds(2);
        
        // Проверяем что процессы завершены
        result = std::system("pgrep wpa_supplicant > /dev/null 2>&1");
        if (result == 0) {
            // Принудительно завершаем
            std::system("killall -9 wpa_supplicant > /dev/null 2>&1");
            sleepSeconds(1);
        }
        
        std::cout << "wpa_supplicant stopped" << std::endl;
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "Stop wpa_supplicant error: " << e.what() << std::endl;
        return false;
    }
}

bool Dot1xConfigurator::startWpaSupplicant(const std::string& interface) {
    try {
        if (!isInterfaceAvailable(interface)) {
            std::cerr << "Network interface " << interface << " not available" << std::endl;
            return false;
        }
        
        // Запускаем wpa_supplicant в фоновом режиме
        std::string command = "wpa_supplicant -B -i " + interface + 
                             " -c /etc/wpa_supplicant/wpa_supplicant.conf -D nl80211,wext";
        
        int result = std::system(command.c_str());
        
        if (result != 0) {
            std::cerr << "Failed to start wpa_supplicant" << std::endl;
            return false;
        }
        
        // Ждем запуска
        sleepSeconds(3);
        
        // Проверяем что процесс запущен
        result = std::system("pgrep wpa_supplicant > /dev/null");
        if (result != 0) {
            std::cerr << "wpa_supplicant process not running after start" << std::endl;
            return false;
        }
        
        std::cout << "wpa_supplicant started successfully on interface " << interface << std::endl;
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << " Start wpa_supplicant error: " << e.what() << std::endl;
        return false;
    }
}

bool Dot1xConfigurator::restartNetworkManager() {
    try {
        int result = std::system("systemctl restart NetworkManager > /dev/null 2>&1");
        
        if (result != 0) {
            // Пробуем альтернативный способ
            result = std::system("service network-manager restart > /dev/null 2>&1");
        }
        
        if (result == 0) {
            std::cout << "NetworkManager restarted" << std::endl;
            return true;
        } else {
            std::cerr << " Could not restart NetworkManager" << std::endl;
            return false;
        }
        
    } catch (const std::exception& e) {
        std::cerr << "Restart NetworkManager error: " << e.what() << std::endl;
        return false;
    }
}