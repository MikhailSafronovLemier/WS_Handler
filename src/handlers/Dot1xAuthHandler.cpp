#include "../../include/handlers/Dot1xAuthHandler.hpp"
#include "../../include/FTPClient.hpp"
#include "../../include/Dot1xConfigurator.hpp"
#include <iostream>
#include <string>
#include <filesystem>

namespace fs = std::filesystem;

std::string Dot1xAuthHandler::handleRequest(const nlohmann::json& request) {
    try {
        std::cout << "Dot1xAuthHandler: Received 802.1x authentication request" << std::endl;
        
        // Проверяем новый формат запроса
        if (!request.contains("ftp_settings") || !request.contains("network_identity")) {
            return nlohmann::json{
                {"eap-tls", "error"},
                {"error", "Invalid request format: missing ftp_settings or network_identity"}
            }.dump();
        }
        
        auto ftp_settings = request["ftp_settings"];
        std::string network_identity = request["network_identity"];
        
        // Извлечение FTP параметров
        std::string host = ftp_settings.value("host", "");
        int port = ftp_settings.value("port", 21);
        std::string username = ftp_settings.value("username", "");
        std::string password = ftp_settings.value("password", "");
        std::string remote_path = ftp_settings.value("remote_path", "");
        
        // Проверка обязательных полей
        if (host.empty() || username.empty() || password.empty() || remote_path.empty()) {
            return nlohmann::json{
                {"eap-tls", "error"},
                {"error", "Missing required FTP settings: host, username, password, remote_path"}
            }.dump();
        }
        
        // Проверяем наличие файлов
        if (!ftp_settings.contains("files") || !ftp_settings["files"].is_object()) {
            return nlohmann::json{
                {"eap-tls", "error"},
                {"error", "Missing files configuration"}
            }.dump();
        }
        
        auto files = ftp_settings["files"];
        std::string ca_cert_file = files.value("ca_cert", "");
        std::string client_cert_file = files.value("client_cert", "");
        std::string private_key_file = files.value("private_key", "");
        
        if (ca_cert_file.empty() || client_cert_file.empty() || private_key_file.empty()) {
            return nlohmann::json{
                {"eap-tls", "error"},
                {"error", "Missing required certificate files: ca_cert, client_cert, private_key"}
            }.dump();
        }
        
        std::cout << " Processing 802.1x authentication for: " << network_identity << std::endl;
        std::cout << " FTP Server: " << host << ":" << port << std::endl;
        std::cout << " Remote path: " << remote_path << std::endl;
        
        // Создаем временную директорию для сертификатов
        std::string temp_dir = "/tmp/8021x_certs_" + std::to_string(time(nullptr));
        fs::create_directories(temp_dir);
        
        // Загружаем файлы через FTP
        FTPClient ftp_client;
        bool all_downloaded = true;
        std::string error_message = "";
        
        // Загрузка CA сертификата
        std::string local_ca_path = temp_dir + "/ca-cert.pem";
        std::string remote_ca_path = remote_path + "/" + ca_cert_file;
        std::cout << " Downloading CA certificate: " << remote_ca_path << " -> " << local_ca_path << std::endl;
        
        if (!ftp_client.downloadFile(host, username, password, remote_ca_path, local_ca_path)) {
            error_message = "Failed to download CA certificate";
            all_downloaded = false;
        }
        
        // Загрузка клиентского сертификата
        std::string local_client_cert_path = temp_dir + "/client-cert.pem";
        std::string remote_client_cert_path = remote_path + "/" + client_cert_file;
        std::cout << " Downloading client certificate: " << remote_client_cert_path << " -> " << local_client_cert_path << std::endl;
        
        if (all_downloaded && !ftp_client.downloadFile(host, username, password, remote_client_cert_path, local_client_cert_path)) {
            error_message = "Failed to download client certificate";
            all_downloaded = false;
        }
        
        // Загрузка приватного ключа
        std::string local_key_path = temp_dir + "/client-key.pem";
        std::string remote_key_path = remote_path + "/" + private_key_file;
        std::cout << " Downloading private key: " << remote_key_path << " -> " << local_key_path << std::endl;
        
        if (all_downloaded && !ftp_client.downloadFile(host, username, password, remote_key_path, local_key_path)) {
            error_message = "Failed to download private key";
            all_downloaded = false;
        }
        
        if (!all_downloaded) {
            // Очистка в случае ошибки
            fs::remove_all(temp_dir);
            return nlohmann::json{
                {"eap-tls", "error"},
                {"error", error_message}
            }.dump();
        }
        
        // Подготавливаем конфигурацию для Dot1xConfigurator
        nlohmann::json config = {
            {"network_identity", network_identity},
            {"certificates", {
                {"ca_cert", local_ca_path},
                {"client_cert", local_client_cert_path},
                {"private_key", local_key_path}
            }},
            {"temp_dir", temp_dir}
        };
        
        // Настройка 802.1x
        std::cout << "Configuring 802.1x certificates..." << std::endl;
        bool config_success = Dot1xConfigurator::configureEAPTLS(config);
        
        // Очистка временных файлов
        try {
            fs::remove_all(temp_dir);
        } catch (...) {
            // Игнорируем ошибки очистки
        }
        
        if (!config_success) {
            return nlohmann::json{
                {"eap-tls", "error"},
                {"error", "802.1x configuration failed"}
            }.dump();
        }
        
        std::cout << " 802.1x authentication configured successfully for: " << network_identity << std::endl;
        
        return nlohmann::json{
            {"eap-tls", "ok"}
        }.dump();
        
    } catch (const std::exception& e) {
        std::cerr << " Dot1xAuthHandler error: " << e.what() << std::endl;
        return nlohmann::json{
            {"eap-tls", "error"},
            {"error", std::string("Internal server error: ") + e.what()}
        }.dump();
    }
}