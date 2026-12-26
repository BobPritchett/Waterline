# Waterline credits and licenses

Bob Pritchett designed Waterline. Its original code is [MIT licensed](LICENSE). The projects below retain their own licenses. Each firmware release ZIP includes the installer, notices, application source, corresponding Arduino-ESP32 and Adafruit NeoPixel sources, and relinking instructions in `RELINK.md`. Keep these materials with the downloads.

## Browser demo and protocol research

The dashboard and simulator use browser APIs and the Python standard library. [node-qrcode 1.5.4](https://github.com/soldair/node-qrcode) (MIT, copyright © 2012 Ryan Day) generated the fictional Wi-Fi QR pattern and the training video QR pattern in `dial.js`. The firmware also uses the training video pattern. Only the resulting patterns are included. The standalone HTML carries the Waterline license and generator credit in its footer.

Thanks to the authors of [node-intellicenter](https://github.com/parnic/node-intellicenter), [pyintellicenter](https://github.com/joyfulhouse/pyintellicenter) and [Pentameter](https://pkg.go.dev/github.com/astrostl/pentameter/intellicenter) for documenting the controller protocol. These MIT-licensed projects are [research references](README.md#community-protocol-references). Waterline implements its own client.

## Firmware

The [build configuration](firmware/platformio.ini) pins the platform and libraries. The [board guide](firmware/README.md#board-and-tools) links to ELECROW’s documentation and hardware examples.

| Project | Use and notices |
| --- | --- |
| [ArduinoJson 7.4.2](https://github.com/bblanchon/ArduinoJson) | Panel messages and configuration. [MIT, Benoit Blanchon](licenses/ArduinoJson.txt). |
| [LovyanGFX 1.3.1](https://github.com/lovyan03/LovyanGFX) | Display and graphics. [BSD-2-Clause and MIT notices](licenses/LovyanGFX.txt) include lovyan03, Bodmer’s TFT_eSPI, Adafruit GFX and Adafruit ILI9341. |
| [QRCode](https://github.com/ricmoo/QRCode) | Setup codes. LovyanGFX includes a version modified by lovyan03, based on Richard Moore’s [MIT-licensed library](licenses/QRCode.txt). |
| [Adafruit NeoPixel 1.15.2](https://github.com/adafruit/Adafruit_NeoPixel) | Base LEDs. Phil Burgess and contributors for Adafruit Industries. [LGPL 3.0](licenses/Adafruit-NeoPixel-LGPL-3.0.txt) or later, incorporating the [GPL 3.0](licenses/GPL-3.0.txt). The ESP driver credits Lucian Copeland for Adafruit Industries (2020) and uses [Apache 2.0](licenses/Apache-2.0.txt) code © 2015–2020 Espressif Systems (Shanghai) PTE LTD. |
| [Arduino-ESP32 3.3.13](https://github.com/espressif/arduino-esp32) | Arduino core and hardware services. [LGPL 2.1](licenses/LGPL-2.1.txt) or later, with component-specific terms. |
| [ESP-IDF](https://github.com/espressif/esp-idf) | Espressif SDK. [Apache 2.0](licenses/Apache-2.0.txt) with separate terms for individual components, including [lwIP](licenses/lwIP.txt), [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) and vendor binaries. |

The [display inventory](licenses/DISPLAY.md) covers the bundled fonts, the Waterline Bold bitmap adaptation of Liberation Sans Bold and the QR code notices. The [SDK inventory](licenses/SDK.md) identifies the reviewed bootloader, runtime, network and vendor components and their notices. Settings → About on the knob links these credits to the license texts.

Development and commissioning use [PlatformIO](https://github.com/platformio/platformio-core), [pioarduino](https://github.com/pioarduino/platform-espressif32), [pySerial](https://github.com/pyserial/pyserial) and [esptool](https://github.com/espressif/esptool). Install these tools separately.

## Before distributing a binary or a preloaded knob

This inventory covers the source release. For each compiled release, inspect the linked components, fonts, bootloader and SDK binaries. Preserve their applicable notices and license texts alongside the image. Check redistribution rights for the exact SDK and font versions.

For statically linked LGPL libraries, identify the libraries prominently, provide the required licenses and corresponding library source, including changes, and supply the application code and build materials needed to relink with modified libraries. Allow debugging of those modifications. Include installation information when required. See [LGPL 2.1 §6](licenses/LGPL-2.1.txt) and [LGPL 3 §4](licenses/Adafruit-NeoPixel-LGPL-3.0.txt).

The source release and browser demo do not require a dedicated licenses screen on the knob. If a distributed firmware build displays copyright notices at runtime, include the applicable LGPL library copyright notices there and indicate where to find the license copies. A short About screen can help people find the notices. It does not replace the release materials.
