# K4 WSPR and K4 WorldView

Run both apps directly on your Elecraft K4 without a PC. **WSPR** receives and transmits weak-signal beacons. **WorldView** maps the stations you heard and those that heard you so you can compare actual reports with predicted HF openings.

WorldView shows expected signal strength, path reliability and the best band to reach a destination over the next 24 hours. The K4 calculates forecasts using the **ITU-R P.533** propagation model and **ITU-R P.372** radio noise model. For current conditions, WorldView shows **KC2G** maximum usable frequency (MUF) estimates and NOAA’s **D-RAP** absorption and **OVATION** aurora maps.

[Install](#install-with-systemrescue) · [Receive](#receive-your-first-beacons) · [Transmit](#transmit-a-beacon) · [Use WorldView](#explore-worldview) · [Update](#update-from-usb) · [Uninstall](#uninstall) · [Screenshots](#screenshots)

## Install with SystemRescue

One installation adds both apps to a single **Fn** button. You’ll need one free Fn slot, a USB keyboard, a monitor that shows the K4 boot menu and a writable SystemRescue USB stick. You only need SystemRescue for the first install.

### Prepare the USB stick

1. Reuse your [K4 MIDI and Keyboard Mapper](https://github.com/worldwidedx/K4-MIDI-Keyboard-Mapper#1-make-the-bootable-installer-usb) stick or [download SystemRescue for amd64](https://www.system-rescue.org/Download/) and follow the [USB instructions](https://www.system-rescue.org/Installing-SystemRescue-on-a-USB-memory-stick/). In Rufus, choose **ISO Image mode**. **Making a new boot stick erases the selected drive.**
2. Download [**K4-WSPR-SystemRescue.zip**](dist/K4-WSPR-SystemRescue.zip) using **Download raw file** on GitHub.
3. Extract the outer ZIP to the top level of the stick. Open the **K4-WSPR** folder and look for `Install-K4-WSPR` and `K4-WSPR-Install.zip`. **Leave the inner ZIP unopened.** Eject the stick.

### Install on the K4

1. Shut down the K4 normally. Connect the keyboard, monitor and USB stick. Power on, boot from the stick and choose **Boot SystemRescue using default options**.
2. At the prompt, enter this command.

   ```sh
   bash /run/archiso/bootmnt/K4-WSPR/Install-K4-WSPR
   ```

3. Type the path shown for the K4’s internal **ext4** system partition. Check the displayed K4 name and partition. If unsure, press **Ctrl+C** to cancel. Otherwise type the full `INSTALL` confirmation exactly as shown.
4. Wait for the message that the disk is unmounted. Press **Enter** and boot from the K4’s internal drive.

Open **Fn** and **tap WSPR** to receive or transmit beacons. **Hold WSPR** to open WorldView.

## Receive your first beacons

1. Tap **Fn → WSPR → Setup**. Enter your standard **Callsign** and four- or six-character Maidenhead **Grid**. Tap **Select band**, choose a band and leave **Band Hopping** off.
2. Tap **Remote Password**. If the screen says **Using FT8 login**, you can keep that login. Otherwise enter your existing K4 Globe password and tap **Save Password**. Tap **Back → Save** to save your station settings.
3. Tap **Monitor**. The K4 tunes VFO A to the WSPR frequency in DATA A. Wait for a complete two-minute receive period before looking for decoded calls.
4. Tap **Map** to see stations you heard. Tap a station for its grid, distance and bearing. Tap **Back** to return to WSPR and **Stop Monitor** to end reception.

To see who heard you, turn on **Fetch TX reports** in Setup. This sends your callsign to [WSPR Live](https://wspr.live/). The separate **WSPRnet** and **PSK Reporter** upload options publish your station details and reception reports.

## Transmit a beacon

**Back leaves monitoring and armed transmission running.** Tap **Halt Tx** to stop transmitting and keep listening. Tap **Stop Monitor** to end the session.

1. Stop monitoring. Check your antenna or load and amplifier settings. **K4 TEST can switch an external amplifier relay. Tune sends a three-second RF carrier at the selected power.**
2. In **Setup**, choose **Power** and **Tx Pct**, then **Save**. Power sets both the requested K4 output and the value sent in the beacon.
3. Tap **TX Calibration** on the WSPR screen. Select the band and tap **Calibrate in K4 TEST**. Repeat for each transmit band. Practice simulation cannot enable transmission.
4. Check that the K4 clock is synchronized to UTC. Return to WSPR, tap **Monitor**, then **Enable Tx**. WSPR schedules beacons according to **Tx Pct**. Tap **Tx Next** to request the next eligible period.

## Explore WorldView

Open **Fn** and hold **WSPR**. WorldView uses your WSPR grid unless you choose another **Station grid** in **Setup**. Changing map bands and forecast settings leaves the radio tuned where it is.

- **Plan a contact.** Make sure **Solar data** is on in **Setup**. With the K4 online, open **Conditions → Prediction maps → Best band**. Tap a destination and choose **Predict** to compare bands by hour. Tap **UTC** to switch to local time. Forecasts describe typical conditions for the month.
- **Compare with reception.** Tap **Choose map → Predicted vs observed**. Teal paths show stations you heard, gold shows who heard you and white shows regional reports when enabled.
- **Watch for openings.** On the front panel, open **Alerts → Alert Setup**, enable alerts, choose sources and bands, then tap **Save**.
- **Use an external monitor.** On the front panel, open **Setup → Display options → External monitor**. Select **WorldView** and set the delay to **Always** for a continuous display. Open **Maps & rotation**, choose a map, tap **Done** twice, then **Save**.

The [operating guide](docs/operating-guide.md) covers band hopping, alerts, map colors, touch and mouse controls, and independent map rotation on both displays.

## Update from USB

When a new version is available, update both apps from the K4 front panel.

1. Extract the new [SystemRescue package](dist/K4-WSPR-SystemRescue.zip) on your computer. Copy only **K4-WSPR-Install.zip** from the **K4-WSPR** folder to the top level of a single-volume **FAT32** USB drive. Leave it zipped.
2. Save your settings and stop any calibration. In WSPR, tap **Halt Tx** and **Stop Monitor** if shown. Leave the K4 in receive.
3. With the K4 running normally, insert the drive in the **front USB port**. In either app, tap **Setup → Upgrade from USB**. Compare the versions and tap **Install Upgrade**.
4. Leave the drive connected until the front display restarts. Remove the drive and restart the K4 normally to reload both displays.

## Uninstall

Stop calibration, transmission and monitoring. With the K4 in receive, open either app on the front panel and tap **Setup → Uninstall → Uninstall Both Apps**. Wait for the front display to restart, then restart the K4 normally.

Other apps and the shared Fn row stay in place. Both updates and removal preserve your settings, saved logins, calibration, reports and alert history.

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

## WSJT-X reference

WSPR follows the WSPR Mode section of the [WSJT-X User Guide](https://wsjt.sourceforge.io/wsjtx-main_en.html) for two-minute periods, transmit percentage and band hopping. The K4 adds a map of received beacons and reports from stations that heard you.

See the [developer notes](docs/developer-notes.md) for build instructions, model assumptions and data credits.
