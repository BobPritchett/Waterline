# Waterline

Waterline is a rotary pool and spa controller I designed for my Pentair IntelliCenter setup. Turn the ring to choose a pool or spa, press to start or stop it, and tap the temperature to adjust the target. The dial shows how the water is warming and when the jets should start.

<p align="center">
  <a href="https://bobpritchett.github.io/Waterline/">
    <img src="docs/images/waterline-knob.png" width="348" alt="Open the Waterline simulator. The spa is at 100° with jets, Air and blue lights on, heating toward 104°.">
  </a>
</p>

<p align="center">
  <strong><a href="https://bobpritchett.github.io/Waterline/">Try the knob simulator</a></strong> ·
  <a href="https://youtu.be/cwrHpvNtZOs">Watch the video</a> ·
  <a href="#build-your-own">Build your own</a>
</p>

I’ve tested Waterline on my own equipment, but I have limited operating history and data. I’m sharing it as a starting point for developers building their own controllers. Pentair does not officially support or endorse Waterline.

**Use at your own risk.** Only the physical knob sends equipment commands. A press on an awake equipment dial can start or stop equipment immediately. Check your installation’s equipment mappings and verify the results at the controller. The browser simulator uses synthetic data, and the optional PC dashboard is read-only.

Designed by [Bob Pritchett](https://BobPritchett.com). Waterline’s original code is available under the [MIT License](LICENSE). See [third-party credits and licenses](THIRD_PARTY_NOTICES.md) and the [interaction and outage notes](ELECROW.md).

[Pentair](https://www.pentair.com/legal/registrations.html) and [IntelliCenter](https://ttabvue.uspto.gov/ttabvue/ttabvue-91247971-OPP-1.pdf#page=24) are trademarks of Pentair Water Pool and Spa, Inc. or its affiliates. They identify the equipment I used.

## Build your own

1. **Buy the knob.** I used [this ELECROW 1.28″ CrowPanel rotary display on Amazon](https://www.amazon.com/dp/B0G3TVV5H7) (DHE38128D, ESP32-S3).
2. **Plug it into your computer** with a USB data cable.
3. **Ask your AI coding agent to install Waterline.** Use an agent that can run commands on the computer connected to the knob. Copy this prompt to install the [latest prebuilt firmware](https://github.com/BobPritchett/Waterline/releases/latest) without a development setup.

~~~text
Install the latest prebuilt Waterline firmware on my USB-connected ELECROW knob.
Use https://github.com/BobPritchett/Waterline/releases/latest.
Confirm the exact DHE38128D rotary model, USB port and current firmware with me
if needed. Stop on any ambiguity. Choose the first-install ZIP for a stock knob
or the update ZIP for a working Waterline knob. Verify its SHA-256 against
SHA256SUMS.txt from that release before extracting or running anything.
Read INSTALL.md. Set up Python and the installer dependencies, save the backup
in a new private folder outside Git and cloud sync, then flash and verify.
Guide me through phone setup if needed. Never ask me to paste Wi-Fi credentials
into chat. Keep device data private and don't send pool or spa commands.
~~~

Each ZIP includes the installer, firmware, source and license notices. A stock knob needs **first-install**. For a working Waterline knob, **update** preserves Wi-Fi settings, preferences and history. Finish any pending actions before restarting. To build from source, follow the [firmware guide](firmware/README.md#board-and-tools).

Once the knob starts, scan its QR code with your phone to join its temporary network. Follow the [setup instructions](firmware/README.md#private-setup) to connect the knob to your 2.4 GHz Wi-Fi and confirm the equipment it discovers. After setup, a 5 V USB charger rated for at least 1 A can power the knob on its own.

## Run the offline demo

Use Python 3.12 or later from the repository root. No third-party packages are required. On Windows, run the following in PowerShell.

```powershell
python build_demo.py
Start-Process .\Waterline-demo.html
```

The generated file opens directly in a browser without configuration, internet, equipment or a running server. Reload to reset the simulation.

## Run the live dashboard

The dashboard expects two distinct IntelliCenter panels on the same LAN. The shared panel serves a pool with an attached spa. The therapy panel serves a standalone spa with filtration and therapy modes. For a new clone, create the local file once. Skip this step if it already exists.

```powershell
New-Item -ItemType Directory -Force local | Out-Null
if (-not (Test-Path local\panels.json)) {
    Copy-Item panels.example.json local\panels.json
}
```

Replace both address placeholders in `local/panels.json` with the appropriate private IPv4 addresses and set the display names. Each entry can also have an optional `aliases` object mapping original equipment labels to display labels. Invalid, duplicate or missing addresses stop startup before any connection. The monitor sends only read requests to the two configured targets.

Double-click **Start Waterline.cmd** or run `python dashboard.py --open`. Visit [the dashboard](http://127.0.0.1:8765/) on this computer. The launcher can reuse an existing instance on port 8765. When switching installations, close the previous instance first. Press Ctrl+C in its console to stop, or close or hide all dashboard tabs and allow about 90 seconds for idle shutdown. No service, scheduled task or automatic startup is needed.

## Private files

Keep real addresses, equipment maps, commissioning notes, credentials, archives and exports under `local/`. The live monitor reads `local/panels.json` and can read an optional `local/waterline.sqlite3` archive. Keep site notes in `local/SITE.md`. These files are ignored by Git and excluded from the HTTP file list. Back up this folder separately if moving to another computer. Review staged changes before pushing and use only synthetic test data. Never force-add ignored files.

## What you see

- **Overview** shows each controller, water modes, heating targets, pump speed, flow and power, filter circuits, lights, features and sensors. Narrow windows have a controller selector.
- **Equipment** lists panel objects and their reported fields. Search by name, category or ID, then expand a row. Virtual circuits, remote buttons, assignments and auxiliary slots can be present even without connected hardware. A configured object does not establish that a physical device is installed.
- **Schedules** shows enabled programs and the controller's local times. The current status comes from the circuit, independently of its schedule.
- Waterline records the PC time when it reads a valid active-mode TEMP. The panel's inactive LSTTMP has no verified timestamp. Inactive readings show their age and disappear after 15 minutes. Hover over the age or expand the water mode in Equipment to see the exact local observation time. A dash means no recent timed sample. Restarting the server clears the current trend and recent display cache. Previously archived data remains available. Export new samples before exiting.
- HTMODE 1 and 4 show a heat request and 9 a cooling request. For a GENERIC heater, neither READY nor a heat request proves ignition. The dashboard cannot confirm faceplate faults such as MasterTemp E05. Have a qualified technician evaluate heater faults following [Pentair's instructions](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/heaters/mastertemp/manual/mastertemp-heater-manual-english.pdf#page=45).
- Master spa compares water temperature during a heat request below target. No net rise over 15 minutes produces a warning. Checks only run while the live dashboard is visible. Disconnection, a gap over 90 seconds, a changed mode, source or target, or an ended request resets the window. Other causes include heat loss and sensor rounding. This advisory can miss faults and cannot establish safe operation.
- Filtration and Therapy share a gas heater but have independent targets. An inactive mode cannot request heat. The schedule's HOLD selection preserves the heat setting. See [Pentair's schedule guide](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/IntelliCenter_Quick_Ref_Guide.pdf#page=15).
- A filter circuit reflects the controller's BODY.FILTER link. RPM above zero indicates a running pump. GPM and W are panel readings. Pressure appears only if the controller supplies a usable reading. The monitor does not estimate pressure or filter life.

## Recording and estimates

Open [History](http://127.0.0.1:8765/#history) for minute samples from both panels. Select the period and toggle the legend to isolate a curve. Focus the graph and press the arrow keys, or move the pointer, to inspect samples. The session keeps one sample per minute in RAM while the dashboard is visible, up to seven days. To keep readings beyond this session, export CSV before closing the dashboard. CSV timestamps are UTC. The earlier waterline.sqlite3 archive, if present, is read only. No new readings are written there. The charts include up to seven days and export can also include up to 30 days from the archive. The archive stays local. If it cannot be read, History displays a warning and continues to show current-session readings. The export then contains only those readings and is named `Waterline-session.csv`.

Inactive modes have blank water readings. Master Spa history uses Filtration or Therapy according to which is active. Air and solar sensors are sampled separately.

The ETA uses a linear fit to the last 45 minutes at most of continuous heat demand in one mode, including visible-dashboard refreshes. It requires five minutes, at least six observations, a net rise and recent warming. Offline periods, changes to the mode, source, target or units and gaps over 95 seconds reset the fit. Predictions beyond 24 hours are withheld. It assumes steady conditions. Whole-degree probes, changing air temperature, cover use and heater cycling affect accuracy. Air temperature is recorded for comparison and is not an input to the fit. An ETA does not prove safe heater operation or burner ignition.

## Knob prototype

Try the [online simulator](https://bobpritchett.github.io/Waterline/), open the locally built `Waterline-demo.html`, or open [Knob](http://127.0.0.1:8765/#knob) in the optional dashboard. The [device firmware](firmware/README.md) uses the same dial gestures. A mechanical click on an awake live equipment dial immediately starts or stops it. Use Settings → Enter Demo for practice.

- **Demo installation** starts on Pool + two spas. Choose **Discover** to review that layout, or select Pool + attached spa, Pool only, Standalone spa, or Two pools + attached spa and then choose **Discover**. The phone shows the simulated Pentair property name (`SYSTEM.PROPNAME`) for each controller. Waterline capitalizes the property name for the dial and adds “Spa” for an attached spa. The default properties “Pool” and “Master spa” give three dials named Pool, Pool Spa and Master Spa. You can also reach this review after changing demo Wi-Fi.
- Choose preset names or **Custom…** for any pool or spa. Use distinct names of up to 16 printable ASCII characters. **Confirm equipment** applies the dials. Cancelling leaves the current installation unchanged. Names affect only Waterline labels. For example, an attached spa called Master Spa still starts its jets immediately. Each installation keeps its own names, sessions and Wi-Fi in memory until reset or reload. Inactive installations pause while you try another one.
- To rename an existing dial, select it and open **Settings → Equipment → Rename**. Rotate to a preset and use **Press display** to save, or edit one or more names on the simulated phone and choose **Save names**. Cancel discards all edits. Neither Wi-Fi setup nor discovery runs during a rename. The Pentair column shows example controller labels. Filtration and Therapy describe two modes of one standalone spa.
- Drag the metal ring, scroll or use the arrows to cycle through the confirmed equipment, Settings and Help. Click an on-screen control to tap it. In the browser, clicking empty glass also works like **Press display**. The physical knob still needs a mechanical click. Menu lists stop at each end.
- Press to start or stop. Tap the large temperature, rotate to adjust and press to save for this session. Back or 15 seconds of inactivity discards an edit. **Settings → Equipment → Heat to** sets each dial’s next starting target. The initial defaults are 104° for spas and 89° for pools. Simulator defaults are kept separately by installation where browser storage is available. Reset demo clears them. An inactive dial hides the temperature.
- **Help → Watch video** displays the training QR code. **Settings → About** shows Waterline credits. Turn for notices and press or tap Back to return.
- Master Spa heats in Filtration and switches to Therapy four degrees below target. Tap the Jets text to start early, or tap a spray to return to Filtration. A manual jets stop cancels automatic jets for the session. Air can be queued while waiting for automatic jets. Tap Air again to cancel. Turning jets off clears Air. Stopping clears Air, both heating requests and manual circulation. Simulated scheduled filtration can continue independently.
- Pool Spa starts jets immediately and takes priority over Pool. Stopping it returns Pool to its previous setting. The Pool dial controls heating. While paused, pressing takes you to Pool Spa.
- Tap Lights even while off. A filled button means the light is on. Rotate to preview a color, show, Off or Restore, then press to apply. Restore recalls the initial program for that body. The base follows the displayed spa’s applied light color or show while the spa runs, including at target. Turning off the spa or light removes the glow. The screen ring still shows heating and holding.
- While a spa is on, the display stays bright and returns to it after 15 seconds of inactivity. Two active spas alternate every 15 seconds. Input restarts the countdown. With no spa running, the display stays lit at 50% of the selected brightness after 30 seconds, or 70% with pool heat enabled. The first interaction works immediately.
- Settings includes Daily log for the last body, Equipment, simulated network information, Brightness and Demo speed. Tap the graph to browse minutes. With no spa running the log stays open for a minute without input. Turn to Help and press to open it. Scroll with the ring and tap Back at either end. Help closes after 15 seconds. All idle timers use real time. Demo speed and skips advance the active installation. Reset demo clears the session.
- **Settings → Network → Change Wi-Fi** starts on Cancel. Rotate to Continue and use **Press display**. The simulated phone appears beside the dial. Use **Scan QR code → Join** or join Waterline-Demo manually with the temporary password on the dial. This offline demo creates no Wi-Fi network and uses no camera.
- On the simulated phone, open the setup page, enter the code on the knob, and choose a fictional home network. Use only the demo password `sunbeam8`. **Other** lets you type a demo network name. Garden and Home reach all controllers, Terrace reaches only A, Studio reaches only B, Guest reaches neither, and Cabin fails to join. The network changes only after discovery finds every controller for that installation and you confirm the equipment. Cancel or leave the phone idle for five minutes to discard the setup. Reloading returns to Home.
- With the knob focused, use arrows to turn, T for target, J for Master Spa jets, A for Air, L for Lights and Escape to cancel.
- The optional dashboard’s Live view stays read-only. Offline simulation uses synthetic readings and has no network access.

### Heating and connection tests

Expand **Heating & connection tests** below Demo time.

To seed a private build, run `python build_demo.py --history <exported-history.csv>` with Node.js available. This embeds binned rates and peak temperatures in the offline demo for the default layout. Names, timestamps and individual readings stay out of the build. Use plain `python build_demo.py` to rebuild a synthetic-only copy before sharing.

- With the standalone spa off, choose **Cold evening** and use **Press display**. The dial shows the target and approximate local time to reach it or a typical cold-weather peak. Try **Skip to jets** or **Skip to peak**.
- Choose **Disconnect** on a warming spa. **+1 min** advances the simulated clock. The dial keeps the last reading and gradually shows Updating, Reconnecting and Connection lost. **Reconnect** within five simulated minutes to resume pending jets after verification. Tap **Cancel jets** during the outage or wait five minutes to cancel. Lost contact clears queued Air immediately.
- **Export events** saves the latest 256 simulation events as JSON. The browser retains these per installation where storage is available. **Reset demo** clears the visited installations’ histories. Wi-Fi credentials, names and imported readings stay out of this journal.
- **Load heating CSV** accepts the knob's heating export with columns `utc_minute,mode,water_f,air_f,target_f,demand`. The simulator uses it in memory to estimate heating rates and sustained peaks. It never changes a target or starts equipment based on an estimate.

## Equipment timeouts

The physical knob leaves IntelliCenter timers, schedules, freeze protection and [heater cooldown](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/intellicenter-users-guide.pdf#page=94) alone. Press the active dial to stop when finished. Unplugging the knob leaves the controller in charge of any active equipment and stored settings.

Pentair describes [Egg Timers for manual circuits](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/intellicenter-users-guide.pdf#page=62) and [manual priority and schedules](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/intellicenter-users-guide.pdf#page=27). A configured duration alone cannot establish a common deadline for a later mode switch or an independently started blower. Check the panel and actual equipment.

## Protocol and boundaries

IntelliCenter can advertise via mDNS under _http._tcp.local. Multiple controllers can share a host name. If DHCP changes the addresses, verify the panel identities, edit local/panels.json and restart. The server does not scan the subnet or accept connection targets from a browser.

The controller protocol is newline-delimited JSON over LAN TCP 6681. The reader does not require the WebSocket service on port 6680. Discovery and development used read queries GetQuery (GetHardwareDefinition and GetConfiguration) and GetParamList. The shipped monitor only sends **GetParamList**. Each request has a unique messageID. The reader accepts a matching SendParamList reply with a successful response code, reads OBJTYP and SUBTYP for inventory, then reads allowlisted equipment fields in batches. It skips unrelated replies and excludes user/permission objects. Each panel keeps a separate namespace even where IDs match.

The browser fetches GET /api/status while visible, every 30 seconds. A manual refresh within 10 seconds may reuse the most recent snapshot. Inventory is renewed after ten minutes. Errors preserve the last good values in memory and label them offline. No polling continues after the last visible dashboard tab closes. All files and telemetry stay on the PC.

The server binds to IPv4 loopback only. It serves fixed assets and fixed read-only status, history and CSV routes. It does not provide a command relay, subscription, write API, or equipment controls. Any later work on controls should have its own explicit authorization and separate interface. Keep this reader read-only.

## Verification

No live configuration is required for tests. Run `python -m unittest -v` to check outbound packets, response matching, fragmentation, field filtering, caching, offline recovery and HTTP restrictions using mocks. With Node 22 or newer, run `node test_ui.cjs`, `node test_session.cjs` and `node test_dial.cjs` for display, session and interaction checks. All tests run without pool equipment.

## Community protocol references

- [Finding an IntelliCenter controller](https://github.com/parnic/node-intellicenter/wiki/Finding-an-IntelliCenter-controller) covers local discovery.
- [Communicating with an IntelliCenter controller](https://github.com/parnic/node-intellicenter/wiki/Communicating-with-an-IntelliCenter-controller) describes JSON messages and transports.
- [pyintellicenter API](https://github.com/joyfulhouse/pyintellicenter/blob/main/docs/API.md) describes inventory and telemetry readbacks.
- [Pentameter field documentation](https://pkg.go.dev/github.com/astrostl/pentameter/intellicenter) documents water modes and heat status.

## Network software credits

This product includes software developed by Computing Services at Carnegie Mellon University (http://www.cmu.edu/computing/). It includes software developed by the University of California, Berkeley.
