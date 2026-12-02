# waku-ctl - The open source water cooling controller.

![waku-ctl banner](media/header.png)

waku-ctl is an open-source water cooling controller designed to give you ultimate command over your custom water loop, freeing you from the limitations of BIOS profiles and proprietary software.

This project contains the hardware and software for the waku-ctl device.

## Support the Project

If you find waku-ctl useful, please consider supporting its development through a small donation. Your support will help grow the project and bring new features to life!

## How to get an assembled board

I'm happy to assemble a board for you for a fee, just drop me a message via email at me[at]nikolai[dot]one.

## Features

*   **Web Interface:** A user-friendly web interface for configuration and monitoring.
*   **Fan Control:**
    *   Control up to 4 fans/pumps.
    *   Customizable fan curves based on temperature readings.
    *   PID controller for precise temperature management.
    *   Set alarms for fan RPM and temperature thresholds.
    *   Configure step up/down duration for smooth fan speed transitions.
    *   Option to halt the PC on alarm conditions.
*   **Temperature Monitoring:**
    *   Supports three temperature sensors.
    *   Possibility to use deltas between sensors
    *   Display temperatures in Celsius or Fahrenheit.
*   **ARGB Lighting Control:**
    *   Control two separate ARGB headers.
    *   Multiple lighting effects: Static, 2-color wave, 2-color moving, and rainbow.
    *   Pass-through mode from an external ARGB source.
    *   Adjust effect speed and the number of LEDs.
*   **Connectivity:**
    *   WiFi connectivity with support for offline (Access Point) mode.
    *   MQTT support for telemetry data.
    *   USB-CDC daemon for HWiNFO64 integration.
*   **On-device Display:**
    *   OLED screen to display system status, temperatures, fan speeds, and RGB modes.
*   **Hardware:**
    *   Open-source PCB and 3D printable case design.
    *   Based on the powerful ESP32-S3 microcontroller.

## Structure

*   `/pcb`: Contains the PCB design files from Altium.
*   `/case`: Contains the STL files for the 3D printable case.
*   `/src`: Contains the source code for the ESP32 firmware.
*   `/data`: Contains the web interface files.
*   `/usb-cdc-daemon-cpp`: Contains the C++20 / Dear ImGui system tray daemon for Linux and Windows (with HWiNFO64 integration on Windows).

The firmware is built using **Espressif ESP-IDF** (`v5.4+`) with `arduino-esp32` as an IDF component.

## Building the Firmware (ESP-IDF)

1.  Install [ESP-IDF v5.4+](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) (or the ESP-IDF extension for Visual Studio Code).
2.  Clone this repository and open an ESP-IDF terminal in the repository root.
3.  Build both the firmware (`build/waku-ctl.bin`) and the LittleFS web UI image (`build/spiffs.bin`):
    ```bash
    idf.py set-target esp32s3
    idf.py build
    ```
4.  Flash the firmware, partition table, and LittleFS image to your connected ESP32-S3 board:
    ```bash
    idf.py -p /dev/ttyUSB0 flash
    ```
5.  Reset the device and connect to its access point under the name of `"waku-ctl"` to finish setup.

### Building the USB CDC tray daemon for HWInfo64 integration

1.  Install a C++20 compiler and [CMake](https://cmake.org/download/) (>= 3.20) (plus X11/Wayland/OpenGL dev headers on Linux).
2.  Configure and build (CMake automatically fetches `nlohmann/json`, `glfw`, `imgui`, and `stb`):
    ```bash
    cmake -S usb-cdc-daemon-cpp -B usb-cdc-daemon-cpp/build -DCMAKE_BUILD_TYPE=Release
    cmake --build usb-cdc-daemon-cpp/build --config Release -j
    ```
3.  Run the resulting `waku-ctl-manager` binary (on Windows, check HWiNFO64 to see telemetry).

### PCB layout

![waku-ctl pcb](media/pcb.png)

### PCB schematic

![waku-ctl schematic](media/schematic.png)
Also available in [PDF format](media/schematic.pdf).

## UI

[<img src="media/ui-1.png" width="49%">](media/ui-1.png)
[<img src="media/ui-2.png" width="49%">](media/ui-2.png)
[<img src="media/ui-3.png" width="49%">](media/ui-3.png)
[<img src="media/ui-4.png" width="49%">](media/ui-4.png)
[<img src="media/ui-5.png" width="49%">](media/ui-5.png)

## Standalone UI

[<img src="media/wui-1.png" width="49%">](media/wui-1.png)
[<img src="media/wui-2.png" width="49%">](media/wui-2.png)
[<img src="media/wui-3.png" width="49%">](media/wui-3.png)
[<img src="media/wui-4.png" width="49%">](media/wui-4.png)
[<img src="media/wui-5.png" width="49%">](media/wui-5.png)

---

_This project is dedicated to my dad, Alexander Danylchyk who taught me a lot and inspired me to pursue an engineering carrer. You are dearly missed._

