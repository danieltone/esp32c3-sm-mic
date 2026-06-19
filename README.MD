ESP32-C3 Super Mini + INMP441. The pin choices avoid the C3 Super Mini’s more problematic boot, UART, and reserved pins by using IO0, IO1, and IO3, which are listed as safe general GPIOs.

Pin map
Use this wiring:

INMP441 SCK → ESP32-C3 GPIO3.

INMP441 WS → ESP32-C3 GPIO1.

INMP441 SD → ESP32-C3 GPIO0.

INMP441 L/R → GND for left-channel data, which matches the sketch’s I2S\_CHANNEL\_FMT\_ONLY\_LEFT setting.

INMP441 VDD/VOD → 3V3 and GND → GND; the module is intended for 3.3V operation, not 5V.

If you later find your board only produces data with the opposite channel select, move L/R from GND to 3V3 and change the channel format in code from left to right. The INMP441 exposes channel selection on the L/R pin, and example I2S mic code commonly uses one-channel capture with that selection.

Sketch notes
The sketch I provided does four things:

Uses WiFiManager-style captive portal provisioning so first boot can come up as an AP and let you choose an SSID/password.

Configures I2S RX on the ESP32-C3 for the INMP441 with 16 kHz mono capture.

Hosts a tiny dashboard on port 80.

Streams PCM16 audio to the browser over a WebSocket on port 81.

For Arduino IDE, install the esp32 by Espressif core and select Esp32c3 Dev for this board, which matches published setup guidance for the ESP32-C3 Super Mini.

Libraries
You’ll need these Arduino libraries installed:

WiFi.h from the Espressif ESP32 core.

WebServer.h from the ESP32 core.

driver/i2s.h from the ESP32 core; example INMP441 sketches use the ESP32 I2S driver directly.

WiFiManager.h from the ESP32 WiFiManager fork, which supports captive portal fallback on ESP32 and documents autoConnect() behavior.

WebSocketsServer.h from the common Arduino WebSockets library; ESP32 WebSocket examples are widely used for live browser updates.

Behavior
On first boot, the sketch attempts to join saved Wi-Fi credentials and, if that fails, starts an AP named ESP32C3-MicSetup with password configureme; that matches the documented autoConnect() captive portal flow. After joining your network, browse to the board’s IP address and click Start audio to begin PCM playback in the browser.

Limits
This is a solid proof-of-concept path for voice-band streaming, but keep expectations modest: the ESP32-C3 has limited RAM and CPU compared with bigger ESP32 variants, so mono 16 kHz PCM is the right place to start. Also, INMP441 users have reported noise artifacts when the I2S clock stops and restarts, so the sketch keeps the I2S interface running continuously once initialized.

File
I’ve attached the starter Arduino sketch as a downloadable file. It includes:

The pin map above.

Captive portal provisioning.

An embedded HTML dashboard.

Browser-side PCM playback over WebSocket.

A few practical points before you flash it:

In Arduino IDE, select Board: Esp32c3 Dev.

If compilation fails on WiFiManager.h, install the ESP32 WiFiManager fork referenced in the sketch guidance.

If audio is silent, first test the mic by watching serial output and then try flipping L/R plus the channel format.

