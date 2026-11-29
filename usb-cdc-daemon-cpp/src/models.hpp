#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace waku {

struct TelemetryTemps {
    double temperature1 = 0.0;
    double temperature2 = 0.0;
    double temperature3 = 0.0;
    double deltaTemp12 = 0.0;
    double deltaTemp13 = 0.0;
    double deltaTemp23 = 0.0;
};

struct TelemetryFans {
    unsigned int fan0 = 0;
    unsigned int fan1 = 0;
    unsigned int fan2 = 0;
    unsigned int fan3 = 0;
};

struct TelemetryData {
    std::string clientId;
    std::string event;
    std::string units;
    TelemetryTemps temps;
    TelemetryFans fans;
};

struct Settings {
    std::string ssid;
    std::string password;
    std::string hostname = "waku-ctl.local";
    int telItv = 30000;
    bool setupDone = true;
    bool offlineMode = false;
    std::string units = "C";
    std::string mqttBroker;
    std::string mqttTopic;
    bool mqttEnable = false;
    std::string mqttUsername;
    std::string mqttPassword;
    int mqttPort = 1883;
    int fanPassthrough = -1;
    int screenRotation = 0;
    int currentScreen = 0;
};

struct LedSettings {
    int mode = 0;
    int speed = 10;
    uint32_t startColor = 0xFF0000;
    uint32_t endColor = 0x00FF00;
    int numLeds = 10;
};

struct FanCurvePoint {
    double temp = 30.0;
    int fan = 0;
};

struct FanConfig {
    int sensor = 0;
    int tempTh = 999;
    int dutyTh = -1;
    int sudDur = 1;
    int haltOn = 0;
    std::string units = "C";
    int mode = 0; // 0 = Curve, 1 = PID
    double pidKp = 1.60;
    double pidKi = 1.80;
    double pidKd = 0.10;
    double pidSetpoint = 30.0;
    int minDuty = 51;  // ~20% of 255
    int maxDuty = 255; // 100% of 255
    std::vector<FanCurvePoint> curves = {
        {30.0, 0}, {40.0, 30}, {50.0, 60}, {60.0, 80}, {70.0, 100}
    };
};

struct SensorDisplay {
    std::string subKeyName;
    std::string name;
    std::string value = "-";
    std::string unit;
};

inline std::string getTempUnit(const TelemetryData& td) {
    return td.units.empty() ? "°C" : td.units;
}

inline std::vector<SensorDisplay> makeDefaultSensorDisplays() {
    return {
        {"Temp0",   "Temperature sensor 0",         "-", "°C"},
        {"Temp1",   "Temperature sensor 1",         "-", "°C"},
        {"Temp2",   "Temperature sensor 2",         "-", "°C"},
        {"DTemp12", "Temperature sensor delta 1-2", "-", "°C"},
        {"DTemp13", "Temperature sensor delta 1-3", "-", "°C"},
        {"DTemp23", "Temperature sensor delta 2-3", "-", "°C"},
        {"Fan0",    "Fan Pump Speed",               "-", "RPM"},
        {"Fan1",    "Fan 1 Speed",                  "-", "RPM"},
        {"Fan2",    "Fan 2 Speed",                  "-", "RPM"},
        {"Fan3",    "Fan 3 Speed",                  "-", "RPM"},
    };
}

inline std::string formatSensorValue(const std::string& subKey, const TelemetryData& td) {
    char buf[32];
    if (subKey == "Temp0")   { std::snprintf(buf, sizeof(buf), "%.0f", td.temps.temperature1); return buf; }
    if (subKey == "Temp1")   { std::snprintf(buf, sizeof(buf), "%.0f", td.temps.temperature2); return buf; }
    if (subKey == "Temp2")   { std::snprintf(buf, sizeof(buf), "%.0f", td.temps.temperature3); return buf; }
    if (subKey == "DTemp12") { std::snprintf(buf, sizeof(buf), "%.0f", td.temps.deltaTemp12);  return buf; }
    if (subKey == "DTemp13") { std::snprintf(buf, sizeof(buf), "%.0f", td.temps.deltaTemp13);  return buf; }
    if (subKey == "DTemp23") { std::snprintf(buf, sizeof(buf), "%.0f", td.temps.deltaTemp23);  return buf; }
    if (subKey == "Fan0")    return std::to_string(td.fans.fan0);
    if (subKey == "Fan1")    return std::to_string(td.fans.fan1);
    if (subKey == "Fan2")    return std::to_string(td.fans.fan2);
    if (subKey == "Fan3")    return std::to_string(td.fans.fan3);
    return "-";
}

inline std::string detectPidPreset(double kp, double ki, double kd) {
    if (std::abs(kp - 1.2) < 0.02 && std::abs(ki - 1.2) < 0.02 && std::abs(kd - 0.08) < 0.015)
        return "Conservative";
    if (std::abs(kp - 1.6) < 0.02 && std::abs(ki - 1.8) < 0.02 && std::abs(kd - 0.10) < 0.015)
        return "Balanced";
    if (std::abs(kp - 2.0) < 0.02 && std::abs(ki - 2.0) < 0.02 && std::abs(kd - 0.20) < 0.015)
        return "Aggressive";
    if (std::abs(kp - 1.2) < 0.02 && std::abs(ki - 0.0) < 0.02 && std::abs(kd - 0.00) < 0.015)
        return "P only";
    return "Custom";
}

struct PidSimResult {
    std::vector<float> setpoints;
    std::vector<float> values;
    double finalValue = 0.0;
    double error = 0.0;
    double responseTimeSec = 0.0;
    bool settled = false;
};

inline PidSimResult simulatePidResponse(double kp, double ki, double kd, double targetSp) {
    constexpr double processK = 1.5;
    constexpr double processTimeConstant = 20.0;
    constexpr int processDelay = 5;
    const double alpha = -std::exp(-1.0 / processTimeConstant);
    const double beta = processK * (1.0 + alpha);
    constexpr int totalSteps = 400;
    constexpr int stepChange = 50;
    constexpr double dt = 0.05;

    double curVal = 0.0;
    double lastIn = 0.0;
    double iTerm = 0.0;
    std::vector<double> outBuf(processDelay + 10, 0.0);

    PidSimResult res;
    res.setpoints.reserve(totalSteps);
    res.values.reserve(totalSteps);

    double lastSp = 0.0;
    int changeStep = 0;

    for (int s = 0; s < totalSteps; ++s) {
        const double sp = (s < stepChange) ? 0.0 : targetSp;
        if (sp != lastSp) {
            changeStep = s;
            res.settled = false;
            lastSp = sp;
        }

        const double err = sp - curVal;
        const double pPart = kp * err;
        const double dPart = -kd * ((curVal - lastIn) / dt);
        lastIn = curVal;

        iTerm += ki * err * dt;
        const double tot = pPart + iTerm + dPart;
        const double maxOut = (targetSp > 0.0) ? (targetSp / processK) * 2.0 : 100.0;
        const double sat = std::max(-maxOut, std::min(maxOut, tot));

        // Anti-windup back-calculation
        const double diff = sat - tot;
        iTerm += dt * 1.0 * diff;
        iTerm = std::max(-1e6, std::min(1e6, iTerm));

        outBuf.push_back(sat);
        if (outBuf.size() > static_cast<std::size_t>(processDelay + 20)) {
            outBuf.erase(outBuf.begin());
        }

        const double delayed = (outBuf.size() > static_cast<std::size_t>(processDelay))
                                   ? outBuf[outBuf.size() - processDelay - 1]
                                   : 0.0;
        curVal = delayed * beta - curVal * alpha;
        if (curVal < 0.0) curVal = 0.0;

        res.setpoints.push_back(static_cast<float>(sp));
        res.values.push_back(static_cast<float>(curVal));

        if (!res.settled && sp > 0.0 && std::abs(curVal - sp) <= (0.02 * sp)) {
            res.responseTimeSec = (s - changeStep) * dt;
            res.settled = true;
        }
    }

    res.finalValue = curVal;
    res.error = curVal - targetSp;
    return res;
}

// --- nlohmann::json serialization ---

inline void from_json(const nlohmann::json& j, TelemetryTemps& t) {
    t.temperature1 = j.value("TEMP_1", 0.0);
    t.temperature2 = j.value("TEMP_2", 0.0);
    t.temperature3 = j.value("TEMP_3", 0.0);
    t.deltaTemp12  = j.value("DELTA_T1_T2", 0.0);
    t.deltaTemp13  = j.value("DELTA_T1_T3", 0.0);
    t.deltaTemp23  = j.value("DELTA_T2_T3", 0.0);
}

inline void from_json(const nlohmann::json& j, TelemetryFans& f) {
    f.fan0 = j.value("FAN_PUMP", 0u);
    f.fan1 = j.value("FAN_1", 0u);
    f.fan2 = j.value("FAN_2", 0u);
    f.fan3 = j.value("FAN_3", 0u);
}

inline void from_json(const nlohmann::json& j, TelemetryData& td) {
    td.clientId = j.value("client_id", "");
    td.event    = j.value("event", "");
    td.units    = j.value("units", "");
    if (j.contains("data") && j["data"].is_object()) {
        const auto& d = j["data"];
        if (d.contains("temps") && d["temps"].is_object()) td.temps = d["temps"].get<TelemetryTemps>();
        if (d.contains("fans")  && d["fans"].is_object())  td.fans  = d["fans"].get<TelemetryFans>();
    }
}

inline void to_json(nlohmann::json& j, const Settings& s) {
    j = nlohmann::json{
        {"ssid",            s.ssid},
        {"password",        s.password},
        {"hostname",        s.hostname},
        {"tel_itv",         s.telItv},
        {"setup_done",      s.setupDone},
        {"offline_mode",    s.offlineMode},
        {"units",           s.units},
        {"mqtt_broker",     s.mqttBroker},
        {"mqtt_topic",      s.mqttTopic},
        {"mqtt_enable",     s.mqttEnable},
        {"mqtt_username",   s.mqttUsername},
        {"mqtt_password",   s.mqttPassword},
        {"mqtt_port",       s.mqttPort},
        {"fan_passthrough", s.fanPassthrough},
        {"screen_rotation", s.screenRotation},
        {"current_screen",  s.currentScreen}
    };
}

inline void from_json(const nlohmann::json& j, Settings& s) {
    s.ssid           = j.value("ssid", "");
    s.password       = j.value("password", "");
    s.hostname       = j.value("hostname", "waku-ctl.local");
    s.telItv         = j.value("tel_itv", 30000);
    s.setupDone      = j.value("setup_done", true);
    s.offlineMode    = j.value("offline_mode", false);
    s.units          = j.value("units", "C");
    s.mqttBroker     = j.value("mqtt_broker", "");
    s.mqttTopic      = j.value("mqtt_topic", "");
    s.mqttEnable     = j.value("mqtt_enable", false);
    s.mqttUsername   = j.value("mqtt_username", "");
    s.mqttPassword   = j.value("mqtt_password", "");
    s.mqttPort       = j.value("mqtt_port", 1883);
    s.fanPassthrough = j.value("fan_passthrough", -1);
    s.screenRotation = j.value("screen_rotation", 0);
    s.currentScreen  = j.value("current_screen", 0);
}

inline void to_json(nlohmann::json& j, const LedSettings& l) {
    j = nlohmann::json{
        {"mode",        l.mode},
        {"speed",       l.speed},
        {"start_color", l.startColor},
        {"end_color",   l.endColor},
        {"num_leds",    l.numLeds}
    };
}

inline void from_json(const nlohmann::json& j, LedSettings& l) {
    l.mode       = j.value("mode", 0);
    l.speed      = j.value("speed", 10);
    l.startColor = j.value("start_color", 0xFF0000u);
    l.endColor   = j.value("end_color", 0x00FF00u);
    l.numLeds    = j.value("num_leds", 10);
}

inline void to_json(nlohmann::json& j, const FanCurvePoint& p) {
    j = nlohmann::json{{"temp", p.temp}, {"fan", p.fan}};
}

inline void from_json(const nlohmann::json& j, FanCurvePoint& p) {
    p.temp = j.value("temp", 30.0);
    p.fan  = j.value("fan", 0);
}

inline void to_json(nlohmann::json& j, const FanConfig& f) {
    j = nlohmann::json{
        {"sensor",       f.sensor},
        {"temp_th",      f.tempTh},
        {"duty_th",      f.dutyTh},
        {"sud_dur",      f.sudDur},
        {"halt_on",      f.haltOn},
        {"units",        f.units},
        {"mode",         f.mode},
        {"pid_kp",       f.pidKp},
        {"pid_ki",       f.pidKi},
        {"pid_kd",       f.pidKd},
        {"pid_setpoint", f.pidSetpoint},
        {"min_duty",     f.minDuty},
        {"max_duty",     f.maxDuty},
        {"curves",       f.curves}
    };
}

inline void from_json(const nlohmann::json& j, FanConfig& f) {
    f.sensor      = j.value("sensor", 0);
    f.tempTh      = j.value("temp_th", 999);
    f.dutyTh      = j.value("duty_th", -1);
    f.sudDur      = j.value("sud_dur", 1);
    f.haltOn      = j.value("halt_on", 0);
    f.units       = j.value("units", "C");
    f.mode        = j.value("mode", 0);
    f.pidKp       = j.value("pid_kp", 1.60);
    f.pidKi       = j.value("pid_ki", 1.80);
    f.pidKd       = j.value("pid_kd", 0.10);
    f.pidSetpoint = j.value("pid_setpoint", 30.0);
    f.minDuty     = j.value("min_duty", 51);
    f.maxDuty     = j.value("max_duty", 255);
    if (j.contains("curves") && j["curves"].is_array()) {
        f.curves = j["curves"].get<std::vector<FanCurvePoint>>();
    }
}

} // namespace waku
