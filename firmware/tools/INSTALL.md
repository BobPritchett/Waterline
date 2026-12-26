# Waterline USB installation

For the **ELECROW 1.28-inch CrowPanel rotary DHE38128D** only. This is the silver 240 × 240 model with a mechanical display press, ESP32-S3R8, 16 MiB flash and 8 MiB PSRAM. Check the exact product label. A USB identifier alone cannot identify this board.

## Choose one download

- **first-install** replaces the stock ELECROW firmware. It saves a verified 16 MiB backup, checks the journal area, installs the boot files and offline diagnostic, checks flash, PSRAM and touch, then installs Waterline.
- **update** requires a working Waterline knob with the supported partition table. It backs up the 6 MiB app slot and replaces only the application. Wi-Fi, preferences, boot files and journals remain in place. Keep your original full backup.

This installer is for an ordinary unencrypted board without Secure Boot. Do not use it to recover a damaged installation or change chip security settings. Stop on any mismatch. Install while nobody needs the knob. Restarting clears pending automatic jets and queued Air. A controller can keep running independently.

## Install

1. Download the appropriate ZIP and `SHA256SUMS.txt` from the **same** [GitHub Release](https://github.com/BobPritchett/Waterline/releases). Compare the SHA-256 of the ZIP with its entry **before extracting or running it**. Use `Get-FileHash` on Windows or `shasum -a 256` on macOS. Extract into a new local folder outside any synced drive.
2. For an update, finish any pending actions and exit setup or Demo before disconnecting the knob. With the knob unplugged, run the following commands from the extracted folder using Python 3.12. These examples use PowerShell. On macOS or Linux, use `python3` and `./.venv/bin/python` instead of the Windows paths. The build toolchain is unnecessary.

~~~powershell
python install.py --check
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe -m serial.tools.list_ports
~~~

3. Connect the knob via USB data cable and repeat the last command. Identify the new port unambiguously. Close other serial tools. For updates, exit Demo and setup, finish all pending actions, and stay on the status screen. Leave the device alone until verification completes.
4. Choose a **new** private backup folder outside this directory and Git. Put the actual port and folder in the variables below. Confirm the model only after checking the hardware.

~~~powershell
$port = Read-Host 'Verified knob port'
$backup = Read-Host 'New private backup directory'
.\.venv\Scripts\python.exe install.py --model DHE38128D --port $port --backup-dir $backup
~~~

5. Keep USB connected throughout the backup, automatic resets and verification. The installer checks the chip against the USB serial, checks each transfer and looks for the expected build, self-tests and journal status. The first install briefly shows a hardware test. For a new unit, follow the display QR code and [phone setup](https://github.com/BobPritchett/Waterline/blob/main/firmware/README.md#private-setup). Enter Wi-Fi credentials only on the local setup page. Confirm each discovered controller before accepting.

**A firm press on a live dial can start or stop equipment.** Check the screen, rotate the ring and use light taps. Use Demo to practice. Verify controller mappings with the Pentair app before using live controls. The installer sends no equipment commands.

## If anything fails

Keep the original backup and any partial file private. Never publish USB output or device dumps. A backup file may contain network credentials. A failed status check after writing can mean the knob rebooted on another port. Reidentify it and run `python firmware/tools/status.py <port>` in the virtual environment. If the display shows the hardware diagnostic, follow the [application-only instructions](https://github.com/BobPritchett/Waterline/blob/main/firmware/README.md#backup-diagnostic-and-flash) with this package's `waterline.bin` at 0x10000 after verifying the model and partition table. Do not repeat a first install on a commissioned unit. Never write an app image at address zero or erase the entire chip.

## Source and notices

Waterline uses **Arduino-ESP32 (LGPL 2.1 or later)** and **Adafruit NeoPixel (LGPL 3 or later)**. See [rebuilding and relinking](RELINK.md), [third-party notices](THIRD_PARTY_NOTICES.md), [SDK credits](licenses/SDK.md), [display credits](licenses/DISPLAY.md) and the enclosed license texts. Keep them with the software. Waterline is experimental and provided without warranty.

This product includes software developed by Computing Services at Carnegie Mellon University (http://www.cmu.edu/computing/). It includes software developed by the University of California, Berkeley.
