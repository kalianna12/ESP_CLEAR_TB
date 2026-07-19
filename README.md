# ESP32-P4/C6 Clean BSP Foundation

This project is a clean firmware base for the ESP32-P4 Function EV Board with
the on-board ESP32-C6 used as its ESP-Hosted Wi-Fi coprocessor.

Included:

- JD9366 800x1280 MIPI-DSI display and I2C touch initialization
- ESP-Brookesia phone home screen and Settings app
- Wi-Fi scan, password entry, connection, NVS credential storage, and saved-network reconnect
- BSP codec initialization plus volume control in Settings
- SPIFFS image containing the home background and music assets

Not included: external web content, EEG/ADS data acquisition, waveform transport, or stimulus-processing code.

## Build and flash

Open an ESP-IDF 5.5.3 terminal, then run:

```powershell
idf.py build
idf.py -p COMx flash monitor
```

The first screen is the Brookesia home screen. Open **Settings**, then select
**Wi-Fi** to scan and connect. Credentials are retained in NVS for automatic
reconnect after a restart.
