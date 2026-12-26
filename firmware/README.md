# Waterline on the ELECROW rotary display

**WL-1.3.2-r1** runs on the 240 × 240 silver CrowPanel rotary DHE38128D. Use a 5 V USB supply rated for at least 1 A. The knob uses its own Wi-Fi connection, clock, direct IntelliCenter connection and flash journals. It does not depend on the PC dashboard. A public time server is used for clock synchronization. No telemetry goes to that server.

For USB installation without PlatformIO, download **first-install** for a stock unit or **update** for a working Waterline knob from [GitHub Releases](https://github.com/BobPritchett/Waterline/releases/latest). Verify the ZIP against `SHA256SUMS.txt` and follow the enclosed `INSTALL.md`.

## Use the knob

1. Turn the ring through the available dials, Settings and Help. The usual order is Master Spa, Pool Spa, Pool, Settings, Help. **A firm click on an awake equipment dial starts or stops it immediately.** Use a light tap for on-screen buttons. A switch click cancels the tap, even over a button.
2. Press to open Settings or Help. Turn to choose an item or scroll. Press to select, or tap Back. Lists stop at their ends. In Settings → Daily log, turn for dates, tap the graph for minute readings and turn to scroll. Blue is water and amber is air.
3. In Settings → Enter Demo, check for the Demo mark before trying controls. Demo has three synthetic dials and a speed setting. To leave, turn to Settings, press, turn to Exit Demo just above Back and press again. Rebooting also exits Demo. Re-entering starts fresh. The browser installation picker and simulated phone are browser-only.
4. The screen stays lit. During interaction and while a spa runs, it uses the selected brightness. After 30 seconds of inactivity it uses 70% of that setting with pool heat enabled or 50% otherwise. The first tap, turn or press works immediately. The usual brief input guard still applies when a page changes automatically. The dial returns to an active spa after 15 seconds and alternates between two running spas every 15 seconds. With neither running, menus time out in 15 seconds and the log in 60.

Open **Help → Watch video** to scan the training QR code with your phone. Press or tap Back to return to the written instructions. **Settings → About** shows the build, credit and website. Turn for notices.

In **Settings → Equipment**, tap the name arrows to choose a pool or spa. Tap **Heat to**, turn the ring to set a starting temperature from 40° through 104° and press to save. Each equipment slot keeps a separate preference in local nonvolatile memory. A running session keeps its current setting. Tap the temperature on the live dial to change just that session. Demo uses temporary preferences. Back or idle timeout discards pending edits.

Off dials hide the water temperature. Active dials show Fahrenheit with a hanging degree mark. “Heating to” reflects panel demand. With a usable forecast and synchronized clock, the dial shows the requested target and approximate local arrival time. The time predicts the likely peak in cold weather. A filled Air or Lights button indicates an active accessory. The five base LEDs follow the displayed running spa’s applied light color, with an approximation for changing shows. Turning off the spa or lights stops the glow.

On an active spa view, the streams visualize reported circulation. The spa body and its linked circuit must both be active, with one matching pump assignment and measured RPM or flow within 5% of its assigned speed. An independently reported active blower circuit on that panel adds hollow bubbles. The animations disappear on loss of fresh data. They cannot verify flow at a particular nozzle, prove air output or authorize equipment control. External changes normally appear on the next 15-second poll.

## Device diagnostics

Outside Demo, open **Settings → Network**. Lightly tap **Tap for details** and turn the ring clockwise three clicks to **Device**, the last page. Tap **Back** to return to Network. Viewing diagnostics leaves Wi-Fi settings unchanged.

Readings refresh every second. Memory figures cover the internal heap only. External PSRAM and the flash journal are separate.

- **Uptime** counts from boot in `HH:MM:SS`, switching to days and `HH:MM` after 24 hours.
- **Free heap** shows available memory in KiB, or bytes below 1 KiB.
- **Min free** shows the lowest free memory since boot. The allocator sums the minimum for each region, so the figure can be conservative if those lows occurred at different times.
- **Fragmentation** estimates the percentage of free memory outside the largest contiguous block, rounded to the nearest percent. A value of 27% means one block can hold about 73% of the free memory. `--` means the estimate is unavailable.

The read-only USB status report includes `up` in seconds, `heap`, `minHeap` and `largest` in bytes, and `fragPct` as a percentage (−1 if unavailable). The USB command `FRAME DEVICE` renders the same page offscreen without changing the active dial. Frame capture is disabled during private setup.

## Direct control

Check which dial is displayed before clicking. When a refresh changes the action a press or tap would perform, the dial blocks that control for 700 ms. Wait for the new state and try again if needed. “Heat idle” means heat is enabled with no current demand. There is no separate Confirm step for equipment commands. For a target or color, tap the control, turn to preview and press to apply. Back or timeout discards the edit.

| View | Controls |
| --- | --- |
| Pool | Press for the saved target (initially 89°) with circulation. Stopping heat leaves the circulation program alone. While Pool Spa has priority, pressing opens its dial. |
| Pool Spa | Press to request the saved target (initially 104°) and the shared spa circuit with jets. Stop ends spa use. IntelliCenter manages priority, pump speed and any pool resumption. |
| Master Spa | Press for the saved target (initially 104°) with Filtration. The knob requests Therapy four degrees below the current target. Tap Jets to switch early or a stream to return to Filtration. Explicitly turning jets off cancels automatic jets for that session. Stop disables heat in both modes and exits Therapy, leaving scheduled Filtration to IntelliCenter. |
| Both spas | Air requires reported circulation. Turning jets off clears Air. During a knob-started Master Spa warm-up, Air can be queued or cancelled. Queued Air waits up to a minute for circulation after Therapy starts. Stop requests blower off first if running. An app-started session does not arm automatic jets. |
| All equipment | Tap the temperature while heating or holding to adjust within 40–104°. Tap Lights even on an off dial to choose a color, show, Off or Restore. Restore recalls the prior state during the current connection while the observed selection still matches. |

Spa Start, Stop and jet switching require one recognized blower circuit with a valid on/off state. The supported mapping is a physical generic circuit named “Air Blower” or “Blower”. If the circuit is absent, ambiguous or unrecognized, use the Pentair app for these functions. This prevents a mode change that could leave a running blower unaccounted for.

**Press the active dial to stop when finished.** No two-hour cutoff, 3 AM cleanup, schedule, pump speed or timer change is sent. A stored target, heat mode or light program can remain on the controller. Disconnecting the knob cannot turn off equipment. If a stop is unconfirmed, check the Pentair app.

When a read fails, controls pause. The last reading is marked as such. After 30 seconds the dial says **Updating**, after 90 seconds **Reconnecting**, and after three minutes **Connection lost**. Network details retain the specific error. An ambiguous identity requires equipment review immediately.

Pending Master Spa jets survive a temporary transport failure for less than five minutes since the last verified reading. Tap **Cancel jets** during the outage to withdraw that request locally. This leaves heating alone. Queued Air clears on interruption. Automatic jets require a fresh matching controller, mode, heat source, setpoint, standby settings and blower state. Changes observed on reconnect cancel the request. The knob cannot detect a change that was completely reversed while offline. The pending request expires at five minutes and clears on reboot, Demo, deliberate network changes or uncertain command outcomes. Only a failed read before any write can defer the automatic attempt.

The network task checks the bound panel and relevant state on the same connection before every write. Only the knob can issue the selected action. Its narrow `SetParamList` path supports body `MODE` and `LOTMP`, linked circulation, light and blower `STATUS`, and light `ACT`. Readback of the light program uses `USE`. Only supported Fahrenheit layouts in Auto with consistent body and circuit state allow control. Requests need a verified sample within 45 seconds. A successful result such as **Restored White** describes the panel record. Verify physical operation separately. If the knob says **Check Pentair app**, inspect actual state before taking further action. The first part of a multi-step request may already have succeeded. Writes are never retried automatically. If an acknowledgement is lost, an independent readback can confirm a completed light or Air request. Waterline does not issue another step on an uncertain result. An accessory error alone leaves a verified warm-up intact. Failed Air requests clear the Air queue.

Stop and Jets-off can wait up to 15 seconds to reach the worker, other requests up to six seconds. A Stop with multiple changes rechecks each change with its own time budget. Always check the app if a Stop is unconfirmed.

Only Live observations enter the journal. The simulator has no panel transport. It models pool priority, queued air, targets and lights in RAM. Heat demand cannot prove burner ignition or diagnose a MasterTemp fault.

## Board and tools

See the [third-party notices](../THIRD_PARTY_NOTICES.md) for library and font credits and the additional steps for distributing a firmware image or preloaded device.

The [ELECROW rotary wiki](https://elecrow.com/wiki/CrowPanel_1.28inch-HMI_ESP32_Rotary_Display.html) documents unchanged circuitry across V1.0, V1.1 and V1.2. The exact PCB marking must be read from the board or packaging. A chip revision is insufficient. Use the [rotary source and Eagle board](https://github.com/Elecrow-RD/CrowPanel-1.28inch-HMI-ESP32-Rotary-Display-240-240-IPS-Round-Touch-Knob-Screen/tree/c2057365623f13d8b49a589a5a67b0164cee4cba) and the [earlier rotary release](https://github.com/Elecrow-RD/CrowPanel-1.28inch-HMI-ESP32-Rotary-Display-240-240-IPS-Round-Touch-Knob-Screen/tree/3fe4c6b). Do not use this image on the plain round screen or larger rotary models.

| Function | Wiring and configuration |
| --- | --- |
| ESP32-S3R8 | 240 MHz, 16 MiB quad flash, 8 MiB octal PSRAM, native USB serial/JTAG |
| GC9A01 | SPI2 SCLK 10, MOSI 11, DC 3, CS 9, reset 14, inverted, 80 MHz, no MISO |
| Display power | Rails 1 and 2 high, indicator 40 low, backlight 46 PWM |
| CST816D | I²C address 0x15 on SDA 6, SCL 7, interrupt 5, reset 13 |
| Encoder | A 45, B 42, four transitions per step, active-low push 41 |
| Base | GPIO 48, five WS2812-compatible GRB pixels at 800 kHz, roughly 72° apart per PCB layout. Confirm physical orientation and diffusion with the chase. |

Pinned build uses Python 3.12, PlatformIO 6.2.0, pioarduino 55.03.313, Arduino-ESP32 3.3.13, Xtensa GCC 14.4, LovyanGFX 1.3.1, Adafruit NeoPixel 1.15.2 and ArduinoJson 7.4.2. The generic board description may say 8 MB. The overrides select QIO/OPI and emit a 16 MB, 80 MHz DIO boot header. Inspect the generated header with esptool image-info.

Run PowerShell from the repository root. Use a device-specific port only after identification. Keep the Python environment and any captured output ignored.

~~~
python -m pip install platformio==6.2.0 pyserial==3.5
# On Windows with long paths disabled, run once before the first build.
python firmware/tools/prepare_sdk.py
python -m platformio run -d firmware -e diagnostic
python -m platformio run -d firmware -e knob
python -m serial.tools.list_ports -v
$env:PYTHONUTF8 = '1'
$esp = "$HOME\.platformio\penv\Scripts\python.exe"
& $esp -m esptool version
~~~

The optional short-path helper verifies the upstream SDK SHA-256, extracts the S3 components without unused Matter headers and writes ignored `firmware/platformio.local.ini` pointing to `local/sdk`. It accepts an already downloaded archive as its only argument. With long paths enabled the pinned platform can install its full SDK. If PlatformIO did not supply the Python environment, install esptool 5.6.0 in a dedicated virtual environment and point `$esp` to its Python.

## Backup, diagnostic and flash

Match the USB serial and chip MAC. A 303A:1001 VID/PID alone identifies many Espressif boards. Confirm the rotary model, compare unplug/replug enumeration if needed and stop on any ambiguity. Close serial monitors. If automatic download mode fails, hold BOOT, tap RESET, release BOOT and identify the port again.

~~~
$port = Read-Host 'Identified rotary port'
& $esp -m esptool --chip esp32s3 -p $port flash-id
# Only for a new, untouched unit with no previous backup
& $esp firmware/tools/backup.py $port
~~~

Backup reads 64 KiB at a time. It checks every transfer and the complete image against the device, then saves `local/factory.bin` and `local/factory.sha256`. A retry may resume a partial read from that same untouched unit. Keep a private copy. Stop before programming if verification fails. Never erase the chip or change eFuses.

First installation only, after verification and a final serial check, write the four generated ranges. NVS starts at 0x9000, app0 at 0x10000, the 2 MiB temperature journal at 0xC00000 and the 1 MiB event journal at 0xE00000. Check that both journal regions are unused in the original image.

~~~
$d = 'firmware/.pio/build/diagnostic'
$ota = "$HOME\.platformio\packages\framework-arduinoespressif32\tools\partitions\boot_app0.bin"
& $esp -m esptool --chip esp32s3 -p $port write-flash 0 "$d/bootloader.bin" 0x8000 "$d/partitions.bin" 0xe000 $ota 0x10000 "$d/firmware.bin"
python firmware/tools/status.py $port
~~~

Check a complete circle, clockwise positive increments, one press per push, taps at the center and edges and a five-position light chase followed by all five together. Verify 16777216 flash bytes, 8388608 PSRAM bytes and `touch=1`. For the product build and subsequent updates with this same partition map, write just the application. Require the successful hash verification message.

~~~
& $esp -m esptool --chip esp32s3 -p $port write-flash 0x10000 firmware/.pio/build/knob/firmware.bin
~~~

## Private setup

For a new knob, follow the setup screen. To replace a saved network, open **Settings → Network → Change Wi-Fi**. Cancel is selected first. Turn to Continue and click. Simply viewing Network leaves the saved configuration alone. Setup pauses live updates and cancels pending automatic actions.

1. Scan the QR code or turn right to see the temporary network and password. On a phone, stay connected without internet and open `http://192.168.4.1/`. The temporary network allows one phone and expires after five minutes.
2. Enter the code from the display, a protected 2.4 GHz network name and its password. Keep the phone on the temporary network through discovery. If it disconnects during the channel change, rejoin and reopen the page.
3. Review the equipment. On the phone, edit any labels, enter the code and choose **Confirm equipment**. To accept the displayed names on the knob, turn from Cancel to **Save network** and click. Replacement requires verified readings from every previously bound controller and confirmation. Cancel, timeout or failure keeps the previous saved network. A failed first connection leaves setup available to retry for the rest of the original five minutes.

First discovery supports a pool, a shared pool and spa, a standalone Filtration/Therapy spa, or a shared system plus a separate spa or second pool. Unrecognized or ambiguous combinations stay unavailable. Waterline uses the Pentair property name as the default dial label and appends “Spa” for an attached spa. Names do not determine controller identity.

To rename a dial, open **Settings → Equipment**, tap the arrows to select it, tap **Rename**, turn to a preset and press. **Custom on phone** opens a temporary network for editing labels without Wi-Fi replacement or discovery. Use distinct names of up to 16 printable ASCII characters. Help and Settings are reserved. Labels are local to Waterline.

For private USB enrollment of the two-controller installation, configure both roles in [the PC reader](../README.md). During explicit Wi-Fi setup run `python firmware/tools/commission.py $port setup`. Its hidden prompts collect credentials. The tool reads both panels and sends their addresses, fingerprints and a fixed local time offset over USB. The knob checks reachability before saving. Phone-only initial setup uses multicast discovery and UTC. USB enrollment preserves existing layout and dial names and rejects mismatched controllers. It uses a fixed standard-time offset including fractional hours, without seasonal changes. Use trusted USB connections. Device NVS is unencrypted. Keep backups private.

## Live transport and history

The worker browses `_http._tcp.local`, filters Pentair or IntelliCenter names and tries up to four distinct private IPv4 candidates plus the two configured fallbacks. It rechecks on failure and browses periodically for DHCP changes. Monitoring uses `GetParamList` on TCP 6681, with fixed keys, ten objects per batch, a 3-second connect bound, a 9-second session bound and matching response IDs. The digest covers the sorted panel fields, body names, types and filter links, plus circuit names, IDs and subtypes. This is a configuration fingerprint, not a unique device certificate. IP, host name, object ID, PANID and discovery order cannot independently establish a role.

Both panels normally refresh every 15 seconds. A separate Master Spa read halfway through that interval is eligible within six degrees of target with jets pending, or while waiting for Air in Therapy. Monitoring caches inventory for up to five minutes. All pre-write checks use a new inventory on the same connection. Only active temperature observations enter history. Last readings expire after 15 minutes.

### Heating estimates

The knob replays saved history on boot. The journal now stores setpoint, demand and a short equipment tag in previously reserved space. Older records with rising water can contribute at reduced weight. Each mode keeps up to 256 rate samples and 24 peaks in PSRAM. Observed rates use multi-minute intervals grouped by 5° water and 10° air bands. The estimate adds the time for each remaining band using nearby weighted medians. A positive regression over the current session can contribute after five minutes, reaching 75% weight after 15 minutes. Where history is insufficient, the dial waits for a measurable rise.

Two sustained peaks under similar conditions can shorten the **estimated time**. Filtration and Therapy can share peak evidence while keeping separate heating rates. Two consecutive readings at the actual setpoint can lift an earlier ceiling. **Near target** replaces the arrival time at the likely peak. The active setpoint stays visible in the time estimate. The estimate never changes the heater setpoint or the four-degree jets threshold. No rise over 15 minutes well below target still produces a Master Spa advisory.

Logging waits for a stable clock in 2025–2099. The journal drops uncommitted future samples after a backward correction. SNTP supplies time and the selected timezone sets local day boundaries. The CRC-checked journal batches two minutes per 64-byte entry and rotates sectors, retaining about 45 days at continuous sampling. Power loss can discard up to two uncommitted minutes. Missing observations leave gaps. Unrecognized storage stays read-only with RAM fallback.

### Private USB exports

Run `python firmware/tools/export_logs.py $port` for both CSVs. Append `events` or `history` to request only one. The tool uses a read-only, paced transfer while the dial continues operating. Complete files land in Git-ignored `local/`. A failed transfer leaves a partial file. Setup blocks export. Keep files private.

A history download includes the minutes present when it started. The knob copies at most two uncommitted minutes and tracks older entries by their original position. As the full log rotates, it can reclaim minutes already transferred. If an unread row is overwritten, the download stops to prevent gaps in the CSV.

The event log uses a separate 1 MiB partition starting at 0xE00000 on this 16 MiB layout. New installations declare it in partitions.csv. Existing devices with the original waterlog layout register the same region at runtime after SDK overlap and size checks. The firmware checks the address, size and existing contents before writing. Up to 32,768 CRC-protected 32-byte records rotate in 128-record sectors. Boot recovery ignores torn entries. USB status reports `stored`, `events`, `dropped` and the number of learned rate samples in Pool, Pool Spa, Filtration and Therapy order.

Each event includes its sequence, UTC seconds (zero until clock sync), uptime seconds, kind, role and up to three numeric values. No addresses, names, Wi-Fi data or raw panel replies are included.

| Kind | Role | Values a, b, c |
|---|---|---|
| boot / clock / dropped | device | reset reason / clock valid / queue losses |
| link | device | link state (0 offline, 1 associated, 2 IP), RSSI |
| poll | panel | result code, latency in ms, RSSI. Changes, slow reads and periodic samples are retained |
| command / result / refused | dial | action enum, requested value or result (1 success, 2 unconfirmed, 3 deferred), automatic flag |
| jets | panel | 1 armed, 2 paused, 3 resumed, 4 attempting, 5 changed state, 6 expired, 7 cancelled, 8 command failed, 9 identity or generation changed. Next fields give target and seconds since verification |
| body | mode | flags, target and active water in tenths of a degree F. Missing is −32768. Bits 0–3 indicate active, enabled, spa flow and blower. Bytes 1 and 2 store MODE+1 and HTMODE+1 |
| memory | device | free bytes, minimum bytes, fragmentation percent |

## Verification and troubleshooting

~~~
python -m unittest -v
python firmware/test/test_commission.py -v
python firmware/test/test_export.py -v
node test_ui.cjs
node test_session.cjs
node test_dial.cjs
# From a Visual Studio developer shell
cl /nologo /std:c++17 /EHsc /Folocal\ /Fe:local\demo.exe firmware\test\demo_test.cpp firmware\src\demo.cpp
.\local\demo.exe
cl /nologo /std:c++17 /EHsc /Folocal\ /Fe:local\gesture.exe firmware\test\gesture_test.cpp
.\local\gesture.exe
cl /nologo /std:c++17 /utf-8 /EHsc /D_CRT_SECURE_NO_WARNINGS /Folocal\ /Fe:local\control.exe firmware\test\control_test.cpp
.\local\control.exe
cl /nologo /std:c++17 /utf-8 /EHsc /D_CRT_SECURE_NO_WARNINGS /Folocal\ /Fe:local\actions.exe firmware\test\actions_test.cpp
.\local\actions.exe
cl /nologo /std:c++17 /utf-8 /EHsc /Folocal\ /Fe:local\events.exe firmware\test\events_test.cpp
.\local\events.exe
cl /nologo /std:c++17 /utf-8 /EHsc /D_CRT_SECURE_NO_WARNINGS /Ifirmware\include /Folocal\ /Fe:local\forecast.exe firmware\test\forecast_test.cpp
.\local\forecast.exe
python firmware/tools/status.py $port
python firmware/tools/status.py $port --rejoin
python firmware/tools/commission.py $port compare
~~~

After a power cycle look for `boot=1`, `tests=1111` (protocol, trends/journal, binding, UI), `demo=0`, `wifi=1 ip=1`, `panels=0,0`, `time=1 log=1`. `recovered` counts previously committed minutes. Startup tests use synthetic data off screen, including simulated command transport, negative acknowledgements, state changes and gesture cancellation. The second USB status line reports eligible roles, recognized bindings, count of completed actions, the last result (1 success, 2 check the app), selected action view (0 Pool, 1 Pool Spa, 2 Master Spa), warm-up and queued Air. This counts requests including local queue changes, independently of how many wire messages were required. The third line reports display selection, brightness, equipment presence, property availability, setup stages and any UI test failure line. Compare checks both identity digests, air, active flags and water, targets and heat modes with fresh PC reads. A state change between samples may require repeating the comparison.

`wifi=0` means no association. `wifi=1 ip=0` means no lease yet. `mdns=0` means no HTTP multicast answers. `found` counts matching candidates. Panel codes are 0 verified, 1 TCP failure, 2 timeout, 3 invalid response, 4 disconnected, 5 memory shortage, 6 ambiguous, 7 searching. For TCP failure, wait for the next polls, compare the PC reader and check that the knob can reach both services on TCP 6681. Do not change router settings or bypass isolation. Use `--rejoin` only while idle. It reconnects this knob and cancels any pending automatic jets or queued Air. The health utility keeps RTS deasserted to avoid a USB reset.

## Restore the original image

Restoration replaces Waterline, saved Wi-Fi and device history. Preserve any current state needed first. Only use this procedure on the same verified unit with the same partition map. These commands prepare the original first 0x610000 bytes (boot, NVS and the entire app slot) plus the original journal area. The remaining ranges were untouched. Verify the backup hash before generating either private file.

~~~
$original = 'local/factory.bin'
if ((Get-Item $original).Length -ne 16777216 -or (Get-FileHash $original).Hash -ne (Get-Content local/factory.sha256)) { throw 'Invalid backup' }
python -c "from pathlib import Path; p=Path('local'); b=(p/'factory.bin').read_bytes(); (p/'restore-start.bin').write_bytes(b[:0x610000]); (p/'restore-journal.bin').write_bytes(b[0xc00000:0xf00000])"
# Only for deliberate recovery after matching the device again
& $esp -m esptool --chip esp32s3 -p $port --after no-reset write-flash 0 local/restore-start.bin 0xc00000 local/restore-journal.bin
& $esp -m esptool --chip esp32s3 -p $port --before no-reset verify-flash 0 local/factory.bin
~~~

Require successful verification before resetting. If a full verification transfer stalls, keep the original backup intact and compare in smaller blocks before booting. Do not use a different unit's NVS or full image.

## Network software credits

This product includes software developed by Computing Services at Carnegie Mellon University (http://www.cmu.edu/computing/). It includes software developed by the University of California, Berkeley.
