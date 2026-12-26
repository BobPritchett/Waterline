# Waterline · ELECROW firmware handoff

The [native firmware and operating guide](firmware/README.md) covers the 1.28-inch ELECROW rotary display. Direct control is limited to the physical knob and the functions below. The Windows monitor stays read-only. Both demos use synthetic data. Keep commissioning observations in the ignored local folder.

## Starting points

- [README](README.md) covers the dashboard, protocol, recording, warnings and offline tests. Open Waterline-demo.html directly for the simulation.
- [session.js](session.js) models the spa sessions and clock. [dial.js](dial.js) draws the knob. [test_session.cjs](test_session.cjs) exercises the model. [intellicenter.py](intellicenter.py) and [water.py](water.py) describe the existing reader and equipment interpretation. Keep the PC reader read-only.
- Match the actual board revision against [ELECROW's documentation](https://elecrow.com/wiki/CrowPanel_1.28inch-HMI_ESP32_Rotary_Display.html) before choosing libraries or pin assignments. Bring up the 240 × 240 circular display, touch, push and rotary input offline. Check flash capacity, partitioning, timekeeping and input direction on hardware.
- The device uses the local LAN independently of a PC. It records observations and accepts actions on its own screen. Neither the setup page nor USB accepts equipment commands.

## Control and recovery

The knob has no two-hour cutoff or automatic overnight restoration. Do not change timers or schedules. Do not replay starts, restore settings automatically, or adopt a session started from the Pentair app. A reboot returns to monitoring. A disconnect also discards pending automation. A successful change of a target, heating mode or light program can outlive the knob.

Press the display to start or stop. Use a light tap for Air, Jets and on-screen buttons. Only a knob-started Master Spa session arms a switch from Filtration to Therapy at target minus 4°F. An Air request can wait for reported Therapy circulation. Returning to Filtration below threshold can rearm automatic jets during a knob-started session. Stopping Master Spa disables heat in both modes and exits Therapy without forcing scheduled Filtration off. Competing changes to the monitored session cancel automatic switching. Stop when finished and check the panel after any incomplete sequence.

## Equipment verification

Record the panel identity, firmware, roles, addresses, mode and circuit assignments, accessories, light programs, schedules and timeout readings in local/SITE.md. Treat names and object IDs as panel-specific. Verify the intended panel independently of its IP address or advertised host name.

- On a shared system, the spa takes priority. IntelliCenter decides whether a pool program resumes after spa use.
- With filtration and therapy modes serving one spa, the two modes can have independent targets. Filtration may still request heat after therapy ends.
- Determine whether jets are activated through a pump speed, mode or separate circuit. Confirm the behavior of the blower, lights and heater locally. Check TIME and DNTSTP against each circuit's displayed Egg Timer.
- Preserve heater cooldown, freeze protection and other circulation needs. A generic heater request does not confirm ignition or provide reliable faceplate diagnostics. See the [heater warning](README.md#what-you-see).

## Interaction and logging contract

- Turn through available equipment, Settings and Help. On an awake dial a click acts immediately and cancels any tap. Press within menus to select. Keep Help scrollable, lists bounded and Back reachable. Daily log shows the selected body with date selection and minute scrolling.
- Use no Live badge. Identify Demo clearly. Hide temperature when off. Center digits alone with a hanging degree mark. Show one status line for heating, ETA or holding. Tap the temperature, turn and press to save. Start at 89° for a pool or 104° for a spa.
- Tap Lights, turn to preview and press to apply. Fill active Lights and Air buttons. The five base LEDs follow the applied color of the displayed running spa. Keep them dark when the spa or its lights are off.
- Tap Jets during Master Spa warm-up for early jets. Tap a spray for Filtration. The shared Pool Spa starts jets immediately. Show streams from measured pump activity and hollow bubbles from the reported blower state. A second Air tap cancels a queued request. Stop the blower before ending spa use or returning to Filtration.
- Keep the display bright with a running spa. Return to it after 15 seconds idle and alternate every 15 seconds when both are running. Without a running spa, dim at 30 seconds and sleep on an off dial after two minutes.
- Use Pentair property names for default labels and allow local renaming through Equipment. Network changes require a deliberate setup flow, successful controller checks and equipment confirmation. See the [operating guide](firmware/README.md#private-setup).
- Record water per active mode and air per panel about once per minute on device. Use timestamped, bounded local storage and batch writes for flash wear. Mark gaps and stale samples. Do not treat an untimed last reading as current. Hide water readings older than 15 minutes. Port trend checks from [recorder.py](recorder.py) and test disconnects, target changes, sensor rounding and clock shifts.

## Settings → About

**About** appears just before **Back** in Settings on the physical knob, its Demo mode and the browser simulator. Help is a separate dial. The first screen fits the circular display without scrolling.

| Line | Display |
| --- | --- |
| Heading | Waterline |
| Version | Current firmware build ID, or “Browser simulator” in the browser |
| Credit | Designed by Bob Pritchett |
| More info | BobPritchett.com |
| Action | Back |

Turn the ring to see the Waterline MIT credit and the location of the [third-party notices](THIRD_PARTY_NOTICES.md) at `github.com/BobPritchett/Waterline`. The address spans two lines on the display.

Press the display or tap Back to return to the About row in Settings. The usual 15-second idle return and input guard apply. The knob shows the same build ID as at startup. The browser’s accessible label includes the credit and website.

The [firmware UI tests](firmware/test/ui.inc) and [browser tests](test_dial.cjs) cover navigation, scrolling, Back and timeout. Navigating About leaves equipment, mode and network setup unchanged.

## Supervised verification

Use the app as an independent check during normal supervised use. Check the selected view, active circuit, target, pump activity, heater request, light program and blower. Confirm the actual outputs locally. Test cancellation and changed conditions with fixtures before live use. If readings differ, pause and inspect the panel before issuing another command. Keep servicing and fault diagnosis with qualified personnel.

## Development workflow

Keep design decisions and simulated tests in this repository. Keep addresses, panel-specific mappings, live readings, Wi-Fi credentials and commissioning results in the ignored local folder. See the [setup instructions](README.md) to rebuild the demo and run offline tests. Keep board identification, pinout and build steps in the operating guide.
