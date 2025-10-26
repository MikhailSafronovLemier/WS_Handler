#pragma once
#include <nlohmann/json.hpp>
#include "../SettingsStorage.hpp"

/**
 * Обработчик RS232 запросов через WebSocket.
 *
 * Поддерживаемые входы:
 *  - {"get_rs232_settings": null}
 *  - {"set_rs232_settings": {...}}
 *  - "плоский" формат {...} (например: {"baud_rate":9600,"parity":"EVEN",...})
 *
 * Выход всегда JSON-строка (dump), чтобы соответствовать сигнатуре вызова из RequestHandler.
 */
class RS232SettingsHandler {
public:
    // Универсальная точка входа (совместима с существующим RequestHandler)
    // Принимает JSON-объект запроса, возвращает JSON-строку ответа.
    static std::string handleRequest(const nlohmann::json& req);

    // Распознаёт плоский RS232-пакет
    static bool looksLikeFlatRS232(const nlohmann::json& req);

private:
    // Внутренние обработчики возвращают JSON-объект ответа
    static nlohmann::json handleGet();
    static nlohmann::json handleSet(const nlohmann::json& rs_payload);

    // Вспомогательная логика
    static std::string normalizeParity(std::string v);
    static std::string normalizeFlow(std::string v);
    static bool validate(const nlohmann::json& rs, std::string& err);

    // Путь к settings.json: можно переопределить через -DSETTINGS_PATH="...".
    static const char* settingsPath();
};
