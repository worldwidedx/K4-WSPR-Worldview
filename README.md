# K4 WSPR and K4 WorldView

Two native Elecraft K4 applications, usable without a PC. WSPR runs the station’s WSPR sessions. WorldView brings station activity together on a map that answers two questions when you walk back into the shack. What did my antenna hear? Who heard me?

Requirements recovered from the [original K4 discussion](codex://threads/01a28caa-f72a-70a3-bed9-cb26bc0fdf90) and updated here. Development starts with standalone WSPR.

## Development build

**This build contains real transmitter control.** Checks include synthetic audio, an in-memory K4, offscreen K4 Qt under QEMU and live K4 operation. A 5 W operator transmission showed PC050L during transmit. Actual RF power still needs an external meter. WSPRnet confirmed uploads and a PSK Reporter record was independently observed. Physical bezel clearance, extended hopping and hardware fault recovery still require operator checks. No operator credentials or sample reports are packaged.

### Operating

1. Open Fn → WSPR → Setup. Tap an underlined field to edit it. Choose **Select band** under Operating band to see all ten bands and their dial frequencies. Leave Band Hopping off for fixed-band operation. Tap Power to choose a dBm and watts pair. Save applies station settings. Under **Remote Password**, enter the existing Globe password and tap Save Password. Replace Password and Forget affect only WSPR. If no WSPR login is saved, an existing K4-FT8 login is used when available. The password page identifies that fallback.
2. Monitor tunes VFO A to the WSPR dial in DATA A. Reception starts at the next complete two-minute period with enough preparation time. The waterfall spans the selectable 1400 to 1600 Hz range. Erase clears the visible decode list and preserves stored receptions. The same button changes to Stop Monitor, which ends monitoring and attempts to restore the original dial and mode if the radio remains on the channel.
3. Stop monitoring. Open **Setup → TX Audio Calibration** or the TX Calibration shortcut. Tap a band to inspect its saved measurement. Choose **Calibrate in K4 TEST** to measure drive for that band. Repeat for each desired band. The operating band and schedule are preserved. The page shows live ALC, drive and progress. Stop cancels the measurement. K4 TEST can switch an external amplifier relay. Practice simulation operates only on the display and cannot qualify a band for TX. Monitor checks current audio settings against WSPR and compatible FT8 measurements before enabling TX. **Tune requests an actual three-second RF carrier** using the selected power. Verify the radio and load before using either command.
4. Enable Tx arms randomized beacon slots while monitoring. Tx Next requests the next eligible period. The Enable Tx button changes to Halt Tx. Tap it again to disarm and end a transmission while continuing to monitor. **Back leaves monitoring and armed TX running.** Use Stop Monitor or Halt Tx before leaving if transmission is unwanted. A panel disconnect, missing heartbeat or changed radio state stops the operation. Calibration and UTC synchronization are checked before live TX.
5. In Schedule, **Balanced TX** defaults on. Receive periods favor the coordinated UTC bands. TX rotates through the available calibrated bands, giving priority to bands with no completed transmission and then the least recently used. At 20% automatic transmissions are spaced four to six eligible periods apart. Only completed transmissions count toward coverage. Rotation history lasts until the service restarts. Turn Balanced TX off for WSJT-X-style two-hour scheduling. Check each period's bands in Schedule. Empty periods pause decoding. RX only excludes a band from automatic TX. Sunrise and sunset windows use an approximate solar model and a fixed 60-minute duration. Schedule does not automatically key a tuner.
6. Open Map or hold the WSPR key in Fn for local RX paths and reports of your own beacons. Zoom under the mouse pointer with the wheel or tap + and −. Drag to pan and tap Reset to return to the full map. TX reports, WSPRnet uploads, PSK Reporter uploads and solar data are separate opt-ins. Remote reports come from [WSPR Live](https://wspr.live/) for your call and four-character grid. They cannot distinguish two radios using the same identity. Remote lookups disclose your callsign. Uploads publish station details and received spots. Retry is in memory for up to 15 minutes from the slot. WSPRnet ok counts server-confirmed additions. PSK Reporter sent counts UDP sends and cannot confirm receipt. Both counters reset on service restart.
7. Tap a callsign or marker for frequency, grid, prefix-derived DXCC entity, distance, bearing and UTC. Locations are grid centers. Previous and Next browse overlapping stations and reports.

### WorldView

Open **Fn** and hold **WSPR** for 0.6 seconds to open the yellow **WorldView** action. A short tap opens WSPR. Setup can use your WSPR grid or a separate four or six character locator. Without a grid the clock, solar pages, worldwide sensors, map and grayline still work. The map band is independent of tuning. Follow K4 queries VFO A with FA only. The map remembers its position if enabled. Tap empty terrain for a grid, short and long path bearings and distances. Tap QTH to center your station. The four optional distance rings are spaced at 1,000 km or 1,000 mi. Zoom for [Natural Earth](https://www.naturalearthdata.com/) country names and smaller Maidenhead squares.

- **Conditions** shows the modeled MUF(3000) at your grid from [KC2G](https://prop.kc2g.com/about/) contours. The colored values are individual ionosonde readings in MHz. Tap a value for the observation time and site. A band selection shows teal predicted paths, amber marginal areas, a directional first-return contour and dashed 3,000 km reference ring, and a gold circle at the farthest personal WSPR report in the last day. The colored band strip rates F2 potential. The nearest F2 return is the shortest estimated first return across bearings, rounded to 50 km. Each rated bearing needs all 13 distance samples. Below 18 complete bearings out of 24 the rating is gray and prediction alerts are suppressed. Green and predicted alerts require at least 12 favorable bearings. Yellow means 1–11, orange means none and 6 m stays gray. Arrows compare the same bearings across successive samples when at least 18 overlap, or show regional activity when model coverage is insufficient. Quiet bands alone do not establish closure.
- **WSPR** filters personal reports by direction, band and window. Heatmap shows report density. Replay advances the clock, grayline and recent paths through the chosen window. Pause and Live stop playback. Enable Regional WSPR to switch sources. It submits 25 neighboring four-character grid cells to [WSPR Live](https://wspr.live/) every five minutes. Regional RX means a receiver in the area heard a remote transmitter. Regional TX means a transmitter in the area was heard elsewhere. Regional reports are sampled by pair, band and quarter hour and may be incomplete. Public endpoints are purple. Bearings on the detail panel are relative to your QTH. My station uses your WSPR call and matching grid and requires no external logbook.
- **Solar** shows [NOAA SWPC](https://services.swpc.noaa.gov/) F10.7 flux, daily planetary Ap from all eight three-hour ap readings of a completed UTC day, Kp, forecast Kp in dated three-hour UTC blocks, six hours of GOES X-rays, the OVATION auroral oval and D-RAP absorption. Times are UTC. Old overlays expire. Stored plots remain available with timestamps. The solar toggle controls all external weather and ionosphere feeds.
- **Activity** summarizes up to 24 hours since the last exit. Tap a farthest report to locate it. Last 30 min browses recent personal receptions.
- **Alerts** opens on **Unread** when new alerts are waiting, otherwise on **Active**. Active includes current openings, fading paths, predictions and solar alerts. **Unread** includes all unreviewed alerts, even after an opening ends. Opening an alert or tapping **Mark all read** removes it from Unread and keeps it in Active or History. Alerts arriving after the tap stay unread.
- **History** lists inactive alerts. **Clear History** shows how many entries will be removed across all pages, including how many are unread. **Cancel** keeps them. **Delete inactive alerts** permanently removes those alerts and their saved details. Active alerts, WSPR reports and settings stay on the K4. If the history changes during confirmation, review the updated list before retrying.
- Reports from the same band, region and source update one opening. Changing station grids starts a new list. Geographic names follow reported grid centers and Natural Earth boundaries. If a grid cannot be assigned to land, the list shows its compass bearing.
- **Alerts → Alert Setup** lets you choose stations you hear, stations hearing you, regional WSPR, predicted F2 openings and solar X-rays at M1 or higher. Select bands for WSPR and F2, and remote regions for WSPR. Unknown region covers grids shown by compass bearing. Tap **Save** to return to the inbox. From **Setup → Opening alerts**, tap **Done** and then **Save**. Disabling alerts keeps your choices and history. These filters leave the map and radio settings unchanged.
- **Regional alerts** require Regional WSPR data. Pick 2, 3, 5 or 10 distinct transmitter/receiver pairs in 30 minutes. Repeated reports from one pair count once. By default, returns to the same regional opening before two hours of silence update the original alert and preserve its read status. Select no extra delay or 1, 2, 4, 8 or 24 hours. Predicted F2 and solar X-ray alerts require Solar data. New setups start with personal RX, TX and X-rays selected and the master switch off. Previously enabled installations keep their source selections.
- **Opening Detail** fits the reported paths and QTH. Shading marks the reported area. Teal paths show reception and gold paths show transmission relative to your station or the regional endpoints. Gray paths are other same-band activity from the detection window. Tap Show all to widen the view, Stations to inspect supporting reports, or Propagation for the saved model when available. Back returns to the alert list and preserves the original map. Alerts never retune or transmit.
- **Active** means evidence within 30 minutes. **Fading** means no evidence in the last 15 minutes or at least a 50% drop compared to the preceding 15 minutes. **Historical** means the trigger is no longer current. **Predicted** is a modeled F2 opening, not a reception report. Solar alerts show saved GOES readings and D-RAP when available. The original and latest observation windows are retained along with up to 1,500 intervening station pairs. Read historical entries expire seven days after the last observation. Older versions did not store evidence. First retained indicates the earliest available evidence for a recovered opening.

WorldView runs a separate low priority service. It reads WSPR via poll only, retaining the last observation snapshot. Storage under /var/local/k4-world includes settings, current feeds, up to 30,000 regional reports for 24 hours, and seven days of band and propagation summaries. The map samples up to 2,500 regional records across available intervals. At first start, a configured station's existing solar and idle preferences migrate to WorldView. Both are then controlled in WorldView Setup.

The directional estimate samples KC2G MUF and foF2 contours at path midpoints on 24 bearings in 250 km increments. A spherical uniform virtual layer is fitted at each midpoint using the [secant law](https://www.waves.utoronto.ca/prof/svhum/ece422/notes/20c-ionosphere.pdf). The nearest contour must be within 15 degrees. Sparse contours, absorption, antenna pattern, sporadic E and multiple hops limit accuracy. This estimate cannot establish actual reception. No grid is sent for the ionospheric calculation. Map selection never retunes the radio.



### Adjusting a beacon

On the operating screen, tap the power value for all ten K4 settings. The selection sets both the requested K4 output and the power encoded in the beacon. Right-click the waterfall or hold a finger still for half a second to place the red Tx marker. A quick tap or drag leaves it alone. Use minus or plus for 1 Hz steps, or hold to repeat. Tap the frequency for optional numeric entry. The 1400–1600 Hz audio range defaults to 1500 Hz. These adjustments save immediately on the operating screen and apply to the next eligible transmission. During preparation or transmission, the frequency control shows Next when you pick a new frequency. The current waveform stays unchanged. Power remains locked until the rig returns to receive. Changes in Setup wait for Save. Before each beacon or Tune, WSPR sets the K4 power and checks the readback (37 dBm requests 5 W via PC050L). It restores the previous power afterward if the dial and requested power are unchanged and the rig is in receive.

### Package and recovery

The development archive targets x86-64 K4 Linux with Python 3.7+, Qt 5.14.2, the shared K4 Fn row API v1, one free Fn slot and its existing restricted k4user account. The FT8 application itself is not a runtime dependency. This is a local Linux installer, not a bootable USB image. Keep the extracted package for removal. The installer rejects existing application files.

From the extracted K4-WSPR directory, run `python3 install.py selftest` for a temporary filesystem check. On a supported target, `python3 install.py install` as root installs and starts k4-wspr.service and k4-world.service. Restart the radio normally to load the shared WSPR / WorldView button. With the radio in receive and the app stopped, `python3 install.py remove` disables both services and removes matching files. A normal restart unloads the plug-ins. Station data including any saved login stays private under /var/local/k4-wspr.

### Upgrade and uninstall from the K4

WSPR and WorldView share one installation. Open **Setup** in either app. Save any pending changes, stop monitoring and calibration, turn off TX and leave the K4 in receive. Both operations restart the front display. Saved settings, credentials, calibration, reports and history remain on the radio.

- **Upgrade from USB** checks a signed `K4-WSPR-Install.zip` at the top level of a single FAT32 volume in the front port. Keep the ZIP intact. Review both versions and tap **Install Upgrade**. Only a newer release is accepted. Leave the drive connected until the display restarts.
- **Uninstall** asks for confirmation before removing both apps, their two services and their shared Fn button. **Cancel** returns to Setup. The shared Fn row and other apps stay installed.

For the one-time move from two Fn buttons to one, or for builds without those controls, stop WSPR in receive and run `python3 install.py upgrade --previous /path/to/previous/manifest.json --backup /path/to/new-backup`. All previous files must match. Restart the radio normally to load both services and plug-ins. Keep the backup and previous package.

Release builds use WSL. Set the new version in `wspr_update.py`, run `python3 build.py`, then `python3 package.py --sign`. The signing key stays outside the project. The unsigned development ZIP cannot be used for a front USB upgrade.

### Developer build

Run in WSL in this workspace. Uses the adjacent K4 Firmware/K4-FT8 sources and runtime cache, K4-WSJT-X, K4-DXCluster offscreen backend, QEMU and /var/tmp/k4-ft8-sdk. The decoder uses the default WSJT-X Fano path without optional Fortran OSD and pins the Debian FFTW runtime by checksum.

```sh
python3 transport.py
python3 decoder.py
python3 integration.py
FULL_WSPR=1 python3 -m unittest -v test_station
python3 build.py
python3 package.py
```

The live Qt panels are in live.h and spotmap.h. panel.h is an isolated bench fixture. The screen test uses offscreen Qt with synthetic reports. The full station test sends a timed waveform to an in-memory radio only. The integration test supplies 5,650 synthetic K4 audio packets, runs the target decoder, and stops at the outbound queues.

Supported messages are standard type 1. Compound and hashed calls, nonstandard grids, 60 m, a configurable grayline duration and fully automatic ATU handling are outside this build. Power choices map 20 to 50 dBm to K4 PC settings from 0.1 to 100 W. These are requests, not measurements. Test the target's meter, timeouts, power control and return to receive before unattended use.

## Operator requirements

- Standalone WSPR includes receive and transmit on day one. Integrate directly with the existing K4 work without a separate feasibility phase.
- Support PSK Reporter uploads when connected.
- Offer a geographic **Map** in WSPR itself, independent of WorldView. **RX** shows stations the K4 heard. **TX** shows stations reporting that they heard the K4. A transmission alone cannot establish reception.
- WorldView includes WSPR on day one. When WSPR is enabled, show the same two sets of stations there. Preserve the unattended station display concept.
- Use WSJT-X in WSPR mode for operating UX. The geographic map is a K4 addition.

## WSJT-X reference

The [WSJT-X user guide, WSPR Mode](https://wsjt.sourceforge.io/wsjtx-main_en.html) and the adjacent K4-WSJT-X source tree provide the baseline. The following are reference behaviors and implementation status, not additional release commitments.

| Reference | Behavior | Current K4 prototype |
|---|---|---|
| `doc/user_guide/en/images/WSPR_2.png` and `widgets/mainwindow.cpp` | UTC, dB, DT, Freq, Drift, Call, Grid, dBm, km or mi | Decoder rows in that order with km |
| `widgets/mainwindow.cpp` WSPR transmit dispatch | Tx frequency denotes the center of the four tones | Encoder uses center frequency |
| `doc/user_guide/en/wspr.adoc` | Monitor starts two-minute receive periods. Enable Tx and Tx Pct control randomized transmit periods. Band Hopping opens scheduling through Schedule. | Implemented in the station controller |
| `widgets/mainwindow.ui` and WSPR screen | Stop, Monitor, Erase, Enable Tx, Halt Tx, Tune, Tx Next, Upload spots, Tx power, dial frequency and period status | Operating and Setup pages |
| `doc/user_guide/en/images/WSPR_1a.png` | Wide Graph waterfall | Live FFT display |

## Shared WSPR map

Both native plug-ins use the same local station socket and map component. The map shows up to 500 recent local spots and 500 retrieved reports within the last day. Opening either page does not cause another upload.

The offscreen test uses fictional reports. Green solid paths indicate local reception and amber dashed paths indicate remote reception. Colors and layout are prototype choices. Land geometry comes from [Natural Earth 1:110m land](https://www.naturalearthdata.com/downloads/110m-physical-vectors/110m-land/) in hundredths of a degree.

## Earlier discussion notes

The following ideas are retained for context only. They are unconfirmed suggestions, separate from the operator requirements and WSJT-X baseline above.

<details>
<summary>Earlier design suggestions</summary>

### K4 WorldView

![Original WorldView concept with example DXCluster activity](docs/WorldView.png)

The mockup predates the WSPR requirement. Preserve its visual hierarchy and add WSPR as a primary layer. The pictured spots, conditions and counts are examples.

- **Header** — Large UTC clock, local time and date, SFI, A-index, Kp and source status.
- **Map** — Daylight, twilight, moving grayline, night lights, station location, callsigns and propagation paths. Keep band colors consistent and distinguish direction with arrows or labels.
- **WSPR RX** — Plot stations decoded locally, including recent history. Keep this layer available offline.
- **WSPR TX** — Retrieve WSPRnet reports of the operator’s callsign and show paths to reporting receivers. This view can display existing reports independently of native transmit support.
- **DXCluster** — Offer a separate optional overlay. Allow combined views while keeping third-party spots distinct from stations the K4 heard.
- **While away** — Summarize elapsed time, activity by band, stations and countries heard, and recent calls with frequency and age. Identify new entities when a worked log is available. Distinguish absent data from zero activity.
- **Activation** — Support manual Fn launch and a configurable idle timer. Return to normal operation on touch, tuning, a panel button or PTT. Entering or leaving the display must preserve radio operation and ongoing WSPR sessions.

### Integration and failure handling

Use a shared local interface independent of the application windows. WSPR owns decoding, session control, local history and uploads. WorldView reads recent records, live updates and reporting status. Keep the transport and storage format open.

Each observation should identify its source, UTC timestamp, transmitter, receiver, available locators, frequency, signal measurements and power. Preserve direction and provenance when combining feeds. Show missing locations in the list without inventing map coordinates.

Keep the map, clocks, grayline and local history usable without internet access. Indicate stale or unavailable network feeds. A failed service must leave the others running.

## Release decisions still open

- **Offline reports** resume automatically for new decodes. Decide how much older data to queue and retry for each service.
- **Additional sources** include local FT8 decodes, ADIF worked and wanted entities, and live radio frequency, mode, receiver and antenna state. Their release order is open.

Ideas for later include SUB receiver monitoring, propagation playback and heatmaps, antenna comparisons, touch-to-tune, a QTH-centered map, night dimming and rotating dashboard pages.

</details>

## Verification

1. Confirm the standalone map identifies both directions, rejects unrelated calls and missing remote grids, and returns to the WSPR screen. Check the same reports in WorldView.
2. Check every page, dialog and keyboard at 1024 × 600. Keep custom text, button outlines and hit areas within x = 22–1001 and y = 36–575 inclusive, preserving larger proven margins. Check painted and touch bounds together, including labels near map edges. Verify physical clearance on the K4. A screenshot alone cannot establish it.
3. Run local Windows GUI checks only in verified non-interactive mode. Set `QT_QPA_PLATFORM=offscreen` for Qt test processes. Use hosted CI for visible tests unless Tim explicitly requests a visible local run.

## K4 LCD regression checks

Use the shared ActionButton in fnbutton.h for both Fn keys. KUI uses the
factory actionFont and actionColor to paint labels separately from the face.
Compare both labels with FT8/FT4 on the physical Fn tray.

Keep all pages inside the frameless Qt::Tool window opened by Live::present(),
as in K4 Games. A child widget under KUI can sit behind the native S-meters
and panadapter even if raised. Run screen.cpp offscreen with a parent widget
to check the window type and the safe area for controls. With the K4 display
active, inspect WSPR, its map, Setup, Callsign and WorldView, then return to
the radio and confirm the native displays reappear. Offscreen rendering alone
cannot verify native stacking or physical bezel clearance.

## Idle displays

**Use just the built-in K4 screen.** Open **Fn**, long-press **WSPR**, then tap **Setup → Display options**. In the upper **Main K4 display** section, select **WorldView**. Choose **Regular map** or **Full map**, then tap **Maps & rotation** beside it. Select your maps and interval and tap **Save and show**. This saves the settings and starts the map immediately. Tap **K4** to return to the radio. Your rotation starts again after the selected idle time. No HDMI connection is needed.

Long-press **Fn → WSPR** to open WorldView. Go to **Setup → Display options** and choose a view separately for **Main K4 display** and **External monitor**. Any pair works, including the same view on both screens. Tap **Done → Save** to apply or **Done → Cancel** to discard. After a USB upgrade, restart the K4 normally once to load both plugins.

- **K4 default** keeps that screen on the normal radio display. The previous delay stays saved.
- **WSPR grid** shows the same latest 100 received decodes as the WSPR app. Scroll with the mouse wheel. Start monitoring on the front panel for new decodes. Erase in WSPR clears both tables. A saved DXCluster grid selection from v0.1.5 switches to WSPR grid.
- **WorldView** opens a map-only display with its own saved layout, maps, band and timing. Change setup on the front panel. Existing WSPR and Conditions preferences start as fixed WSPR and MUF respectively. Previous Solar and Activity tabs start as aurora and opening maps.

When you select **WorldView**, choose **Regular map** or **Full map** separately for each display. Regular map keeps the clocks, status and controls visible. Full map expands the map and keeps Alerts and Exit full available. This also applies to the HDMI Always setting. Switching layouts while viewing the map leaves your saved preference intact. Opening WorldView manually from Fn uses the regular layout.

Select an app to enable its delay in minutes. The front panel defaults to five minutes if there was no previous timer. HDMI also offers **Always** for continuous use. Each timer tracks input on its own display. Tap a timed grid or use **K4** on a timed map to return to the radio.

Existing installations keep their previous behavior. If an HDMI app previously suppressed the front timer, the main display starts on K4 default. Choose a main app to use the saved delay. A disconnected or mirrored monitor retains its selection and leaves the front panel independent.

### Map rotation

With **Remember map** on, pan or zoom WorldView on the front panel and close it. The external map follows that saved view. You can pan or zoom HDMI independently during rotation. It keeps that adjustment until you save a different front-panel view or restart the external map.

On the K4's extended HDMI desktop, WorldView automatically selects the highest advertised progressive resolution when the external map opens. The monitor may briefly go dark during the switch. Leaving WorldView restores the previous HDMI mode. The front panel stays at 1024 × 600.

On HDMI, move the mouse over the map to bring back the navigation buttons. They hide after 10 seconds without mouse movement. The map title, clocks and legend stay visible. **Full map** places them over the map. **Regular map** reserves space above and below it. With **Country labels** enabled, zoom in to see names that would cross a border or overlap another label at world scale.

1. On the K4 front panel, open **Fn** and long-press **WSPR** to open **WorldView**. The idle map on HDMI has no Setup button.
2. Tap **Setup** at the upper right, then **Display options** at the top. The next screen is titled **Idle displays**.
3. In **Main K4 display** (upper half) or **External monitor** (lower half), select **WorldView**. This reveals a row below **Idle minutes**.
4. Tap **Maps & rotation** to the right of **Full map**. The button also shows the current mode.
5. Choose **Fixed** to keep one map on screen, **Rotate** to cycle through maps in the order you select them, or **Adaptive** to let events briefly interrupt that cycle. The numbers on the selected maps show their order.
6. Choose the maps and band. For rotation, set **Interval** (15 seconds to 10 minutes). **Idle minutes** controls when WorldView starts. **Interval** controls how long each map stays on screen.
7. In **Adaptive**, tap **Events ›** to choose which conditions can interrupt the cycle, then tap **Done** to return to the maps page.
8. To start the built-in map immediately, tap **Save and show**. Otherwise tap **Done** on the maps page, **Done** on Idle displays, then **Save** in WorldView Setup.

**Save** closes Setup automatically. With an idle app selected on either display, the front panel returns to the radio so the idle timer can start. If Setup stays open, check the yellow message near the bottom. Correct the problem and tap **Save** again. **Cancel** returns to WorldView and discards unsaved changes.

Choose WSPR RX, TX or both, MUF, propagation paths, openings, aurora, absorption or greyline. **Overlay WSPR** adds white observed paths on compatible maps. Colored propagation overlays appear one at a time. **Skip missing data** bypasses unavailable maps when another selection is usable. With no usable selection the map explains what is missing. Choose a specific band, follow VFO A, show all bands or rotate through HF bands after each pass through the maps. These choices never tune the radio.

Use **Next**, tap blank map space or swipe horizontally at world zoom to step through the rotation. Hold the map for 600 ms to pause or resume. At higher zoom drag to pan. Tap a callsign, sensor or prediction endpoint to inspect it. The rotation waits while details are open.

### How Adaptive works

Suppose you alternate **WSPR RX + TX** and **MUF coverage** every minute. While WSPR is on screen, WorldView detects a geomagnetic storm. If you enabled **Geomagnetic storm** and current aurora data is available, **Aurora** appears for one minute, even if you left it out of your rotation. WorldView then returns to WSPR for a full minute before moving on to MUF. Tap **Next** during the event to return early.

You can also select just one everyday map and let events interrupt it. For example, keep WSPR on screen and enable only **Band opening** under **Events ›**.

| Event | When it triggers | Temporary map |
| --- | --- | --- |
| Band opening | An active opening first detected less than 15 minutes ago matches your alert filters and map band | Observed paths for that region and band |
| Geomagnetic storm | Planetary Kp reaches 5 or higher | Aurora |
| Solar flare | Solar X-rays reach M or X class | Absorption |
| Improving F2 | The share of directions with favorable modeled coverage on a band rises by at least 15 percentage points between recent readings | MUF coverage for that band |
| Local greyline | The Sun is within 6° of the horizon at your station grid, near sunrise or sunset | Greyline |

WorldView skips event maps without usable data. A continuing storm or flare won't interrupt every cycle. **Pause** and open map details suspend automatic interruptions. These settings affect only the display. They leave the K4 frequency, alert subscriptions and read status unchanged.

### Reading predicted paths

The WorldView F2 estimate samples [KC2G](https://prop.kc2g.com/) foF2 and MUF(3000) contours along the short great-circle route from the configured grid to representative points in the bundled country data. The minimum number of equal hops keeps each hop within 3,000 km, up to seven hops. Each midpoint uses a spherical equivalent-height estimate. The lowest hop MUF limits the route. Missing or inconsistent midpoints exclude the route. The display selects a representative supported route per 10-degree bearing sector. All bands uses the highest supported HF WSPR frequency per route. Tap the endpoint for the destination, estimated path MUF, hop count and reason for the color.

Green indicates frequency at or below 85% of modeled MUF. Amber indicates less margin or a predominantly sunlit path below 8 MHz. Red flags [D-region absorption](https://www.swpc.noaa.gov/products/d-region-absorption-predictions-d-rap) at the operating frequency, an [auroral oval](https://www.swpc.noaa.gov/products/aurora-30-minute-forecast) sample of at least 30%, or a high-latitude route during Kp 5 or higher. Weather flags use available current observations. Gold greyline paths point toward twilight destinations. The thresholds are display heuristics. A blank area can mean incomplete data or sampling. This is a short-path ionospheric screening model. It does not estimate signal strength, noise, antenna performance, ground reflection loss, contact probability, sporadic E or long-path propagation. A displayed prediction is not a verified opening.

## WorldView data and maps

The large clock is UTC. The smaller clock and date use the center of the WorldView station grid, falling back to the WSPR grid. Use six characters near a time-zone boundary. Without a usable grid, local time shows dashes. Changing the display clock does not affect WSPR timing, the system clock or UTC forecast periods.

The offline lookup in [clockdata.py](clockdata.py) uses [tzfpy](https://pypi.org/project/tzfpy/) and [timezone-boundary-builder](https://github.com/evansiroky/timezone-boundary-builder) with © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). The derived boundary database is available under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). [IANA time-zone data](https://www.iana.org/time-zones) 2026f supplies UTC offsets for 2020–2100. Regenerate with [make_clock.py](make_clock.py) and updated data packages when local rules change.

WorldView uses NASA Earth Observatory [Blue Marble Next Generation with topography and bathymetry](https://science.nasa.gov/earth/earth-observatory/blue-marble-next-generation/base-topography-bathymetry/) (August 2004) and [Black Marble](https://science.nasa.gov/earth/earth-observatory/earth-at-night/maps/) (2016, NASA Earth Observatory and NOAA/NASA Suomi NPP). Both JPEGs ship with the application. Lighting follows UTC using an approximate solar declination. The historical imagery is a geographic background. Longitude wraps in either direction while panning.

Individual MUF readings come from [KC2G and contributing ionosonde networks](https://prop.kc2g.com/acknowledgments/). Readings over an hour old are excluded. DXCluster remains independent.
