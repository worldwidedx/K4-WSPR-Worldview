# K4 WSPR and K4 WorldView

**WSPR** and **WorldView** run directly on the Elecraft K4 without a PC. WSPR receives and transmits beacons. WorldView maps the stations you heard and those that heard you, so you can compare recent reports with predicted HF openings.

WorldView’s [propagation maps](#worldview-hf-planning) show expected signal strength, path reliability and the best band from your station. Tap a destination to compare bands over the next 24 hours. The K4 calculates these predictions locally using the **ITU-R P.533** HF propagation model and the **ITU-R P.372** radio noise model.

For current conditions, WorldView estimates maximum usable frequency (MUF) from **KC2G** ionospheric data and displays NOAA’s **D-RAP** absorption and **OVATION** aurora maps.

[Install with SystemRescue](#install-with-systemrescue) · [Update from USB](#update-from-usb) · [Uninstall](#uninstall)

## Screenshots

Select a screenshot to see the full K4 display. These examples use sample station data.

### WSPR

| Waterfall and decodes | Receive and transmit paths | Band hopping |
|:---:|:---:|:---:|
| [![WSPR waterfall and two decoded 20 m beacons](docs/screenshots/wspr-monitor.png)](docs/screenshots/wspr-monitor.png) | [![WSPR map with received stations in teal and reports of transmitted beacons in gold](docs/screenshots/wspr-map.png)](docs/screenshots/wspr-map.png) | [![WSPR schedule with separate band selections for sunrise, day, sunset and night](docs/screenshots/wspr-schedule.png)](docs/screenshots/wspr-schedule.png) |

### WorldView

| 20 m reliability | Best band by destination | 24-hour path forecast |
|:---:|:---:|:---:|
| [![WorldView map of predicted 20 m FT8 reliability from grid FN42](docs/screenshots/worldview-reliability.png)](docs/screenshots/worldview-reliability.png) | [![Full-screen WorldView map colored by the most reliable HF band](docs/screenshots/worldview-best-band.png)](docs/screenshots/worldview-best-band.png) | [![Hourly P.533 reliability across ten bands from FN42 to IO91](docs/screenshots/worldview-path.png)](docs/screenshots/worldview-path.png) |

## Install, update, or uninstall

WSPR and WorldView share one **Fn** button. Use SystemRescue for the first install, then use the K4 front panel to update or uninstall. You won’t need a K4 Linux password or SSH.

### Install with SystemRescue

**Prepare the USB stick**

1. Reuse the writable SystemRescue stick from the [K4 MIDI and Keyboard Mapper](https://github.com/worldwidedx/K4-MIDI-Keyboard-Mapper#1-make-the-bootable-installer-usb). To make a new one, download [SystemRescue for amd64](https://www.system-rescue.org/Download/) and follow the [USB instructions](https://www.system-rescue.org/Installing-SystemRescue-on-a-USB-memory-stick/). On Windows, choose **ISO Image mode** in Rufus. **Creating a new boot stick erases the selected drive.**
2. Download [**K4-WSPR-SystemRescue.zip**](dist/K4-WSPR-SystemRescue.zip) and check its [SHA-256 checksum](dist/K4-WSPR-SystemRescue.zip.sha256). Extract it to the top level of the stick. Check that the `K4-WSPR` folder contains `Install-K4-WSPR`. Leave the inner `K4-WSPR-Install.zip` zipped. Eject the stick.

**Install on the K4**

1. Shut down the K4 normally. Connect a USB keyboard, a display that shows the boot menu and the stick. Power on, boot from USB and choose **Boot SystemRescue using default options**.
2. At the rescue prompt, enter this one command.

   ```sh
   bash /run/archiso/bootmnt/K4-WSPR/Install-K4-WSPR
   ```

3. Choose the K4’s internal **ext4** root partition from the list. Check the partition and hostname shown after the read-only check. If both are correct, type the exact **INSTALL** confirmation shown. If unsure, press **Ctrl+C** before confirming.
4. Wait for the installation and unmount to finish. Press **Enter** to reboot from the internal disk. Open **Fn** and tap **WSPR** for WSPR or hold it for WorldView.

The installer needs one free Fn slot. It reuses the shared Fn row and locked service account or creates them if missing. It stops if WSPR is already installed. The installer has been tested on simulated K4 filesystems. A first install on a physical K4 is still pending.

### Update from USB

1. Get the newer signed `K4-WSPR-Install.zip` from inside the new SystemRescue package. Copy that file **unopened** to the top level of a single-volume FAT32 drive.
2. Save settings and stop calibration. In WSPR, tap **Halt Tx** and **Stop Monitor** if shown. Leave the K4 in receive.
3. With the K4 running normally, insert the drive in the **front USB port**. In either app, tap **Setup → Upgrade from USB**. Check the two versions and tap **Install Upgrade**.
4. Leave the drive connected until the front display restarts. Remove it and restart the K4 normally to reload both displays.

For v0.1.x, v0.2.0 or a build without the updater, see [older installations](docs/legacy-install.md).

### Uninstall

Stop calibration, transmission and monitoring as above. On the front display, open either app and tap **Setup → Uninstall → Uninstall Both Apps**. Wait for the display to restart, then restart the K4 normally.

The shared Fn row and other apps stay installed. Updates and removal preserve settings, saved logins, calibration, reports and alert history.

## WorldView HF planning

Hold **Fn → WSPR** to open WorldView. Select **Conditions → Prediction maps**. Choose a map, then a band. Select **Choose map** to change layers or **Conditions** to return to live MUF. Tap a station or empty location and choose **Predict** for the route and hourly comparison. The station grid in Setup determines the origin. No contacts, log file or external monitor are required.

| Map | What you can read |
| --- | --- |
| Reliability | Percentage of the month at the selected UTC hour when median circuit performance is expected to meet the mode's SNR requirement. Transparent below 10%. Grey represents unavailable samples. |
| Signal strength | SNR margin by default. Zero dB is the mode threshold. Select SNR or received power in dBm in Propagation setup. |
| Best band | Colors represent meters. The best band meets the SNR threshold and has the highest reliability, with margin breaking ties. Unshaded areas have no qualifying band. |
| 24 h forecast | Step an hour in either direction, return to Now, or Play the next 24 hourly slots. The terminator and local time follow the selected slot. |
| Predicted vs observed | The reliability map with recent WSPR paths. Teal shows local reception, gold shows reports of your beacons, white shows regional reports. Rings mark endpoints below 25% predicted reliability. A quiet region may lack reporting stations. |

**Destination details** show a short or long path, azimuths, distances, three leading bands, basic and operational MUF, SNR, received power, margin and an estimated lowest usable frequency. LUF here is the first 0.1 MHz sample from 1.6 to 30 MHz to reach the SNR threshold. A dash means no usable sample. The chart shows 24 hours of reliability percentages for each band. Tap or click **UTC** in its upper left corner to switch the column headings and peak window to **Local**. Select **Local** to switch back. The times follow your station grid and the daylight-saving offset for each hour. With an unknown station zone, the chart stays in UTC. Changing the clock leaves the forecast, band and highlighted hour in place. The path page automatically uses the connected HDMI display’s size when opened there and the compact layout when opened on the radio. Tap the band button to cycle the selected row. The peak window starts at the highest hourly reliability and extends while the following hours remain within five percentage points. The WSPR count covers the last 30 minutes within 300 km of the destination, independent of the chosen forecast hour.

**Setup → Propagation** controls prediction assumptions. Tap a field, choose a value, then **Done → Save**. Defaults are 100 W, SSB, short path, residential receiver noise and automatic solar activity. Follow K4 reads configured power. Model settings never change radio power, mode, tuning or transmit scheduling. Both antennas are resonant horizontal half-wave dipoles aimed broadside along the selected path. TX height defaults to 35 ft and RX stays at 35 ft. The idealized elevation pattern combines free-space broadside gain with horizontal reflection from average ground (relative permittivity 13, conductivity 5 mS/m). No feedline loss, terrain or actual station orientation is modeled. Both paths uses the more reliable route at each sample. Use the path button in details to examine either direction separately.

**Rotating maps** are under **Setup → Display options**. In the Main K4 display or External monitor section, select **WorldView → Maps & rotation**. Live and prediction maps share one sequence. Each has its own [band selection](#choosing-a-map-band). For predictions, tap **Prediction maps → Prediction band → Rotate bands**, check the bands you want and tap **Done**. The main panel offers **Save and show** for immediate use. Otherwise tap **Done** back to Setup, then **Save**. On a prediction map, tap or left-click a location, then choose **Predict** to see its chart. Use **Next** to advance the rotation. See [Map controls](#map-controls) for touch and mouse instructions.

**Alerts → Alert Setup → P.533 alerts** offers four optional rules, all off by default. Enable alerts, choose HF bands, regions, reliability, notice time and any WSPR sources needed. Save in Alert Setup. Predicted and best-window alerts use one reference grid per land region, listed in propagation.py. Confirmed and unexpected activity use distinct selected WSPR pairs in the last 15 minutes for that region, not necessarily the reference grid. Unexpected means below 25% modeled reliability. The detail map draws the sample route in gold. The same regional band event is updated while active. The existing silence interval also suppresses rapid repeats. In Adaptive mode the separate Events page offers unexpected WSPR, rising average regional reliability (15 percentage points) and a change in the leading regional band (at least 50% mean reliability). These use the same band and region filters.

### Model inputs and limitations

WorldView runs the [ITU-R Study Group 3 reference implementation](https://github.com/ITU-R-Study-Group-3/ITU-R-HF/tree/82017594a1c6cacfaa7e86954c4ae7b3a5825a3d) for P.533 with P.372 noise locally. The signed installer includes checksums for the monthly ITU files. At service startup and each UTC month change, WorldView keeps only the current and following month in `/var/local/k4-world/hf` (about 22 MiB). It deletes expired ITU tables and downloads only missing or damaged files from the pinned ITU repository. A failed download leaves usable months intact. WorldView checks local file metadata every 12 hours. If a needed file is missing or damaged it tries to fetch just that file. It checks again after 3 hours if the current month is unavailable, or 12 hours if only the following month is missing. It waits to start a transfer during WSPR transmission, calibration and decode windows. Downloads run one file at a time and stop at the first failure. A complete cache produces no scheduled ITU network requests. A forecast crossing into an unavailable month has blank hours for that month. An offline K4 can calculate predictions for any saved month that also has an R12 input.

With Solar data on, WorldView checks the [NOAA monthly solar-cycle prediction](https://services.swpc.noaa.gov/json/solar-cycle/predicted-solar-cycle.json) daily. It converts the modern smoothed SSN to original R12 by multiplying by 0.6 per [ITU-R P.371-9](https://www.itu.int/rec/R-REC-P.371/en), rounded into 1–311. Automatic mode uses a saved forecast for the requested year and month. The map labels the input **Cached R12** after 48 hours since download or when Solar data is off. You can also set R12 manually. A manual R12 still requires the ITU files for the chosen month. The optional live overlay shows current absorption, aurora and local F2 coverage when available. These observations leave the statistical percentages unchanged. Future hours use statistical predictions only.

Planning frequencies in MHz are 1.84, 3.57, 5.36, 7.10, 10.12, 14.10, 18.10, 21.10, 24.93 and 28.20. They are representative samples, not suggested operating frequencies. The SNR-only assumptions are SSB +10 dB in 2400 Hz, CW +3 dB in 500 Hz, FT8 −21 dB and WSPR −30 dB in 2500 Hz. The last two are approximations using the [WSJT-X reference bandwidth](https://wsjt.sourceforge.io/wsjtx-main_en.html). They do not simulate decoders or multipath tolerance. Predictions describe typical monthly conditions, not the chance of completing a QSO now.

A single low-priority worker shares cached results between displays. A 10° preview refines through 6° to 2° while selected. On HDMI all five prediction layers use the actual display size and interpolate directly from the model grid. A tapped point uses its own coordinates. Background work pauses for WSPR transmission, calibration and around decode boundaries. Fast rotation can show previews. Missing model inputs are reported separately.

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
- **Solar** shows [NOAA SWPC](https://services.swpc.noaa.gov/) F10.7 flux, daily planetary Ap from all eight three-hour ap readings of a completed UTC day, Kp, forecast Kp in dated three-hour UTC blocks, six hours of GOES X-rays, the OVATION auroral oval and D-RAP absorption. Times are UTC. Aurora expires after 90 minutes and absorption after 30 minutes. WorldView checks these layers and X-rays about every five minutes, and solar flux and Kp every 15 minutes. A successful check replaces the saved snapshot for that feed. On failure, stored plots remain available with timestamps. The separate history table keeps seven days of Kp. The solar toggle controls all external weather and ionosphere feeds.
- **Activity** summarizes up to 24 hours since the last exit. Tap a farthest report to locate it. Last 30 min browses recent personal receptions.
- **Alerts** opens on **Unread** when new alerts are waiting, otherwise on **Active**. Active includes current openings, fading paths, predictions and solar alerts. **Unread** includes all unreviewed alerts, even after an opening ends. Opening an alert or tapping **Mark all read** removes it from Unread and keeps it in Active or History. Alerts arriving after the tap stay unread.
- **History** lists inactive alerts. **Clear History** shows how many entries will be removed across all pages, including how many are unread. **Cancel** keeps them. **Delete inactive alerts** permanently removes those alerts and their saved details. Active alerts, WSPR reports and settings stay on the K4. If the history changes during confirmation, review the updated list before retrying.
- Reports from the same band, region and source update one opening. Changing station grids starts a new list. Geographic names follow reported grid centers and Natural Earth boundaries. If a grid cannot be assigned to land, the list shows its compass bearing.
- **Alerts → Alert Setup** lets you choose stations you hear, stations hearing you, regional WSPR, predicted F2 openings and solar X-rays at M1 or higher. Select bands for WSPR and F2, and remote regions for WSPR. Unknown region covers grids shown by compass bearing. Tap **Save** to return to the inbox. From **Setup → Opening alerts**, tap **Done** and then **Save**. Disabling alerts keeps your choices and history. These filters leave the map and radio settings unchanged.
- **Regional alerts** require Regional WSPR data. Pick 2, 3, 5 or 10 distinct transmitter/receiver pairs in 30 minutes. Repeated reports from one pair count once. By default, returns to the same regional opening before two hours of silence update the original alert and preserve its read status. Select no extra delay or 1, 2, 4, 8 or 24 hours. Predicted F2 and solar X-ray alerts require Solar data. New setups start with personal RX, TX and X-rays selected and the master switch off. Previously enabled installations keep their source selections.
- **Opening Detail** fits the reported paths and QTH. Shading marks the reported area. Teal paths show reception and gold paths show transmission relative to your station or the regional endpoints. Gray paths are other same-band activity from the detection window. Tap Show all to widen the view, Stations to inspect supporting reports, or Propagation for the saved model when available. Back returns to the alert list and preserves the original map. Alerts never retune or transmit.
- **Active** means evidence within 30 minutes. **Fading** means no evidence in the last 15 minutes or at least a 50% drop compared to the preceding 15 minutes. **Historical** means the trigger is no longer current. **Predicted** is a modeled F2 opening, not a reception report. Solar alerts show saved GOES readings and D-RAP when available. The original and latest observation windows are retained along with up to 1,500 intervening station pairs. Read historical entries expire seven days after the last observation. Older versions did not store evidence. First retained indicates the earliest available evidence for a recovered opening.

WorldView runs a separate low priority service. It reads WSPR via poll only, retaining the last observation snapshot. Storage under /var/local/k4-world includes settings, current feeds, up to 30,000 regional reports for 24 hours, and seven days of band and propagation summaries. The map samples up to 2,500 regional records across available intervals. At first start, a configured station's existing solar and idle preferences migrate to WorldView. Both are then controlled in WorldView Setup.

When Regional WSPR is enabled, WorldView continues checking for openings even with both displays set to K4. It skips identical reports from the previous download and reuses the map sample for unchanged 15-minute intervals. After a restart, cached reports are available immediately and the next regional check is due five minutes after the last successful check. You can turn off Regional WSPR in WorldView Setup to stop those downloads and regional alerts.

### Dormant mode

Each app has its own **Dormant mode** control in **Setup**. Both default to On. The note at the bottom of Setup explains what will keep that app awake. Tap **Save**, then return to the radio. Reopen the app from Fn to wake it. Your saved settings, reports and alert history are retained.

* **WSPR** sleeps when closed with **Fetch TX reports** off and the radio session stopped. Closing the panel during monitoring, transmission, tuning or calibration leaves that operation running. WSPRnet and PSK Reporter uploads can finish. The station safety watchdog remains active.
* **WorldView** sleeps when closed with **Solar data**, **Regional WSPR** and **Opening alerts** off and both displays set to **K4 default** in **Display options**. A scheduled WSPR grid or WorldView map keeps the display service awake. While asleep, WorldView pauses station polling, alert checks, Follow K4 queries, prediction work and ITU file maintenance. Work already in progress can finish.

Turn **Dormant mode** off in either app to keep that service awake even when all its background features are off. Changing this option leaves your feed, alert and display selections intact.

The directional estimate samples KC2G MUF and foF2 contours at path midpoints on 24 bearings in 250 km increments. A spherical uniform virtual layer is fitted at each midpoint using the [secant law](https://www.waves.utoronto.ca/prof/svhum/ece422/notes/20c-ionosphere.pdf). The nearest contour must be within 15 degrees. Sparse contours, absorption, antenna pattern, sporadic E and multiple hops limit accuracy. This estimate cannot establish actual reception. No grid is sent for the ionospheric calculation. Map selection never retunes the radio.



### Adjusting a beacon

On the operating screen, tap the power value for all ten K4 settings. The selection sets both the requested K4 output and the power encoded in the beacon. Right-click the waterfall or hold a finger still for half a second to place the red Tx marker. A quick tap or drag leaves it alone. Use minus or plus for 1 Hz steps, or hold to repeat. Tap the frequency for optional numeric entry. The 1400–1600 Hz audio range defaults to 1500 Hz. These adjustments save immediately on the operating screen and apply to the next eligible transmission. During preparation or transmission, the frequency control shows Next when you pick a new frequency. The current waveform stays unchanged. Power remains locked until the rig returns to receive. Changes in Setup wait for Save. Before each beacon or Tune, WSPR sets the K4 power and checks the readback (37 dBm requests 5 W via PC050L). It restores the previous power afterward if the dial and requested power are unchanged and the rig is in receive.

### Developer build

The commands below produce `build/K4-WSPR-WorldView-dev.zip` for local shell installation. For a signed release, set the version in `wspr_update.py` and replace the final command with `python3 package.py --sign`. This also produces `build/K4-WSPR-Install.zip` for the front USB updater. The signing key stays outside the project.

Run `python3 -B rescue/build.py` after signing to create the SystemRescue ZIP and checksum in `dist/`. The builder checks the signed ZIP and the shared Fn host from the adjacent K4-FT8 checkout.

Run in WSL in this workspace. Uses the adjacent K4 Firmware/K4-FT8 sources and runtime cache, K4-WSJT-X, K4-DXCluster offscreen backend, QEMU and /var/tmp/k4-ft8-sdk. The decoder uses the default WSJT-X Fano path without optional Fortran OSD and pins the Debian FFTW runtime by checksum.

```sh
python3 transport.py
python3 decoder.py
python3 integration.py
FULL_WSPR=1 python3 -m unittest -v test_station
python3 build_hf.py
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
6. Tap the maps you want. Use **Prediction maps** or **Live maps** at the lower left to switch pages. Set **Live band** and **Prediction band** separately. For rotation, set **Interval** (15 seconds to 10 minutes). **Idle minutes** controls when WorldView starts. **Interval** controls how long each map stays on screen.
7. In **Adaptive**, tap **Events ›** to choose which conditions can interrupt the cycle, then tap **Done** to return to the maps page.
8. To start the built-in map immediately, tap **Save and show**. Otherwise tap **Done** on the maps page, **Done** on Idle displays, then **Save** in WorldView Setup.

**Save** closes Setup automatically. With an idle app selected on either display, the front panel returns to the radio so the idle timer can start. If Setup stays open, check the yellow message near the bottom. Correct the problem and tap **Save** again. **Cancel** returns to WorldView and discards unsaved changes.

Choose WSPR RX, TX or both, MUF, propagation paths, openings, aurora, absorption or greyline. **Overlay WSPR** adds white observed paths on compatible maps. Colored propagation overlays appear one at a time. **Skip missing data** bypasses unavailable maps when another selection is usable. With no usable selection the map explains what is missing.

### Map controls

These controls apply to WorldView on the main idle display and external monitor. Move the mouse over the HDMI map to reveal the buttons. During rotation, **Next** advances and **Pause** changes to **Resume**. Closing a station or location panel lets the rotation continue.

| What you want to do | K4 touchscreen | Mouse on the external display |
| --- | --- | --- |
| Advance on a live map | Tap empty map space or **Next**. | Left-click empty map space or **Next**. |
| Inspect a location on a prediction map | Tap a callsign or empty spot, then tap **Predict**. | Left-click a callsign or empty spot, then click **Predict**. |
| Advance on a prediction map | Tap **Next**. | Click **Next**. |
| Inspect a station or sensor | Tap its marker or label. | Left-click its marker or label. |
| Pause or resume rotation | Hold one finger still on the map for 0.6 seconds, then lift it. | Hold the left button for 0.6 seconds without moving the mouse, then release it. |
| Change maps when fully zoomed out | Swipe left for the next map or right for the previous map. | Hold the left button and drag left for the next map or right for the previous map. |
| Pan when zoomed in | Drag the map with one finger. | Turn the wheel to zoom at the pointer. Hold the left button and drag to pan. |

### Forecast timing

The **24 h forecast** uses the same **Interval** as the other maps. For example, with a 15-second interval and two maps, WorldView shows one forecast for 15 seconds, then WSPR for 15 seconds. **This hour** is the current hourly prediction. **+1 h** is the next hour. The legend gives the date and time.

With **Rotate bands**, WorldView shows the same forecast hour once on each checked prediction band before moving to the next hour. If you choose 40 and 20 m, successive forecast visits show 40 m this hour, 20 m this hour, 40 m at +1 h, then 20 m at +1 h. After +23 h the sequence starts over.

To review the hours consecutively, choose **Fixed → 24 h forecast**, select a **Single band** and set the interval. **Next** advances one hour. When fully zoomed out, swipe or drag left to move ahead an hour or right to go back. **Pause** holds the current frame. **Conditions → Prediction maps → 24 h forecast** also offers manual hour controls and **Play**.

### Choosing a map band

Set bands in **Maps & rotation** for the display you want to change. The K4 and HDMI monitor each remember separate lists for live maps and predictions. These settings never tune the K4, change WSPR’s hopping schedule or change the bands under **Alert Setup**.

| Control | What it changes |
| --- | --- |
| **Live maps → Live band** | **All bands** combines WSPR reports. Live propagation paths use the highest supported HF band on each route. The 6 m option supports observations only. |
| **Prediction maps → Prediction band** | **Reliability**, **Signal strength**, **24 h forecast** and **Predicted vs observed** show one band at a time. Predicted vs observed uses the last 30 minutes of WSPR reports on that band. The 60 m option has predictions only. |
| **Follow K4** on either page | Uses the band on VFO A. Tap a band in meters to hold the display on that band instead. |

**To rotate only the bands you use**, select **Rotate bands** on the relevant band page. Tap **Clear**, then check at least two bands, or start with **Select all** and uncheck unwanted bands such as 160 m. Tap **Done**. For just one band, tap **Single band** and choose its value in meters. To finish, tap **Done** on the maps page, **Done** on Idle displays, then **Save**.

**Rotate** at the top of the maps page changes maps. **Rotate bands** changes frequency. You can keep one map with **Fixed** and still rotate its bands.

Each display makes one list in increasing frequency order, starting with the lowest frequency you selected. WorldView finishes all applicable maps on a band in the order you chose before moving up. At the highest band, it starts over. The live and prediction checklists determine which maps belong on each band. **Skip missing data** can skip a map or an entire band with no usable data.

For example, choose WSPR and Reliability. Check 80, 40 and 6 m for live maps and 80, 60 and 40 m for predictions.

| Band | What appears, in order |
| --- | --- |
| 80 m | WSPR, then Reliability |
| 60 m | Reliability only |
| 40 m | WSPR, then Reliability |
| 6 m | WSPR only, then the cycle returns to 80 m |

In rotation, 60 m has no WSPR comparison, and 6 m has only WSPR observations and openings. **Best band** compares multiple bands, so it appears once per complete cycle. If **Live band** is set to **All bands**, the live maps continue to show all reports alongside each rotating prediction band.

**Best band** and the 24-hour path chart normally compare all ten modeled HF bands. Under **Prediction band → Rotate bands**, check the option below the band list to limit both to your checked bands on this display. This also limits the chart’s **Top bands** and the band button that steps through its rows. The interactive **Conditions** page keeps its own manual band controls.

When upgrading, a previous **All bands** selection stays on live maps. The prediction selector now explicitly shows **20 m** for that setting. An existing rotation keeps its previous nine bands until you edit the list.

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
