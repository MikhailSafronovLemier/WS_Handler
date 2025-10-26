#include "../include/SettingsStorage.hpp"
#include <fstream>
#include <iostream>

using nlohmann::json;

// ===== Helpers =====
const char* SettingsStorage::defaultPath() {
#ifdef SETTINGS_PATH
    return SETTINGS_PATH; // задаётся через -DSETTINGS_PATH=".../settings.json"
#else
    return "settings.json";
#endif
}

// ===== Ctors / Singleton =====
SettingsStorage::SettingsStorage(std::string settingsPath)
: path_(std::move(settingsPath)) {}

SettingsStorage& SettingsStorage::getInstance() {
    static SettingsStorage instance(defaultPath());
    return instance;
}

// ===== I/O =====
bool SettingsStorage::load() {
    std::lock_guard<std::mutex> lk(mtx_);
    std::ifstream f(path_);
    if (!f.is_open()) {
        std::cerr << "[SettingsStorage] Failed to open " << path_ << std::endl;
        data_ = json::object(); // чтобы не оставлять null
        return false;
    }
    try {
        f >> data_;
        if (!data_.is_object()) {
            // если файл не объект — нормализуем
            data_ = json::object();
        }
    } catch (const std::exception& e) {
        std::cerr << "[SettingsStorage] JSON parse error: " << e.what() << std::endl;
        data_ = json::object();
        return false;
    }
    return true;
}

bool SettingsStorage::save() {
    std::lock_guard<std::mutex> lk(mtx_);
    std::ofstream f(path_);
    if (!f.is_open()) {
        std::cerr << "[SettingsStorage] Failed to open for writing: " << path_ << std::endl;
        return false;
    }
    try {
        if (!data_.is_object()) data_ = json::object();
        f << data_.dump(2);
    } catch (const std::exception& e) {
        std::cerr << "[SettingsStorage] Write error: " << e.what() << std::endl;
        return false;
    }
    return true;
}

void SettingsStorage::setPath(std::string p) {
    std::lock_guard<std::mutex> lk(mtx_);
    path_ = std::move(p);
}

void SettingsStorage::ensureLoadedUnlocked() {
    // Вызывать ТОЛЬКО под захваченным mtx_
    if (data_.is_null() || !data_.is_object()) {
        // лениво читаем; игнорируем результат — если файла нет, будет пустой объект
        std::ifstream f(path_);
        if (f.is_open()) {
            try {
                f >> data_;
            } catch (...) {
                // оставим как есть
            }
        }
        if (!data_.is_object()) data_ = json::object();
    }
}

// ===== RS232 =====
json SettingsStorage::getRS232() {
    std::lock_guard<std::mutex> lk(mtx_);
    ensureLoadedUnlocked();
    if (data_.contains("rs232") && data_["rs232"].is_object())
        return data_["rs232"];
    return json::object();
}

bool SettingsStorage::setRS232(const json& rs) {
    std::lock_guard<std::mutex> lk(mtx_);
    ensureLoadedUnlocked();
    data_["rs232"] = rs;
    return true;
}

// Совместимость со старым API
json SettingsStorage::getRS232Settings() {
    return getRS232();
}
bool SettingsStorage::setRS232Settings(const json& rs) {
    return setRS232(rs);
}

// ===== Gateway =====
json SettingsStorage::getGatewaySettings() {
    std::lock_guard<std::mutex> lk(mtx_);
    ensureLoadedUnlocked();
    if (data_.contains("gateway") && data_["gateway"].is_object())
        return data_["gateway"];
    return json::object();
}

bool SettingsStorage::setGatewaySettings(const json& gw) {
    std::lock_guard<std::mutex> lk(mtx_);
    ensureLoadedUnlocked();
    data_["gateway"] = gw;
    return true;
}

// ===== Network =====
json SettingsStorage::getNetworkSettings() {
    std::lock_guard<std::mutex> lk(mtx_);
    ensureLoadedUnlocked();
    if (data_.contains("network") && data_["network"].is_object())
        return data_["network"];
    return json::object();
}

bool SettingsStorage::setNetworkSettings(const json& nw) {
    std::lock_guard<std::mutex> lk(mtx_);
    ensureLoadedUnlocked();
    data_["network"] = nw;
    return true;
}
