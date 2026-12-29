**20:59 → 21:00** · A 24-second software rendering using the clock’s C++ animation code.

Linux setup after cloning — run `chmod +x deploy.sh tools/test-deploy.sh` once in the project directory.



https://github.com/user-attachments/assets/ad25279e-2de2-401a-99f7-69cb9bb45ae7

# SegmentCrew · beta

A crew of tiny workers climbs ladders, passes glowing bars between them and rebuilds the clock every minute. Runs on the 4 MB ESP32-2432S028 / HW-458 dual-USB Cheap Yellow Display with an ILI9341-compatible panel. Uses Sydney time with daylight saving.

## Getting started

1. Follow [Linux build](#linux-build) and [USB and first flash](#usb-and-first-flash). On macOS, use [macOS build and USB upload](#macos-build-and-usb-upload) instead of the Linux commands. Back up the board before replacing its firmware.
2. Use [phone setup](#add-wi-fi-from-a-phone) or the optional private JSON file. A 2.4 GHz network with NTP access is required for initial time sync.
3. For later uploads, pair the board with deploy.sh as described below.

Beta limitations include panel variations, occasional worker overlap and experimental BLE provisioning. The original code is [MIT licensed](LICENSE). See [third-party notices](THIRD_PARTY.md).

## Add Wi-Fi from a phone

Install the Bluetooth-capable crew firmware once per CYD by USB. After that, adding or changing a network needs only the clock and a phone.

1. Install Espressif’s **ESP BLE Provisioning** app for [Android](https://play.google.com/store/apps/details?id=com.espressif.provble) or [iPhone](https://apps.apple.com/au/app/esp-ble-provisioning/id1473590141). Enable Bluetooth and allow camera and nearby-device access when prompted.
2. With the clock powered and running, hold **BOOT** for two seconds and release when prompted. Avoid holding BOOT during power-up or RESET. The clock restarts into a dedicated three-minute setup session.
3. Scan the screen QR inside the app. It contains a fresh session secret. Keep it private. The device advertises as PROV_ followed by six hexadecimal characters.
4. Choose an available 2.4 GHz network and enter its password in the app. Wait for **Wi-Fi saved** and automatic restart. A successful Wi-Fi connection is required to save the profile. The clock then gets time from NTP as usual.
5. Repeat for another network or another clock. Press BOOT briefly on the QR screen to cancel. On failure or timeout the clock returns to normal operation. To retry, start again with a fresh QR code.

Normal clock mode does not advertise Bluetooth. Setup uses Espressif Security 1 with a random proof of possession. The eight most recently verified phone profiles are stored in local ESP32 NVS, newest first. Adding a ninth replaces the oldest phone profile. Reusing an SSID updates its password. Phone entries take priority over matching JSON entries. The clocks do not share profiles. A normal USB update preserves NVS. Treat the device and flash dumps as private because this project does not enable flash encryption.

The Bluetooth build uses crew_partitions.csv to combine the two original app slots for a larger USB-installed application. NVS and filesystem offsets are unchanged. No OTA update slot is available. Use the full upload command in deploy.sh when moving between firmware layouts.

## One-command deployment on Linux

Connect your paired CYD with a USB data cable and close any serial monitor. Run as your regular Linux user.

```sh
cd SegmentCrew
./deploy.sh
```

The script uses the existing .venv and .pio-core, builds the default firmware in platformio.ini and uploads it to the verified USB port. Uploading replaces the running firmware. Leave the cable connected until the script reports completion. If the port needs access, enter your Linux sudo password at the terminal prompt. Only setfacl runs with elevated privileges. Access expires on unplug. No manual activation or port number is needed.

- `./deploy.sh --check` checks access and reads the paired ESP32 identity. This resets the board without flashing.
- `./deploy.sh --build-only` builds without a board.
- `tools/test-deploy.sh` exercises simulated devices and failure paths.

The script accepts one matching 1A86:7523 adapter and checks the ESP32 MAC against private/cyd.mac before upload. If several adapters match, disconnect the others. A missing or changed device stops deployment. Both authorized CYDs are paired on Linux, one MAC per line. On a fresh installation, complete the Linux setup and first-flash identification below, then save each verified MAC as one colon-separated line in private/cyd.mac. Never pair solely by USB adapter type.

## Live crew display

The top row shows white 24-hour Sydney time and date in `hh:mm:ss` and `dd/mm/yyyy` format, including during animations. Large digits use white segments with a green outline and a matching blinking colon. The 28 pieces use the [reference layout](docs/display-reference.svg). One Arduino task owns the display and reuses a single strip buffer for the header and crew. No full frame buffer, SD card or touch setup is needed.

Workers enter in staggered groups from second 50, or as early as second 47 for six or more workers. The scheduler compares arrival times from both sides, prioritizes early pickups and penalizes close crossings. Random preferences keep the paths varied. Each changed segment position has a worker. The scheduler pairs nearby removals and additions across all four digits. Nearby pairs use adjacent ladders, climb to a shared rung height and pass the bar horizontally three seconds before the minute. Longer transfers and pairs without ladder clearance meet on the floor. Unpaired additions arrive with stock. Surplus removals come down after the minute changes and hand their bars to a dedicated driver, who collects them on one shared wheeled cart, stacks them on the flatbed and rolls the load out. The workers then leave empty-handed. The target mask takes effect at second 00. At second 02 workers start leaving through the nearest edge, closest first. They walk at the same speed, 600 ms apart on each side. When both sides are in use the right queue starts 300 ms later. The animation ends when the last worker clears the screen.

The clock computes the next local face from the next UTC minute, so daylight-saving transitions follow the configured zone. A clock correction outside the active window discards the old plan. Rendering reuses a 320×32 strip (20,480 bytes of pixel data), with static time updates if allocation fails. The entrance planner reduces crowding in three lanes. Workers can still briefly overlap at ladders and during transfers.

Use `pio run -t upload --upload-port "$PORT"` after completing USB identification and backup below. Watch at least one change, checking both the small readout and the final large digits. For a transfer, watch a minute ending in 2 change to 3. For a removal only, watch 8 change to 9. The serial log reports workers, reuse, incoming, surplus and ladder pass counts, then rendered frames and elapsed milliseconds.

## Simulation

Two rehearsal environments loop a fixed transition with a freshly seeded plan every cycle, so the busiest choreography can be watched on demand. The serial log prints `Segment Crew SIM workers=...` for each new plan, and real time is not needed for the animation itself.

- **`sim_ili9341`** — **23:59 → 00:00**, the largest crew: eleven workers with ladder passes (no surplus). The header flips between 23:59 31/12/2026 and 00:00 01/01/2027.
- **`sim_surplus_ili9341`** — **00:00 → 00:01**, the largest surplus: changing 0 to 1 removes four segments with no additions, so four workers hand their bars to the shared cart driver, who collects all four stops and rolls the load out.

```sh
pio run -e sim_surplus_ili9341 -t upload --upload-port "$PORT"
pio device monitor --port "$PORT" --baud 115200
```

On macOS, use `upload_speed = 115200` as described above. Reflash `crew_ili9341` to return to the normal clock; NVS Wi-Fi profiles and `clock.local.json` settings are unaffected.

## Linux build

From the project root with Python 3, venv support and g++ installed, create the environment once. 

```sh
python3 -m venv .venv
source .venv/bin/activate
python -m pip install platformio==6.2.0
export PLATFORMIO_CORE_DIR="$PWD/.pio-core"
pio run
pio test -e native
pio run -e cyd_ili9341
pio run -e diagnostic_ili
pio run -e cyd2usb_st7789
```

Repeat activation and export in new shells. On Debian without ensurepip, install the distribution's python3-venv package or create the venv with --without-pip and run the PyPA get-pip.py bootstrap using .venv/bin/python. PlatformIO downloads the pinned dependencies on first use. For a clean rebuild run `pio run -t clean && pio run`. For a cold, offline-credentials build, copy only platformio.ini, crew_partitions.csv, src/, test/, include/*.hpp, include/Panel.h and tools/wifi_config.py into a fresh directory preserving paths. Repeat setup there with a fresh core directory and internet access.

## macOS build and USB upload

`deploy.sh` is Linux-specific (`/dev/ttyUSB*`, GNU stat, setfacl). On macOS, create the same Python environment but run PlatformIO directly. Everything else in this document (Wi-Fi list, phone setup, first-flash identification) applies unchanged.

```sh
python3 -m venv .venv
.venv/bin/python -m pip install platformio==6.2.0
export PLATFORMIO_CORE_DIR="$PWD/.pio-core"
.venv/bin/pio run
```

Connect one CYD with a USB data cable. Find the CH340 port (VID:PID 1a86:7523), which appears as `/dev/cu.usbserial-*`:

```sh
.venv/bin/python -c "from serial.tools.list_ports import comports; print([p.device for p in comports() if (p.vid, p.pid) == (0x1a86, 0x7523)])"
```

Close serial monitors, then upload the default firmware:

```sh
PORT=/dev/cu.usbserial-120   # the observed port on your Mac
.venv/bin/pio run -t upload --upload-port "$PORT"
```

Use `upload_speed = 115200` in platformio.ini on macOS. Apple's CH340 driver drops received bytes during long transfers, which makes high-speed uploads fragile; 115200 is reliable and takes about 100 seconds for the crew image. If an upload is interrupted and the display goes dark, the board is in download mode or half-flashed — run the same upload again to completion. No erase is needed.

Check the boot log with `pio device monitor --port "$PORT" --baud 115200` (tap RESET for a fresh boot). Look for `Segment Crew ... strip=ready`, a DHCP address and `Time synchronized via NTP`. A Wi-Fi failure with `reason=15` means the network password was rejected.

### Backups and flash reads on macOS

Reading flash is where the driver bug bites. `read_flash` with the stub corrupts data at any baud rate, and the ROM fallback (`--no-stub`) refuses reads at or above `0x200000` on some boards (error 0x109) even on 4 MB parts. Both problems are avoided by using the stub with 256-byte blocks, at the cost of speed (about 10 minutes for 4 MB, MD5-checked by esptool):

```sh
mkdir -p private && umask 077
.venv/bin/python - <<'PY'
import sys
sys.path.insert(0, '.pio-core/packages/tool-esptoolpy')
from esptool.loader import ESPLoader
ESPLoader.FLASH_SECTOR_SIZE = 256
import esptool
sys.argv = ['esptool.py', '--port', '/dev/cu.usbserial-120', '--baud', '115200',
            'read_flash', '0', '0x400000', 'private/backup.bin']
esptool.main()
PY
```

Keep the backup private and restore it only to the original board after confirming identity, as described in [USB and first flash](#usb-and-first-flash).

## Milestone 5 Wi-Fi list

Edit **wifi.local.json** in the project root. For a fresh checkout only, copy wifi.example.json to wifi.local.json and restrict it to your user. Use a JSON array, for example

```json
[
  {"ssid": "Example Home", "password": "replace-me-at-home"},
  {"ssid": "Example Hotspot", "password": "replace-me-away"}
]
```

Save the list and run `./deploy.sh` with one paired clock plugged in. Editing the JSON defaults requires a new upload. For changes without uploading use phone setup above. Both `pio run` and the deployment script use tools/wifi_config.py to generate a private header inside .pio. An absent file or an empty array selects offline mode if no phone profiles are saved. Invalid entries stop the build without printing their contents. Keep the JSON, generated headers, binaries and backups private. Each configured image embeds all credentials.

Use visible 2.4 GHz networks with internet access. With a single entry the clock connects directly. With multiple entries it scans asynchronously and tries visible matches in priority order, phone profiles first and then the JSON list. Each attempt has a 15-second timeout. After exhausting the list or losing a connection, it waits 30 seconds before searching again. The clock stays on a working association, even if a higher-priority network appears. There is no captive portal login or automatic timezone change. It keeps Sydney time everywhere. An empty password denotes an open network.

The upper-right Wi-Fi symbol pulses amber while scanning or joining, turns green after DHCP, flashes white for 1.2 seconds after a successful time update, and turns slate gray when offline or waiting to retry. Green indicates a local connection. The time and date remain dashed until the first successful NTP reply.

## Time zone, NTP and date format

The clock defaults to Sydney time (`AEST-10AEDT,M10.1.0/2,M4.1.0/3`), public NTP servers and `dd/mm/yyyy` dates. To change any of these, copy **clock.example.json** to **clock.local.json** in the project root and edit it. The file is git-ignored.

```json
{
  "timezone": "CET-1CEST,M3.5.0,M10.5.0/3",
  "ntp": "se.pool.ntp.org",
  "dateformat": "iso"
}
```

Common `timezone` examples:

| Region | Example locality | `timezone` value |
| --- | --- | --- |
| Europe | Stockholm | `CET-1CEST,M3.5.0,M10.5.0/3` |
| North America | New York | `EST5EDT,M3.2.0,M11.1.0` |
| South America | São Paulo | `BRT3` |
| Africa | Johannesburg | `SAST-2` |
| Asia | Tokyo | `JST-9` |
| Oceania | Sydney | `AEST-10AEDT,M10.1.0/2,M4.1.0/3` |

These examples use current time-zone rules; daylight-saving rules may need updating if local laws change.

All keys are optional and independent. `timezone` is a [POSIX TZ string](https://www.gnu.org/software/libc/manual/html_node/TZ-Variable.html): the example is Swedish time, CET (UTC+1) with CEST daylight saving from the last Sunday in March to the last Sunday in October. A fixed offset needs no rules, for example `"UTC0"` or `"CET-1"`. `ntp` is a hostname or IP address of your preferred NTP server, used before the built-in fallbacks — a router or NAS that serves NTP works too. `dateformat` is `dmy` (`dd/mm/yyyy`, the default), `mdy` (`mm/dd/yyyy`) or `iso` (`yyyy-mm-dd`). `workerstyle` selects the look of the little workers: `crew` (the default, yellow helmets and orange vests) or `lemmings` (green hair, blue tunics and bare skin, an homage to the classic game). The animation and choreography are identical either way. Invalid entries stop the build. Changing the file requires a new upload; settings apply when the clock next connects and synchronizes, and the serial log prints `Time local` followed by the configured local time and date.

For host tests run `python3 tools/test-wifi.py`, `tools/test-deploy.sh` and `pio test -e native`. To check the periodic sync, monitor at 115200 baud and look for a second time synchronization message about ten minutes after the first.

## USB and first flash

Use one data cable, USB-A to USB-C first, Micro-USB as fallback. Compare `pio device list` and `ls -l /dev/serial/by-id/` before and after plugging in. Confirm the physical CYD and set PORT below to the observed path. Close other serial monitors. Check `id` and `ls -l "$PORT"` for access. With permission a temporary grant is `sudo setfacl -m "u:$USER:rw" "$PORT"` until unplug.

**Uploading replaces the factory firmware.** Save a private backup first. The commands below assume a confirmed 4 MB chip. Stop on any error, unexpected chip or size. Never overwrite an existing backup.

```sh
PORT=/dev/ttyUSB0
ESP=.pio-core/packages/tool-esptoolpy/esptool.py
python "$ESP" --port "$PORT" flash_id
umask 077
mkdir -p private
test ! -e private/factory.bin &&
  python "$ESP" --port "$PORT" --baud 460800 read_flash 0 0x400000 private/factory.bin &&
  python "$ESP" --port "$PORT" --baud 460800 verify_flash 0 private/factory.bin
```

Keep a verified 4194304-byte copy safe. To restore only on the original board, after confirming identity, use `python "$ESP" --port "$PORT" write_flash 0 private/factory.bin`. No full erase is needed.

```sh
pio run -e diagnostic_ili -t upload --upload-port "$PORT"
pio device monitor --port "$PORT" --baud 115200
```

Tap RESET for boot output. Exit monitor with Ctrl+C. If sync fails, hold BOOT, tap RESET, release BOOT when connecting. Check red, green, blue, white and black bars left to right, red/green top corners, blue/white bottom corners, continuous border and upright 320×240 clock. Diagnostic skips association. For a blank or incorrect panel check backlight, then test one change at a time in include/Panel.h (rotation 1 or 3, RGB/BGR, inversion). Panel variants differ. The cyd_ili9341 profile passed the visual test. Uploads use 460800 baud. Reduce upload_speed to 115200 for a marginal cable.

```sh
pio run -e crew_ili9341 -t upload --upload-port "$PORT"
pio device monitor --port "$PORT" --baud 115200
```

For the live build, confirm a DHCP address and the NTP confirmation on serial. Compare the displayed hour and minute with Sydney local time. Check blinking and at least one minute change.

