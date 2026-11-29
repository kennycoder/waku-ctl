#include "../src/app_state.hpp"
#include "../src/models.hpp"
#include "../src/protocol.hpp"

#include <cassert>
#include <iostream>
#include <string>

static void testJsonStreamExtractor() {
    waku::JsonStreamExtractor ex;

    // Leading noise + split JSON object + back-to-back object + braces inside string
    std::string chunk1 = "booting...\n{\"event\":\"telemetry\",\"note\":\"{hello}\",\"data\":{\"temps\":{\"TEMP_1\":32";
    std::string chunk2 = "},\"fans\":{\"FAN_PUMP\":1500}}}{\"sensors\":[\"Temp1\",\"Temp2\"]}{\"partial\":";

    ex.feed(chunk1.data(), chunk1.size());
    auto objs1 = ex.takeObjects();
    assert(objs1.empty());

    ex.feed(chunk2.data(), chunk2.size());
    auto objs2 = ex.takeObjects();
    assert(objs2.size() == 2);
    assert(objs2[0].find("\"TEMP_1\":32") != std::string::npos);
    assert(objs2[1] == "{\"sensors\":[\"Temp1\",\"Temp2\"]}");
}

static void testTelemetryDispatch() {
    waku::AppState state;
    std::string msg = R"({
        "client_id": "waku-1",
        "event": "telemetry",
        "units": "°C",
        "data": {
            "temps": {"TEMP_1": 34.0, "TEMP_2": 29.0, "TEMP_3": 25.0, "DELTA_T1_T2": 5.0, "DELTA_T1_T3": 9.0, "DELTA_T2_T3": 4.0},
            "fans": {"FAN_PUMP": 2400, "FAN_1": 1200, "FAN_2": 1100, "FAN_3": 0}
        }
    })";

    waku::dispatchJsonMessage(msg, state);

    std::lock_guard<std::mutex> lock(state.dataMutex);
    assert(state.sensorData[0].value == "34");
    assert(state.sensorData[0].unit == "°C");
    assert(state.sensorData[6].value == "2400");
    assert(state.sensorData[6].unit == "RPM");
}

static void testSettingsAndCurvesDispatch() {
    waku::AppState state;
    waku::dispatchJsonMessage(R"({"ssid":"MyNet","hostname":"waku.local","setup_done":true,"units":"F"})", state);
    {
        std::lock_guard<std::mutex> lock(state.settingsMutex);
        assert(state.currentSettings.ssid == "MyNet");
        assert(state.currentSettings.units == "F");
        assert(state.currentSettings.setupDone == true);
    }

    waku::dispatchJsonMessage(R"({"FAN_0":{"sensor":1,"mode":1,"pid_kp":1.6,"pid_ki":1.8,"pid_kd":0.1}})", state);
    {
        std::lock_guard<std::mutex> lock(state.fanMutex);
        assert(state.fanConfigs["FAN_0"].sensor == 1);
        assert(state.fanConfigs["FAN_0"].mode == 1);
        assert(waku::detectPidPreset(state.fanConfigs["FAN_0"].pidKp,
                                     state.fanConfigs["FAN_0"].pidKi,
                                     state.fanConfigs["FAN_0"].pidKd) == "Balanced");
    }
}

static void testPidSimulationAndPresets() {
    assert(waku::detectPidPreset(1.2, 1.2, 0.08) == "Conservative");
    assert(waku::detectPidPreset(1.6, 1.8, 0.10) == "Balanced");
    assert(waku::detectPidPreset(2.0, 2.0, 0.20) == "Aggressive");
    assert(waku::detectPidPreset(1.2, 0.0, 0.00) == "P only");
    assert(waku::detectPidPreset(0.5, 0.5, 0.05) == "Custom");

    auto sim = waku::simulatePidResponse(1.6, 1.8, 0.10, 35.0);
    assert(sim.setpoints.size() == 400);
    assert(sim.values.size() == 400);
    assert(sim.settled == true);
    assert(sim.responseTimeSec > 0.0);
}

int main() {
    testJsonStreamExtractor();
    testTelemetryDispatch();
    testSettingsAndCurvesDispatch();
    testPidSimulationAndPresets();
    std::cout << "All waku_ctl_tests passed!\n";
    return 0;
}
