# Waterline

Waterline includes a read-only IntelliCenter dashboard and a self-contained simulator for the ELECROW rotary display. The simulator uses synthetic data. The live monitor has no write commands. See the [firmware handoff](ELECROW.md) for the interaction design, outage recovery and commissioning tests.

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

Open [History](http://127.0.0.1:8765/#history) for minute samples from both panels. Select the period and toggle the legend to isolate a curve. Focus the graph and press the arrow keys, or move the pointer, to inspect samples. The session keeps one sample per minute in RAM while the dashboard is visible, up to seven days. To keep readings beyond this session, export CSV before closing the dashboard. CSV timestamps are UTC. The earlier waterline.sqlite3 archive, if present, is read only. No new readings are written there. The charts include up to seven days and export can also include up to 30 days from the archive. The archive stays local.

Inactive modes have blank water readings. Master Spa history uses Filtration or Therapy according to which is active. Air and solar sensors are sampled separately.

The ETA uses a linear fit to the last 45 minutes at most of continuous heat demand in one mode, including visible-dashboard refreshes. It requires five minutes, at least six observations, a net rise and recent warming. Offline periods, changes to the mode, source, target or units and gaps over 95 seconds reset the fit. Predictions beyond 24 hours are withheld. It assumes steady conditions. Whole-degree probes, changing air temperature, cover use and heater cycling affect accuracy. Air temperature is recorded for comparison and is not an input to the fit. An ETA does not prove safe heater operation or burner ignition.

## Knob prototype

Open [Knob](http://127.0.0.1:8765/#knob). The display uses a 240 × 240 canvas and a circular mask, following [ELECROW's rotary panel](https://elecrow.com/wiki/CrowPanel_1.28inch-HMI_ESP32_Rotary_Display.html). On-screen size in inches depends on your screen and zoom. No firmware or physical hardware is required.

- **Demo** runs entirely within one browser tab. Rotate the bezel, scroll, swipe or use the arrow buttons to choose Pool, Pool Spa or Master Spa. Tap the Start or Stop control on the round screen. Push is reserved for menu navigation. A moving red/blue ring shows warming. Red indicates holding and blue indicates off or paused.
- Tap the large temperature when heating or holding. Rotate to set a target between 40°F and 104°F, then tap Save. A lower target allows passive cooling. The demo uses illustrative warming and cooling rates. Stops restore the defaults of 89°F for the pool and 104°F for the spas.
- The simulated RGB light beneath the bezel follows the on-screen ring, including rotating warm-up colors and light previews. Reduced motion holds the gradient still.
- Both spas start jets at 2°F below target. Tap **Jets start at 102°** (for a 104°F target) to start early. Tap the spray on either side to stop. Below the threshold this restores automatic start. At or above it **Jets off** remains until tapped again.
- **Air** waits for jets. A hollow outline is off, a clock means queued, and a solid fill with bubbles means running. Tap again to cancel. Stopping jets pauses the blower while keeping Air queued for the next jet start. Stopping or timing out turns off heat, jets and blower. Pool Spa has priority over pool heat and restores the previous pool setting when finished. Master Spa is independent. The two-hour limit includes warm-up. Time shortcuts advance all bodies.
- Push to open the menu, rotate to choose an item, and push again to select. Back is always first. Choose Daily log. Rotate in graph view to change days. Tap the graph to switch to the list, then rotate to scroll by minute. Tap Back to return. Demo history includes three days of generated example readings plus the current simulation. Blue shows water and amber shows air.
- In Demo, choose Light color from the push menu. The ring previews the selected program. Push to apply it to the selected body or choose Restore. The simulator models five colors and seven shows from the [IntelliBrite guide](https://www.pentair.com/content/dam/extranet/nam/aquatics/north-america/aquatic-systems-photos-and-images/pool-pad-pro/commercial-pool-products/lighting/intellibrite/archive/2021/01/26/Manual-IntelliBrite-Controller-619751-English-Spanish-French.pdf#page=7). The show previews illustrate the palette. The demo uses example colors for its reset behavior.
- At 3 AM local simulation time, both spas end, jets and blowers stop, targets reset, and the original colors and initial pool heat selection return. This applies even if fewer than two hours have elapsed. Temperatures and log history are retained. Skip to 3 AM tests this without waiting.
- Keyboard controls after focusing the knob are arrows, Enter for push, T for target, J for jets, L for log and Escape to cancel.
- **Live**, available only in the optional dashboard, shows panel temperatures and requests, with all equipment controls disabled. The existing panel configuration is unchanged.
- Future device design calls for the ELECROW to read the panels directly, calculate estimates, and store a rolling log locally. Firmware and device storage are outside this web prototype. The demo never talks to a panel or authenticates to any service.

## Controller timeout research

The simulator cannot enforce a deadline on equipment. No IntelliCenter settings were changed. The following is a proposed design for future hardware, subject to commissioning.

Check the actual Egg Timer, Don’t Stop option and jet wiring for each installation. Keep the equipment map and readings in the private site notes.

Pentair describes the [Egg Timer for manual circuits](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/intellicenter-users-guide.pdf#page=62) and [Manual OP Priority and schedules](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/intellicenter-users-guide.pdf#page=27). The [group timer](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/intellicenter-users-guide.pdf#page=54) is another candidate. The manuals do not establish that a group will terminate an independently started blower or that every LAN start triggers the same timer.

- Use the powered IntelliCenter as the deadline authority. A two-hour spa Egg Timer would be a persistent panel setting affecting other manual users. Confirm it starts from a LAN activation and does not restart when an accessory changes or the remote reconnects. A timer on an accessory started late must expire by the original spa deadline. Do not assume a fresh two-hour accessory timer provides this.
- Before enabling remote use, arrange a supervised short-duration test with the heater safely out of service. Check controller countdown and actual spa, pump, blower, jets and shared-pool recovery with the remote disconnected, then powered down. Include a late blower start, an overlapping filtration schedule and a panel restart. Repeat for both panels. Keep independent accessories disabled for unattended use unless a panel-side cutoff or verified interlock handles them. Leave freeze protection and [heater cooldown](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/intellicenter-users-guide.pdf#page=94) intact.
- End the spa request rather than cutting power to the heater. An active pool or filtration program may then independently request heat. The proposed [overnight recovery window](ELECROW.md#overnight-recovery) runs from 3 AM until just before 4 PM local time. On boot or reconnect, check for missed restores and preserve newer manual or scheduled changes. This firmware design is separate from the demo's simulated 3 AM reset and from the mandatory two-hour equipment cutoff.

## Protocol and boundaries

IntelliCenter can advertise via mDNS under _http._tcp.local. Multiple controllers can share a host name. If DHCP changes the addresses, verify the panel identities, edit local/panels.json and restart. The server does not scan the subnet or accept connection targets from a browser.

The controller protocol is newline-delimited JSON over LAN TCP 6681. The reader does not require the WebSocket service on port 6680. Discovery and development used read queries GetQuery (GetHardwareDefinition and GetConfiguration) and GetParamList. The shipped monitor only sends **GetParamList**. Each request has a unique messageID. The reader accepts a matching SendParamList reply with a successful response code, reads OBJTYP and SUBTYP for inventory, then reads allowlisted equipment fields in batches. It skips unrelated replies and excludes user/permission objects. Each panel keeps a separate namespace even where IDs match.

The browser fetches GET /api/status while visible, every 30 seconds. A manual refresh within 10 seconds may reuse the most recent snapshot. Inventory is renewed after ten minutes. Errors preserve the last good values in memory and label them offline. No polling continues after the last visible dashboard tab closes. All files and telemetry stay on the PC.

The server binds to IPv4 loopback only. It serves fixed assets and fixed read-only status, history and CSV routes. It does not provide a command relay, subscription, write API, or equipment controls. Any later work on controls should have its own explicit authorization and separate interface. Keep this reader read-only.

## Verification

No live configuration is required for tests. Run `python -m unittest -v` to check outbound packets, response matching, fragmentation, field filtering, caching, offline recovery and HTTP restrictions using mocks. With Node 22 or newer, run `node test_ui.cjs` and `node test_session.cjs` for additional display checks. Neither suite contacts pool equipment.

## Community protocol references

- [Finding an IntelliCenter controller](https://github.com/parnic/node-intellicenter/wiki/Finding-an-IntelliCenter-controller) covers local discovery.
- [Communicating with an IntelliCenter controller](https://github.com/parnic/node-intellicenter/wiki/Communicating-with-an-IntelliCenter-controller) describes JSON messages and transports.
- [pyintellicenter API](https://github.com/joyfulhouse/pyintellicenter/blob/main/docs/API.md) describes inventory and telemetry readbacks.
- [Pentameter field documentation](https://pkg.go.dev/github.com/astrostl/pentameter/intellicenter) documents water modes and heat status.
