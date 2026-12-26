# Smart Home

An ESP8266 classroom prototype that displays room conditions on an OLED screen and exchanges sensor readings and light commands with Firebase Realtime Database.

**Arduino C++ · ESP8266 · DHT11 · U8g2 · Firebase**

## Device data flow

```mermaid
flowchart LR
    S[Room sensors] --> E[ESP8266]
    E --> D[OLED display]
    E -->|PUT readings| F[(Firebase)]
    F -->|Polled light state| E
    E --> L[Light]
```

## How data moves

The [firmware](Smart_Home/Smart_Home.ino) reads temperature, humidity, distance, gas, and flame inputs. It uses distance to estimate occupancy.

| Direction | Database path | Behavior |
| --- | --- | --- |
| Device → Firebase | `/devices/{id}/sensors` | Sends readings, occupancy, and a timestamp on a three-second schedule |
| Firebase → Device | `/devices/{id}/controls` | Polls every two seconds for the `rgb_light` flag |

## Compile the prototype

1. Install the ESP8266 board package in Arduino IDE, plus ArduinoJson, the DHT sensor library, and U8g2.
2. Copy [secrets.h.example](Smart_Home/secrets.h.example) to `Smart_Home/secrets.h`. Fill in the Wi-Fi settings, Firebase database URL, and device ID locally. Git ignores this file.
3. Open `Smart_Home/Smart_Home.ino`, select the matching ESP8266 board, and choose **Verify** to compile without uploading.

## Limitations

This repository contains the firmware only. The sketch disables TLS certificate verification and sends database requests without authentication. Keep it isolated from production systems. The sensor thresholds are for demonstration only. Do not rely on this prototype for fire or gas detection.
