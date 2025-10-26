#include "../../include/handlers/RS232SettingsHandler.hpp"
#include "../../include/SettingsStorage.hpp"

#include <algorithm>
#include <iostream>

using nlohmann::json;

// ===== helpers =====
static std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return std::toupper(c); });
    return s;
}

const char* RS232SettingsHandler::settingsPath() {
#ifdef SETTINGS_PATH
    return SETTINGS_PATH;
#else
    return "settings.json";
#endif
}

// ===== public =====
std::string RS232SettingsHandler::handleRequest(const json& req) {
    json resp;

    // GET
    if (req.contains("get_rs232_settings")) {
        resp = handleGet();
        return resp.dump();
    }

    // SET (обёрнутый формат)
    if (req.contains("set_rs232_settings")) {
        const json& payload = req.at("set_rs232_settings");
        if (!payload.is_object()) {
            resp = {{"error","Invalid RS232 payload"}};
            return resp.dump();
        }
        resp = handleSet(payload);
        return resp.dump();
    }

    // SET (плоский формат)
    if (looksLikeFlatRS232(req)) {
        resp = handleSet(req);
        return resp.dump();
    }

    // Не наш пакет — вернём нейтральную ошибку (пусть общий роутер решит)
    resp = {{"error","Unknown request type"}};
    return resp.dump();
}

bool RS232SettingsHandler::looksLikeFlatRS232(const json& req) {
    static const char* keys[] = {"baud_rate","data_bits","stop_bits","parity","flow_control"};
    int hit = 0;
    for (auto k: keys)
        if (req.contains(k))
            ++hit;
    return hit >= 2; // 2+ ключей достаточно, чтобы посчитать это RS232-пакетом
}

// ===== private =====
json RS232SettingsHandler::handleGet() {
    std::cout << "RS232SettingsHandler: GET RS232 settings request detected\n";
    SettingsStorage storage(settingsPath());
    if (!storage.load()) {
        return {{"error","Failed to load settings.json"}};
    }
    json rs = storage.getRS232();
    if (!rs.is_object() || rs.empty()) {
        return {{"error","RS232 section not found in settings.json"}};
    }
    std::cout << "RS232SettingsHandler: Sending settings: " << rs.dump(2) << std::endl;
    return rs;
}

json RS232SettingsHandler::handleSet(const json& rs_payload) {
    std::cout << "RS232SettingsHandler: SET RS232 request detected\n";

    if (!rs_payload.is_object()) {
        return {{"error","Invalid RS232 payload"}};
    }

    // Скопируем и нормализуем строковые поля
    json rs = rs_payload;

    if (rs.contains("parity") && rs["parity"].is_string())
        rs["parity"] = normalizeParity(rs["parity"].get<std::string>());

    if (rs.contains("flow_control") && rs["flow_control"].is_string())
        rs["flow_control"] = normalizeFlow(rs["flow_control"].get<std::string>());

    // Подтянуть дефолты из файла, если каких-то полей нет
    SettingsStorage storage(settingsPath());
    if (!storage.load()) {
        return {{"error","Failed to load settings.json"}};
    }
    json current = storage.getRS232();
    if (!current.is_object()) current = json::object();

    if (!rs.contains("baud_rate")     && current.contains("baud_rate"))     rs["baud_rate"]     = current["baud_rate"];
    if (!rs.contains("data_bits")     && current.contains("data_bits"))     rs["data_bits"]     = current["data_bits"];
    if (!rs.contains("stop_bits")     && current.contains("stop_bits"))     rs["stop_bits"]     = current["stop_bits"];
    if (!rs.contains("parity")        && current.contains("parity"))        rs["parity"]        = normalizeParity(current["parity"].get<std::string>());
    if (!rs.contains("flow_control")  && current.contains("flow_control"))  rs["flow_control"]  = normalizeFlow(current["flow_control"].get<std::string>());

    // Валидация
    std::string err;
    if (!validate(rs, err)) {
        return {{"error", err}};
    }

    // Сохранить в settings.json
    if (!storage.setRS232(rs) || !storage.save()) {
        return {{"error","Failed to save settings.json"}};
    }

    // Здесь можно применить реальные параметры порта (termios/tcsetattr), если модуль присутствует
    // applySerialConfig(rs);

    std::cout << "RS232SettingsHandler: Applied RS232 settings: " << rs.dump(2) << std::endl;

    return {{"result","ok"}, {"rs232", rs}};
}

std::string RS232SettingsHandler::normalizeParity(std::string v) {
    auto V = upper(v);
    if (V == "EVEN") return "Even";
    if (V == "ODD")  return "Odd";
    return "None";
}

std::string RS232SettingsHandler::normalizeFlow(std::string v) {
    auto V = upper(v);
    if (V == "RTSCTS" || V == "RTS/CTS")   return "RTS/CTS";
    if (V == "XONXOFF" || V == "XON/XOFF") return "XON/XOFF";
    return "None";
}

bool RS232SettingsHandler::validate(const json& rs, std::string& err) {
    if (!rs.contains("baud_rate") || !rs["baud_rate"].is_number_integer()) {
        err = "baud_rate must be integer"; return false;
    }
    const int br = rs["baud_rate"];
    switch (br) {
        case 110: case 300: case 600: case 1200: case 2400: case 4800:
        case 9600: case 19200: case 38400: case 57600: case 115200:
            break;
        default: err = "unsupported baud_rate"; return false;
    }

    if (!rs.contains("data_bits") || !rs["data_bits"].is_number_integer()) {
        err = "data_bits must be integer"; return false;
    }
    if (rs["data_bits"] < 5 || rs["data_bits"] > 8) {
        err = "data_bits must be 5..8"; return false;
    }

    if (!rs.contains("stop_bits") || !rs["stop_bits"].is_number_integer()) {
        err = "stop_bits must be integer"; return false;
    }
    if (rs["stop_bits"] != 1 && rs["stop_bits"] != 2) {
        err = "stop_bits must be 1 or 2"; return false;
    }

    if (!rs.contains("parity") || !rs["parity"].is_string()) {
        err = "parity must be string"; return false;
    }
    if (!rs.contains("flow_control") || !rs["flow_control"].is_string()) {
        err = "flow_control must be string"; return false;
    }
    return true;
}
