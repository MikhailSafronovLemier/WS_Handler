#pragma once
#include <mutex>
#include <string>
#include <nlohmann/json.hpp>

/**
 * Хранилище настроек с чтением/записью JSON (settings.json).
 *
 * Поддерживает:
 *  - rs232        : getRS232()/setRS232(...)
 *  - gateway      : getGatewaySettings()/setGatewaySettings(...)
 *  - network      : getNetworkSettings()/setNetworkSettings(...)
 *
 * Совместимость со старым API:
 *  - getRS232Settings() / setRS232Settings(...) — алиасы к новым методам.
 *
 * Можно использовать как обычный объект (с явным путём), так и как Singleton:
 *  SettingsStorage::getInstance().getGatewaySettings();
 */
class SettingsStorage {
public:
    // --- Конструирование (необязательно, если используешь Singleton) ---
    explicit SettingsStorage(std::string settingsPath = defaultPath());

    // --- Singleton API ---
    static SettingsStorage& getInstance();
    static const char* defaultPath();

    // --- I/O ---
    bool load();
    bool save();

    // --- RS232 ---
    nlohmann::json getRS232();
    bool setRS232(const nlohmann::json& rs);

    // Совместимость со старым кодом:
    nlohmann::json getRS232Settings();                // alias -> getRS232()
    bool setRS232Settings(const nlohmann::json& rs);  // alias -> setRS232(rs)

    // --- Gateway ---
    nlohmann::json getGatewaySettings();
    bool setGatewaySettings(const nlohmann::json& gw);

    // --- Network ---
    nlohmann::json getNetworkSettings();
    bool setNetworkSettings(const nlohmann::json& nw);

    // --- Прочее ---
    const std::string& path() const { return path_; }
    void setPath(std::string p);

    // Запрещаем копирование/перемещение для singleton-семантики
    SettingsStorage(const SettingsStorage&) = delete;
    SettingsStorage& operator=(const SettingsStorage&) = delete;
    SettingsStorage(SettingsStorage&&) = delete;
    SettingsStorage& operator=(SettingsStorage&&) = delete;

private:
    // Гарантирует, что data_ загружен (ленивая загрузка). Вызывать под mtx_.
    void ensureLoadedUnlocked();

private:
    std::string path_;
    mutable std::mutex mtx_;
    nlohmann::json data_;
};
