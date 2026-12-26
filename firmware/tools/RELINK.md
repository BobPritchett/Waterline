# Modifying and relinking Waterline

The ZIP includes the Waterline sources, build configuration, scripts, startup tests, and unmodified sources for the Arduino-ESP32 core, ESP32-S3 variant and linked Arduino libraries, Adafruit NeoPixel and ArduinoJson. The exact release commit is in `manifest.json`. The complete repository is at [BobPritchett/Waterline](https://github.com/BobPritchett/Waterline). No device dump, password, signing key or online account is needed to build, relink or install a modified application.

Arduino-ESP32 3.3.13 uses [LGPL 2.1 or later](licenses/LGPL-2.1.txt) with individual exceptions. Adafruit NeoPixel 1.15.2 uses [LGPL 3 or later](licenses/Adafruit-NeoPixel-LGPL-3.0.txt) with [GPL 3](licenses/GPL-3.0.txt). The included source files retain their copyright notices. Waterline permits modification, replacement and relinking of the libraries and reverse engineering for debugging those changes. The MIT license for Waterline does not supersede third-party terms.

## Build the supplied sources

Use a short, writable, private path. Install Python 3.12, then from the extracted ZIP create an isolated build environment. The first build downloads the platform tools and remaining dependencies. PowerShell example:

~~~powershell
python -m venv .build-env
$py = '.\.build-env\Scripts\python.exe'
$env:PLATFORMIO_CORE_DIR = Join-Path $PWD '.pio-core'
& $py -m pip install platformio==6.2.0
# Windows only, if long paths are disabled
& $py firmware/tools/prepare_sdk.py
& $py -m platformio run -d firmware -e knob -e diagnostic
~~~

The build uses [pioarduino 55.03.313](https://github.com/pioarduino/platform-espressif32/releases/tag/55.03.313), [Arduino-ESP32 3.3.13 and its S3 SDK](https://github.com/espressif/arduino-esp32/releases/tag/3.3.13), [LovyanGFX 1.3.1](https://github.com/lovyan03/LovyanGFX/tree/1.3.1), ArduinoJson 7.4.2 and Adafruit NeoPixel 1.15.2. The SDK uses ESP-IDF 5.5.6. See [the SDK inventory](licenses/SDK.md) and [font sources](licenses/DISPLAY.md). The SDK and general-purpose build tools are separate upstream downloads. The release uses the checked-in Waterline Bold header.

## Replace a library

Edit the supplied sources in `libraries/`. Keep interfaces and board settings compatible. Copy the modified files into the dedicated build environment created above. Keep the same shell and PlatformIO core directory. This example overlays only the extracted build's dependencies.

~~~powershell
$core = Join-Path $env:PLATFORMIO_CORE_DIR 'packages/framework-arduinoespressif32'
if (!(Test-Path "$core/cores/esp32")) { throw 'Check the isolated core directory' }
Copy-Item 'libraries/Arduino-ESP32/*' -Recurse -Force -Destination $core
foreach ($target in 'knob','diagnostic') {
    foreach ($name in 'Adafruit NeoPixel','ArduinoJson') {
        $dest = "firmware/.pio/libdeps/$target/$name"
        if (Test-Path $dest) { Copy-Item "libraries/$name/*" -Recurse -Force -Destination $dest }
    }
}
& $py -m platformio run -d firmware -e knob -e diagnostic -t clean
& $py -m platformio run -d firmware -e knob -e diagnostic
~~~

If the package manager refreshes a dependency, confirm the modified files remain in the build tree before installing. On an already commissioned Waterline device with the matching layout, back up the device and follow the [application-only flash procedure](firmware/README.md#backup-diagnostic-and-flash) with the newly built `firmware/.pio/build/knob/firmware.bin` at 0x10000. For a stock unit follow the complete first installation there. The ZIP installer verifies the published images and is unnecessary for modified builds. Keep custom builds separate from official downloads.
