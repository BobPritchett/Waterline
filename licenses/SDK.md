# Waterline device software notices

These acknowledgments cover the ESP32-S3 application and the first-installation boot files. Keep this document and the accompanying license texts with redistributed binaries. The original Waterline source has its own MIT license. See [third-party notices](../THIRD_PARTY_NOTICES.md) for the display, LED, JSON and other library terms.

**This product includes software developed by Computing Services at Carnegie Mellon University (http://www.cmu.edu/computing/).** It includes software developed by the University of California, Berkeley. These acknowledgments apply to code in the network stack.

## Framework and runtime

| Material | Terms and notices |
| --- | --- |
| [Arduino-ESP32 3.3.13](https://github.com/espressif/arduino-esp32/tree/3.3.13) | Arduino Team, Espressif Systems, Ivan Grokhotkov, Hristo Gochkov, Nicholas Zambetti and other contributors. [LGPL 2.1 or later](LGPL-2.1.txt) and file-specific licenses. [MIT notices for ESPmDNS and UDP](sdk/Arduino-network.txt). The framework's `boot_app0.bin` initializes the OTA selection data. |
| [ESP-IDF 5.5.6](https://github.com/espressif/esp-idf/tree/a45de8ccca14543ede6e6342f1e16931a9c601ac) | Espressif Systems (Shanghai) and contributors. [Apache 2.0](Apache-2.0.txt), subject to the component terms below. Includes the ESP32-S3 bootloader and platform support. The build tools format the bootloader for the selected board. [Additional notices for endian and runtime support](sdk/IDF-support.txt). |
| Xtensa processor support and FreeRTOS Kernel 10.5.1 | [Tensilica and Cadence](sdk/Xtensa.txt) and [Amazon, Cadence and Espressif](sdk/FreeRTOS.txt), MIT. |
| [TLSF allocator](https://github.com/espressif/tlsf/tree/2867f6883a12920b1969ff9624c0ab0e4185c2ce) | [Matt Conte, BSD 3-Clause](sdk/TLSF.txt). |
| Newlib C and math libraries | [Newlib's collection of notices](sdk/Newlib.txt) from the Espressif Xtensa toolchain. The target is bare-metal Xtensa. Entries 21 and 22 in that file cover Linux targets. |
| GCC 14.4.0 runtime and libstdc++ | The build uses Espressif's Xtensa GCC toolchain, build 20261030. [GPL 3](GPL-3.0.txt) with the [GCC Runtime Library Exception 3.1](sdk/GCC-runtime-exception.txt) for the covered runtime files. [GNU's runtime licensing notes](https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html). |

## Networking and security

| Material | Terms and notices |
| --- | --- |
| Espressif precompiled radio archives | [Wi-Fi](https://github.com/espressif/esp32-wifi-lib/blob/dfacd38ed312995b46297f53b951c84634313490/LICENSE), [PHY](https://github.com/espressif/esp-phy-lib/blob/5695f4f38108658bc4a33e4712c1ebcb34911434/LICENSE) and [coexistence](https://github.com/espressif/esp-coex-lib/blob/fa152b3b6b2e3c5e3a57e55fcf4b005a4e28cef9/LICENSE) use [Apache 2.0](Apache-2.0.txt) at the revisions pinned by this ESP-IDF build. |
| [Espressif lwIP](https://github.com/espressif/esp-lwip/tree/c6f2f878e7b0f86033214b85547d579be43351e3) | [Swedish Institute of Computer Science](lwIP.txt) and [additional network, PPP and VJ notices](sdk/lwIP-additional.txt). These include the attribution requirements above. |
| [wpa_supplicant and hostapd](https://github.com/espressif/esp-idf/tree/a45de8ccca14543ede6e6342f1e16931a9c601ac/components/wpa_supplicant) | [Jouni Malinen and contributors, BSD](sdk/WPA.txt). Espressif integration under [Apache 2.0](Apache-2.0.txt). Joseph Birr-Pixton's fastpbkdf2 header carries a [CC0 dedication](https://creativecommons.org/publicdomain/zero/1.0/). |
| [Mbed TLS 3.6.7](https://github.com/espressif/mbedtls/blob/2b96dd8eebe880f304c69976b3c2fa0c5100cbb6/LICENSE) | Waterline uses the [Apache 2.0](Apache-2.0.txt) option for the Mbed TLS cryptographic library. |
| [micro-ecc](https://github.com/kmackay/micro-ecc/tree/24c60e243580c7868f4334a1ba3123481fe1aa48) | [Kenneth MacKay, BSD 2-Clause](sdk/micro-ecc.txt). Notice retained for the SDK bootloader support component. |
| [mDNS 1.15.1](https://components.espressif.com/components/espressif/mdns/versions/1.15.1), [network provisioning 1.0.5](https://components.espressif.com/components/espressif/network_provisioning/versions/1.0.5), [ESP diagnostics 1.3.4](https://components.espressif.com/components/espressif/esp_diagnostics/versions/1.3.4) | Espressif Systems and contributors, [Apache 2.0](Apache-2.0.txt). |
| [cJSON 1.7.19~2](https://components.espressif.com/components/espressif/cjson/versions/1.7.19~2) | [Dave Gamble and cJSON contributors, MIT](sdk/cJSON.txt). |

The component versions above come from the SDK's version manifest, dependency lock and headers. The review used the application's linker map and the ESP32-S3 bootloader inputs. The license texts include upstream copyright and attribution information. Individual source files retain their own notices. The build tools themselves are separate downloads.
