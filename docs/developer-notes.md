# Developer notes

See the [README](../README.md) for installation and the [operating guide](operating-guide.md) for controls. The [installer ZIP](../dist/K4-WSPR-SystemRescue.zip) and [SHA-256 checksum](../dist/K4-WSPR-SystemRescue.zip.sha256) are in `dist/`.

## Build and package

The commands below produce `build/K4-WSPR-WorldView-dev.zip` for local shell installation. For a signed release, set the version in `wspr_update.py` and replace the final command with `python3 package.py --sign`. This also produces `build/K4-WSPR-Install.zip` for the front USB updater. The signing key stays outside the project.

Run `python3 -B rescue/build.py` after signing to create the SystemRescue ZIP and checksum in `dist/`. The builder checks the signed ZIP and the shared Fn host from the adjacent K4-FT8 checkout.

Run the commands in WSL from the repository root. The build uses the adjacent `K4 Firmware/K4-FT8` sources and runtime cache, K4-WSJT-X, K4-DXCluster offscreen backend, QEMU and `/var/tmp/k4-ft8-sdk`. The decoder uses the default WSJT-X Fano path without optional Fortran OSD and pins the Debian FFTW runtime by checksum.

```sh
python3 transport.py
python3 decoder.py
python3 integration.py
FULL_WSPR=1 python3 -m unittest -v test_station
python3 build_hf.py
python3 build.py
python3 package.py
```

The live Qt panels are in `live.h` and `spotmap.h`. `panel.h` is an isolated bench fixture. The screen test uses offscreen Qt with synthetic reports. The full station test sends a timed waveform to an in-memory radio only. The integration test supplies 5,650 synthetic K4 audio packets, runs the target decoder, and stops at the outbound queues.

Supported messages are standard type 1. Compound and hashed calls, nonstandard grids, 60 m, a configurable grayline duration and fully automatic ATU handling are outside this build. Power choices map 20 to 50 dBm to K4 PC settings from 0.1 to 100 W. Measure actual RF output separately. Test the target's meter, timeouts, power control and return to receive before unattended use.

## WSJT-X reference

The [WSJT-X user guide, WSPR Mode](https://wsjt.sourceforge.io/wsjtx-main_en.html) and the adjacent K4-WSJT-X source tree describe the operating conventions used here.

| Reference | Behavior | K4 implementation |
|---|---|---|
| `doc/user_guide/en/images/WSPR_2.png` and `widgets/mainwindow.cpp` | UTC, dB, DT, Freq, Drift, Call, Grid, dBm, km or mi | Decoder rows in that order with km |
| `widgets/mainwindow.cpp` WSPR transmit dispatch | Tx frequency denotes the center of the four tones | Encoder uses center frequency |
| `doc/user_guide/en/wspr.adoc` | Monitor starts two-minute receive periods. Enable Tx and Tx Pct control randomized transmit periods. Band Hopping opens scheduling through Schedule. | Implemented in the station controller |
| `widgets/mainwindow.ui` and WSPR screen | Stop, Monitor, Erase, Enable Tx, Halt Tx, Tune, Tx Next, Upload spots, Tx power, dial frequency and period status | Operating and Setup pages |
| `doc/user_guide/en/images/WSPR_1a.png` | Wide Graph waterfall | Live FFT display |

## Station and display services

Both native plug-ins use the same local station socket and map component. The map shows up to 500 recent local spots and 500 retrieved reports within the last day. Opening either page does not cause another upload.

WorldView runs a separate low priority service. It reads WSPR via poll only, retaining the last observation snapshot. Storage under `/var/local/k4-world` includes settings, current feeds, up to 30,000 regional reports for 24 hours, and seven days of band and propagation summaries. The map samples up to 2,500 regional records across available intervals.

## HF model inputs and limitations

WorldView runs the [ITU-R Study Group 3 reference implementation](https://github.com/ITU-R-Study-Group-3/ITU-R-HF/tree/82017594a1c6cacfaa7e86954c4ae7b3a5825a3d) for P.533 with P.372 noise locally. The signed installer includes checksums for the monthly ITU files. At service startup and each UTC month change, WorldView keeps only the current and following month in `/var/local/k4-world/hf` (about 22 MiB). It deletes expired ITU tables and downloads only missing or damaged files from the pinned ITU repository. A failed download leaves usable months intact. WorldView checks local file metadata every 12 hours. If a needed file is missing or damaged it tries to fetch just that file. It checks again after 3 hours if the current month is unavailable, or 12 hours if only the following month is missing. It waits to start a transfer during WSPR transmission, calibration and decode windows. Downloads run one file at a time and stop at the first failure. A complete cache produces no scheduled ITU network requests. A forecast crossing into an unavailable month has blank hours for that month. An offline K4 can calculate predictions for any saved month that also has an R12 input.

With Solar data on, WorldView checks the [NOAA monthly solar-cycle prediction](https://services.swpc.noaa.gov/json/solar-cycle/predicted-solar-cycle.json) daily. It converts the modern smoothed SSN to original R12 by multiplying by 0.6 per [ITU-R P.371-9](https://www.itu.int/rec/R-REC-P.371/en), rounded into 1–311. Automatic mode uses a saved forecast for the requested year and month. The map labels the input **Cached R12** after 48 hours since download or when Solar data is off. You can also set R12 manually. A manual R12 still requires the ITU files for the chosen month. The optional live overlay shows current absorption, aurora and local F2 coverage when available. These observations leave the statistical percentages unchanged. Future hours use statistical predictions only.

Planning frequencies in MHz are 1.84, 3.57, 5.36, 7.10, 10.12, 14.10, 18.10, 21.10, 24.93 and 28.20. These samples are for modeling only. The SNR-only assumptions are SSB +10 dB in 2400 Hz, CW +3 dB in 500 Hz, FT8 −21 dB and WSPR −30 dB in 2500 Hz. The last two are approximations using the [WSJT-X reference bandwidth](https://wsjt.sourceforge.io/wsjtx-main_en.html). They do not simulate decoders or multipath tolerance. Predictions describe typical monthly conditions. They cannot tell you whether a particular QSO will succeed.

A single low-priority worker shares cached results between displays. A 10° preview refines through 6° to 2° while selected. On HDMI all five prediction layers use the actual display size and interpolate directly from the model grid. A tapped point uses its own coordinates. Background work pauses for WSPR transmission, calibration and around decode boundaries. Fast rotation can show previews. Missing model inputs are reported separately.

The model uses resonant horizontal half-wave dipoles aimed broadside along the path. TX height defaults to 35 ft and RX stays at 35 ft. The elevation pattern combines free-space broadside gain with horizontal reflection from average ground (relative permittivity 13, conductivity 5 mS/m). It omits feedline loss, terrain and actual station orientation. The **Both paths** option uses the more reliable route at each sample. The estimated lowest usable frequency is the first 0.1 MHz sample from 1.6 to 30 MHz to reach the SNR threshold.

## Live F2 estimates

The directional estimate samples KC2G MUF and foF2 contours at path midpoints on 24 bearings in 250 km increments. A spherical uniform virtual layer is fitted at each midpoint using the [secant law](https://www.waves.utoronto.ca/prof/svhum/ece422/notes/20c-ionosphere.pdf). The nearest contour must be within 15 degrees. Sparse contours, absorption, antenna pattern, sporadic E and multiple hops limit accuracy. This estimate cannot establish actual reception. No grid is sent for the ionospheric calculation. Map selection never retunes the radio.

The WorldView F2 estimate samples [KC2G](https://prop.kc2g.com/) foF2 and MUF(3000) contours along the short great-circle route from the configured grid to representative points in the bundled country data. The minimum number of equal hops keeps each hop within 3,000 km, up to seven hops. Each midpoint uses a spherical equivalent-height estimate. The lowest hop MUF limits the route. Missing or inconsistent midpoints exclude the route. The display selects a representative supported route per 10-degree bearing sector. All bands uses the highest supported HF WSPR frequency per route. Tap the endpoint for the destination, estimated path MUF, hop count and reason for the color.

Green indicates frequency at or below 85% of modeled MUF. Amber indicates less margin or a predominantly sunlit path below 8 MHz. Red flags [D-region absorption](https://www.swpc.noaa.gov/products/d-region-absorption-predictions-d-rap) at the operating frequency, an [auroral oval](https://www.swpc.noaa.gov/products/aurora-30-minute-forecast) sample of at least 30%, or a high-latitude route during Kp 5 or higher. Weather flags use available current observations. Gold greyline paths point toward twilight destinations. The thresholds are display heuristics. A blank area can mean incomplete data or sampling. This is a short-path ionospheric screening model. It does not estimate signal strength, noise, antenna performance, ground reflection loss, contact probability, sporadic E or long-path propagation. Station reports provide independent evidence of openings.

## Map and time-zone credits

Land geometry comes from [Natural Earth 1:110m land](https://www.naturalearthdata.com/downloads/110m-physical-vectors/110m-land/). Country names and boundaries use [Natural Earth](https://www.naturalearthdata.com/).

The offline lookup in [clockdata.py](../clockdata.py) uses [tzfpy](https://pypi.org/project/tzfpy/) and [timezone-boundary-builder](https://github.com/evansiroky/timezone-boundary-builder) with © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). The derived boundary database is available under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). [IANA time-zone data](https://www.iana.org/time-zones) 2026f supplies UTC offsets for 2020–2100. Regenerate with [make_clock.py](../make_clock.py) and updated data packages when local rules change.

WorldView uses NASA Earth Observatory [Blue Marble Next Generation with topography and bathymetry](https://science.nasa.gov/earth/earth-observatory/blue-marble-next-generation/base-topography-bathymetry/) (August 2004) and [Black Marble](https://science.nasa.gov/earth/earth-observatory/earth-at-night/maps/) (2016, NASA Earth Observatory and NOAA/NASA Suomi NPP). Both JPEGs ship with the application. Lighting follows UTC using an approximate solar declination. The historical imagery is a geographic background. Longitude wraps in either direction while panning.

Individual MUF readings come from [KC2G and contributing ionosonde networks](https://prop.kc2g.com/acknowledgments/). Readings over an hour old are excluded.
