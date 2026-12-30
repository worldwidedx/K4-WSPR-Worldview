# WSPR and WorldView operating guide

[Install and get started](../README.md) · [Band hopping](#band-hopping) · [Live maps](#live-maps) · [Forecasts](#worldview-hf-planning) · [Alerts](#opening-alerts) · [Displays](#idle-displays) · [Map controls](#map-controls) · [Dormant mode](#dormant-mode)

## WSPR

Tap **Fn → WSPR**. Before changing Setup, tap **Halt Tx** if shown, then **Stop Monitor**. **Back** leaves the session running. See [Transmit a beacon](../README.md#transmit-a-beacon) before enabling transmission or using **Tune**.

### Band hopping

1. In **Setup**, check **Band Hopping** and tap **Schedule**.
2. Choose bands for **Sunrise**, **Day**, **Sunset** and **Night**. Sunrise and sunset each last an hour. Leaving a period empty pauses decoding during that period.
3. Check **RX only** for any band you want to exclude from automatic transmission. The schedule does not operate your antenna tuner. Check the antenna system and calibrate each band you plan to transmit on.
4. Tap **Done → Save**, then **Monitor**. Use **Enable Tx** only when you’re ready to transmit.

With **Balanced TX** on, receive periods favor coordinated UTC bands. WSPR gives transmit priority to calibrated bands you haven’t used yet, then to the band you used least recently. At 20%, automatic transmissions are four to six eligible periods apart. Turn **Balanced TX** off for WSJT-X-style two-hour scheduling.

### Adjusting a beacon

Tap the power value to choose the requested output and the power encoded in the beacon. The K4 locks this control while transmitting. The selected value is a request. Use an external meter to measure actual output.

Hold a finger still on the waterfall for half a second or right-click to place the red transmit marker. Tap **−** or **+** for 1 Hz steps, hold to repeat, or tap the frequency to enter a value from 1400 to 1600 Hz. The default is 1500 Hz. **Next** means the change applies to a later beacon. Adjustments on the operating screen save immediately.

### Reports and privacy

- **Erase** clears the visible decode list. Stored receptions remain available.
- **Fetch TX reports** queries [WSPR Live](https://wspr.live/) with your callsign. Results match your call and four-character grid. Two radios using the same identity can appear together.
- **Upload to WSPRnet** and **Upload to PSK Reporter** publish station details and received spots independently. WSPRnet’s **ok** count records confirmed additions. PSK Reporter’s **sent** count records messages sent without confirming delivery.
- **Regional WSPR** in WorldView Setup sends 25 nearby four-character grid cells to WSPR Live every five minutes. It keeps checking even with both displays on the normal K4 screen. Turn it off to stop those downloads and regional alerts.

## Live maps

Open **Fn** and hold **WSPR** for WorldView. Tap **QTH** to center your station. Tap an empty location to see the grid, distance and bearings for both paths. Tap a marker to see station details. **Previous** and **Next** let you browse overlapping reports. Locations use grid centers.

The large clock is UTC. The smaller clock and date use the center of the WorldView station grid, falling back to the WSPR grid. Use six characters near a time-zone boundary. Without a usable grid, local time shows dashes. Changing the display clock does not affect WSPR timing, the system clock or UTC forecast periods.

| View | What to look for |
| --- | --- |
| **Conditions** | Tap an ionosonde reading for its time and site. On the band strip, green indicates many favorable directions, yellow indicates some, orange indicates none and gray indicates insufficient coverage or an unsupported band. |
| **WSPR** | Filter by direction, band and time. **Heatmap** shows density. **Replay** follows the paths and grayline through the selected period. Tap **Live** to return to the present. |
| **Regional WSPR** | RX means a nearby station heard a distant transmitter. TX means a nearby transmitter was heard elsewhere. Purple endpoints mark public reports. |
| **Solar** | Check solar flux, geomagnetic activity, X-rays, aurora and absorption. Check timestamps when the K4 has been offline. |
| **Activity** | See up to 24 hours of activity since your last visit. Tap a farthest report to locate it or **Last 30 min** to browse recent receptions. |

On the live propagation paths map, tap an endpoint for the estimated MUF, hop count and explanation. Green suggests a favorable path and amber suggests less margin. Red flags possible absorption or auroral interference. Gold marks paths toward twilight. A blank area may mean missing data.

## WorldView HF planning

Hold **Fn → WSPR** to open WorldView. Select **Conditions → Prediction maps**. Choose a map, then a band. Select **Choose map** to change layers or **Conditions** to return to live MUF. Tap a station or empty location and choose **Predict** for the route and hourly comparison. The station grid in Setup determines the origin. No contacts, log file or external monitor are required.

| Map | What you can read |
| --- | --- |
| Reliability | Estimated percentage of days in the month when the path meets the mode’s signal-to-noise requirement at the selected UTC hour. Transparent below 10%. Grey represents unavailable samples. |
| Signal strength | SNR margin by default. Zero dB is the mode threshold. Select SNR or received power in dBm in Propagation setup. |
| Best band | Colors represent meters. The best band meets the SNR threshold and has the highest reliability, with margin breaking ties. Unshaded areas have no qualifying band. |
| 24 h forecast | Step an hour in either direction, return to Now, or Play the next 24 hourly slots. The terminator and local time follow the selected slot. |
| Predicted vs observed | The reliability map with recent WSPR paths. Teal shows local reception, gold shows reports of your beacons, white shows regional reports. Rings mark endpoints below 25% predicted reliability. A quiet region may lack reporting stations. |

### Compare bands for one destination

Tap **Predict** to see the short or long path, bearings, distances and hourly reliability by band. Tap **UTC** in the upper left of the chart to switch to local time at your station, then **Local** to switch back. If the time zone is unknown, the chart stays in UTC.

Tap the band button to cycle through rows. The peak window starts at the highest hourly reliability and continues while the following hours stay within five percentage points. The WSPR count always covers the last 30 minutes within 300 km of the destination, even when you select a future hour.

### Match the forecast to your station

Open **Setup → Propagation**, tap a field, choose a value and tap **Done → Save**. Defaults are 100 W, SSB, short path, residential noise and automatic solar activity. **Follow K4** reads the configured power. Forecast settings leave your actual power, mode and transmit schedule unchanged.

If a forecast is blank, check the station grid and connect the K4 to the internet for its monthly data. Enable **Solar data** for automatic solar activity or enter R12 manually. Forecasts work offline once both the monthly files and solar input are available.

## Opening alerts

**Alerts → Alert Setup** lets you choose stations you hear, stations hearing you, regional WSPR, predicted F2 openings and solar X-rays at M1 or higher. Select bands for WSPR and F2, and remote regions for WSPR. Unknown region covers grids shown by compass bearing. Tap **Save** to return to the inbox. From **Setup → Opening alerts**, tap **Done** and then **Save**. Disabling alerts keeps your choices and history. These filters leave the map and radio settings unchanged.

**Regional alerts** require Regional WSPR data. Pick 2, 3, 5 or 10 distinct transmitter/receiver pairs in 30 minutes. Repeated reports from one pair count once. By default, returns to the same regional opening before two hours of silence update the original alert and preserve its read status. Select no extra delay or 1, 2, 4, 8 or 24 hours. Predicted F2 and solar X-ray alerts require Solar data. New setups start with personal RX, TX and X-rays selected and the master switch off.

**Alerts → Alert Setup → P.533 alerts** adds predicted openings, best windows, confirmed openings and unexpected activity. Choose bands, regions, reliability, advance notice and any WSPR sources needed, then save. The gold line shows the sample route. Observations may come from elsewhere in the same region.

- **Alerts** opens on **Unread** when new alerts are waiting, otherwise on **Active**. Active includes current openings, fading paths, predictions and solar alerts. **Unread** includes all unreviewed alerts, even after an opening ends. Opening an alert or tapping **Mark all read** removes it from Unread and keeps it in Active or History. Alerts arriving after the tap stay unread.
- **History** lists inactive alerts. **Clear History** shows how many entries will be removed across all pages, including how many are unread. **Cancel** keeps them. **Delete inactive alerts** permanently removes those alerts and their saved details. Active alerts, WSPR reports and settings stay on the K4. If the history changes during confirmation, review the updated list before retrying.

**Opening Detail** fits the reported paths and QTH. Shading marks the reported area. Teal paths show reception and gold paths show transmission relative to your station or the regional endpoints. Gray paths are other same-band activity from the detection window. Tap Show all to widen the view, Stations to inspect supporting reports, or Propagation for the saved model when available. Back returns to the alert list and preserves the original map. Alerts never retune or transmit.

**Active** means evidence within 30 minutes. **Fading** means no evidence in the last 15 minutes or a drop of at least half compared with the preceding 15 minutes. **Historical** means the trigger has ended. **Predicted** indicates a modeled opening. Read historical entries expire seven days after the last observation.

## Idle displays

On the front panel, open **Fn**, hold **WSPR** and tap **Setup → Display options**. Choose a view independently for **Main K4 display** and **External monitor**. The same view can run on both screens.

- **K4 default** keeps that screen on the normal radio display. The previous delay stays saved.
- **WSPR grid** shows the same latest 100 received decodes as the WSPR app. Scroll with the mouse wheel. Start monitoring on the front panel for new decodes. Erase in WSPR clears both tables.
- **WorldView** shows a map with its own layout, bands and timing.

When you select **WorldView**, choose **Regular map** or **Full map** separately for each display. Regular map keeps the clocks, status and controls visible. Full map expands the map and keeps Alerts and Exit full available. This also applies to the HDMI Always setting. Switching layouts while viewing the map leaves your saved preference intact. Opening WorldView manually from Fn uses the regular layout.

Select an app to enable its delay in minutes. The front panel defaults to five minutes if there was no previous timer. HDMI also offers **Always** for continuous use. Each timer tracks input on its own display. Tap a timed grid or use **K4** on a timed map to return to the radio.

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

**Rotate** at the top of the maps page changes maps. **Rotate bands** changes the band shown on the map. You can keep one map with **Fixed** and still rotate its bands.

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

## Dormant mode

Each app has its own **Dormant mode** control in **Setup**. Both default to On. The note at the bottom of Setup explains what will keep that app awake. Tap **Save**, then return to the radio. Reopen the app from Fn to wake it. Your saved settings, reports and alert history are retained.

* **WSPR** sleeps when closed with **Fetch TX reports** off and the radio session stopped. Closing the panel during monitoring, transmission, tuning or calibration leaves that operation running. WSPRnet and PSK Reporter uploads can finish. The station safety watchdog remains active.
* **WorldView** sleeps when closed with **Solar data**, **Regional WSPR** and **Opening alerts** off and both displays set to **K4 default** in **Display options**. A scheduled WSPR grid or WorldView map keeps the display service awake. While asleep, WorldView pauses station polling, alert checks, Follow K4 queries, prediction work and ITU file maintenance. Work already in progress can finish.

Turn **Dormant mode** off in either app to keep that service awake even when all its background features are off. Changing this option leaves your feed, alert and display selections intact.
