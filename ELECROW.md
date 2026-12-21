# Waterline · ELECROW firmware handoff

**Status** — Design notes for the 1.28-inch ELECROW rotary display. The web demo simulates control. The Windows monitor is read-only. No device firmware, confirmed LAN control path, or automatic equipment cutoff has been deployed. Keep panel observations in the ignored local/SITE.md file and verify them again before commissioning.

## Starting points

- [README](README.md) covers the dashboard, protocol, recording, warnings and offline tests. Open Waterline-demo.html directly for the simulation.
- [session.js](session.js) models the spa sessions and clock. [dial.js](dial.js) draws the knob. [test_session.cjs](test_session.cjs) exercises the model. [intellicenter.py](intellicenter.py) and [water.py](water.py) describe the existing reader and equipment interpretation. Keep the PC reader read-only.
- Match the actual board revision against [ELECROW's documentation](https://elecrow.com/wiki/CrowPanel_1.28inch-HMI_ESP32_Rotary_Display.html) before choosing libraries or pin assignments. Bring up the 240 × 240 circular display, touch, push and rotary input offline. Check flash capacity, partitioning, timekeeping and input direction on hardware.
- The device should run without an always-on PC. First implement direct read-only LAN monitoring, local logs and simulated controls. Live commands need separate authorization and supervised verification.

## Two-hour cutoff

**Decision** — The powered IntelliCenter must enforce the maximum run time even if the ELECROW loses Wi-Fi or power immediately after a start. Count from the original spa start, including warm-up. A phone, PC or reconnect task cannot guarantee this. If a cutoff cannot be verified, keep that remote start unavailable.

Pentair documents the [Egg Timer as a manual circuit timeout](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/intellicenter-users-guide.pdf#page=62). Its [setup instructions](https://partners.pentair.com/s/article/Adding-a-Feature-Circuit-on-IntelliCenter) place the duration in the saved circuit configuration. Treat an edit as a change to subsequent manual uses by anyone until explicitly restored. This is a reversible setting. No documented one-run duration argument for a LAN start was found. The effect of editing an active countdown and the behavior across a panel reboot remain unverified.

| Function | Proposed behavior | What must be proven |
| --- | --- | --- |
| Spa or Therapy | If the owner accepts a shared default, configure a two-hour Egg Timer once during commissioning. Check it before a remote start. | Confirm each LAN start arms the timer and that retries, accessory changes and reconnects cannot extend it. |
| Blower or independent jets | Prefer a panel interlock or a verified end time shared with the spa. At 8 PM start and 8:45 PM air on, all must end by 10 PM. | An independent two-hour blower timer could run until 10:45 PM. A separate group timer does not establish that it will stop an independently activated accessory. |
| Alternative for air | With approval, a short fixed blower timeout could allow short bursts only when the entire interval plus a margin fits before the original deadline. | Verify the timer on every start. Also verify early spa stop shuts down air, including when stopped at another control. |
| One-time schedule | Investigate as a panel-side alternative for a precise end time. | It writes a schedule and may start equipment. Verify cancellation, overlaps, time resolution and cleanup first. |

Do not rewrite a blower's saved duration to the remaining minutes at each start. An outage could leave that value in place. Restoring it immediately could also change the active countdown. Do not depend on the nightly cleanup for a cutoff. If a start acknowledgement is lost, read state and reconcile without repeating the start. Never restart or extend an expired session.

The demo also ends sessions at 3 AM. For hardware, the two-hour limit is mandatory. The 3 AM reset can wait for reconnect. A strict earlier cutoff at 3 AM during an outage would need separate panel support. See Pentair's [group timers](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/intellicenter-users-guide.pdf#page=54) and [one-time programs and manual priority](https://www.pentair.com/content/dam/extranet/nam/pentair-pool/residential/automation/intellicenter/manuals---user-docs/intellicenter-users-guide.pdf#page=28). An existing schedule may resume after a manual timeout.

## Overnight recovery

Use **3:00 AM inclusive to 4:00 PM exclusive**, in the installation's local time zone, as the proposed recovery window. It limits when cleanup may run. It does not prove that the equipment is idle. The current demo only simulates the 3 AM reset. Boot and reconnect handling below is intended for firmware.

1. Before a temporary override, persist the stable panel identity, object and field, original value, requested value, session ID, time, deadline and next eligible reset date. Preserve the first original across repeated edits. Track pending and confirmed changes separately and verify by reading back. Avoid writing unchanged values to flash.
2. At 3 AM, on boot, on reconnect and after time synchronization, check for a due reset. Require trustworthy local time, the expected panel and fresh state. Retry incomplete work within the window. Keep a completion record per field and date across power loss and clock changes.
3. Compare each due field separately. If already restored, mark complete without writing. If a person or schedule made a newer change, preserve it. Where ownership is uncertain, show a conflict and skip the write. Never infer ownership solely from a match after a long outage. Defer while in use, including an overlapping filtration schedule.
4. Restore only confirmed device overrides still owned by that session. Restore the original light program without powering on a light. Reset the knob's target preferences to 89°F and 104°F. Restore any panel settings to their own previous values. Never force circulation, turn on heat, or change a schedule as part of cleanup. Verify each restoration and keep unresolved items visible.
5. At or after 4 PM, defer missed cleanup to the next window and recheck for newer changes. A new evening session supersedes stale work. Never replay an old start. Track both panels independently. Keep temperature history.

| Scenario | Expected outcome |
| --- | --- |
| Offline at 3 AM, back at 9 AM | Check both panels. Restore eligible idle fields. Respect active filtration and retry affected items later. |
| First reconnect at 4 PM or 7 PM | Leave evening use alone. Reassess at the next 3 AM window. |
| New manual light color after the override | Preserve the newer color. No blind reset to blue or white. |
| Power loss halfway through cleanup | Re-read and skip completed fields. Resume eligible pending work only. |
| Spa started at 2 AM, device offline at 3 AM | The panel must still end the manual session by 4 AM. Cleanup may follow when available. |

## Equipment verification

Record the panel identity, firmware, roles, addresses, mode and circuit assignments, accessories, light programs, schedules and timeout readings in local/SITE.md. Treat names and object IDs as panel-specific. Verify the intended panel independently of its IP address or advertised host name.

- On a shared system, the spa takes priority. Ending the spa session should restore control to the previous pool program.
- With filtration and therapy modes serving one spa, the two modes can have independent targets. Filtration may still request heat after therapy ends.
- Determine whether jets are activated through a pump speed, mode or separate circuit. Confirm the behavior of the blower, lights and heater locally. Check TIME and DNTSTP against each circuit's displayed Egg Timer.
- Preserve heater cooldown, freeze protection and other circulation needs. A generic heater request does not confirm ignition or provide reliable faceplate diagnostics. See the [heater warning](README.md#what-you-see).

## Interaction and logging contract

- Rotate through Pool, Pool Spa and Master Spa. Touch starts or stops a session. Push opens the menu, rotation highlights an item, push selects. Back is first. Light color offers preview, apply and restore. Daily log opens a graph with day selection, then a touch switches to minute scrolling. No log icon on the home screen.
- Blue means heat off, rotating red and blue means warming, solid red means holding. Use one line under the water temperature, such as “Heat off”, “89° in 1h12m” or “Holding 89°”. Hide unreliable estimates. A target below the measured value means holding without a heat demand.
- Tap the temperature during warming or holding, rotate to adjust and tap Save. The demo uses 40–104°F. Verify actual allowed ranges and units per body. Pool defaults to 89°F and both spas to 104°F. These are user preferences, separate from existing controller targets.
- Mirror the display ring in the RGB ambient light. The web mockup uses the same angular gradient for both, including color previews. Check LED count, placement, direction, diffusion and brightness on the physical revision before mapping colors. If hardware has a single zone, sample one point on the changing ring. This feedback must never send commands to the pool lights.
- Start jets at target minus 2°F using a fresh reading. The plain text at left shows **Jets start at** and the threshold. Tap it to start immediately. Tap either spray to stop. Below threshold return to automatic. At or above threshold latch **Jets off** until tapped again or the session ends. Manual actions never extend the deadline.
- Show **Air** beside the red **Stop** action. Track selection separately from actual blower output. Use an outline for off, a clock for queued and a solid fill with bubbles only while running. Tapping Air again cancels it. Pause output when jets stop and keep the selection queued until jets resume in the same session. Clear overrides and queued air at stop, timeout or reset. Never replay after reconnect.
- For hardware, verify jet operation and controller-enforced cutoff before enabling the blower. Preserve the same safeguards for early starts. Draw mostly horizontal streams and hollow rising bubbles only with confirmed operation. Show unknown states explicitly.
- Record water per active mode and air per panel about once per minute on device. Use timestamped, bounded local storage and batch writes for flash wear. Mark gaps and stale samples. Do not treat an untimed last reading as current. Hide water readings older than 15 minutes. Port trend checks from [recorder.py](recorder.py) and test disconnects, target changes, sensor rounding and clock shifts.

## Before enabling any real control

With explicit approval and qualified support, resolve any outstanding heater faults and arrange supervised short tests with heating safely isolated. Verify on each panel how local and LAN activations affect countdowns and later starts. Include loss of Wi-Fi, loss of knob power, controller restart, late blower starts, early stops, simultaneous manual changes, schedule overlaps, midnight and the recovery-window boundaries. Observe actual outputs and panel state. Record firmware, before/after settings and results. Keep unverified functions disabled.

## Development workflow

Keep design decisions and simulated tests in this repository. Keep addresses, panel-specific mappings, live readings, Wi-Fi credentials and commissioning results in the ignored local folder. See the [setup instructions](README.md) to rebuild the demo and run offline tests. Record the board revision, pinout and verified build steps when hardware arrives.
