# Wi-Fi CSI Motion Detection with ESP32

This repository has two implementations:

| Version | Folders | Framework | Board |
|---|---|---|---|
| Two-board motion detector | `sender/`, `receiver/`, `website/` | ESP-IDF | 2 x ESP32 DevKit V1 |
| CSI capture | `zephyr/` | Zephyr RTOS | ESP32-S3 |

The sections below describe the ESP-IDF version, except the Zephyr section at
the end.

Detects movement from changes in the Wi-Fi signal (Channel State Information),
with no camera or PIR sensor. Motion lights an LED and shows up on a local
web page.

## How it works

```
Sender --ESP-NOW--> Receiver --HTTP POST--> server.py --> Browser
                       |
                      LED
```

1. The **sender** broadcasts a small ESP-NOW packet every 10 ms.
2. The **receiver** reads the CSI of each packet. A moving body changes the
   signal paths, which changes the CSI.
3. It computes a motion score and compares it with the room's quiet level.
4. While motion is active, the LED is on and an event is sent to the website
   every second.

## Hardware

- 2 x ESP32 DevKit V1 (built-in LED on GPIO2)
- A 2.4 GHz Wi-Fi network
- A laptop on the same network
- 2 x USB data cables

## Software

- ESP-IDF v6.0.1
- Python 3 (standard library only)

## Project structure

| Path | Contents |
|---|---|
| `sender/` | ESP-NOW transmitter; finds the router's channel |
| `receiver/main/main.c` | Wi-Fi connection and CSI capture |
| `receiver/main/motion_led.c` | Motion score, thresholds and LED |
| `receiver/main/notify.c` | Sends motion events over HTTP |
| `website/server.py` | Web server with status and history |

## Setup

1. In both `sender/main` and `receiver/main`, copy `app_conf.example.h` to
   `app_conf.h` and fill in your values. `app_conf.h` is ignored by Git.
2. Find your laptop's IP address (`ipconfig`) and put it in `SERVER_URL`.
   Keep the `:8000` port.
3. In each ESP project:

   ```
   idf.py set-target esp32
   idf.py -p COMx flash monitor
   ```

4. On the laptop:

   ```
   cd website
   python server.py
   ```

5. Open `http://localhost:8000`. Wait for `Calibration done` in the receiver
   monitor, then move between the boards.

## Detection method

- Amplitude of each subcarrier is estimated as `|I| + |Q|`.
- Values are divided by their mean to cancel overall gain changes.
- The score is the smoothed difference from the recent average.
- Separate on and off thresholds (hysteresis) follow the quiet level.
- If motion stays on too long, the receiver recalibrates.

## Troubleshooting

| Symptom | Check |
|---|---|
| `Connecting to Wi-Fi` repeats | Wi-Fi name and password |
| `Router not found` on sender | Wi-Fi name in the sender's `app_conf.h` |
| `Send failed` | Laptop IP, `:8000` port and firewall |
| No `Score` lines | Sender is powered and on the same channel |
| COM port busy | Close other serial monitors |

## Limitations

- The website works on the local network only and has no login.
- History is cleared when the server stops.
- Results depend on board placement and the room.

## Zephyr version

Reads Wi-Fi CSI on an ESP32-S3 using Zephyr RTOS.

Set your Wi-Fi name and password before building. Run these from your Zephyr
workspace, replacing `<board>` with your board target and the path with the
location of `zephyr/`:

```
west blobs fetch hal_espressif
west build -p always -b <board> path/to/zephyr
west flash
west espressif monitor
```

