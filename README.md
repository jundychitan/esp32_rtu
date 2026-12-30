# ESP32 RTU: AHT25 temperature/humidity monitor with MQTT

An Arduino sketch for the ESP32 (ESP32-D0WD "ESP32D" dev boards) and the ESP32-S3. It:

- runs Wi-Fi in **AP + Station** mode. The Access Point is named after the device MAC address.
- serves a **web interface** for live readings, device configuration and program settings.
- reads an **AHT25** sensor at a configurable interval and publishes **JSON over MQTT**.
- reconnects to Wi-Fi and MQTT automatically.

## Simulation mode (no sensor needed)

The sketch reads the **real AHT25** (`SIMULATE_SENSOR 0` in `esp32_rtu/config.h`). To test without a
sensor, set this line and upload again:

```cpp
#define SIMULATE_SENSOR      1
```

In simulation mode, temperature and humidity are generated in software and drift slowly across the
default limits. The web page shows a yellow "Simulation mode" banner, and the MQTT JSON contains
`"simulated": true`.

## Wiring

Choose one of two wirings on **Device Configuration → Sensor Wiring (I2C pins)**. The device restarts to
apply a change. The default is *Standard*, and a factory reset returns to it. The standard pins depend
on the chip:

| AHT25 | ESP32-D: Standard (recommended) | ESP32-S3: Standard | Alternative (both chips) |
|-------|---------------------------------|--------------------|--------------------------|
| VCC   | 3V3                             | 3V3                | 3V3                      |
| GND   | GND                             | GND                | GND                      |
| SDA   | GPIO 21                         | GPIO 8             | GPIO 1                   |
| SCL   | GPIO 22                         | GPIO 9             | GPIO 2                   |

The sketch picks the pins when it is compiled, from the board selected under *Tools → Board*. It stops
with an error for any chip other than the ESP32 and the ESP32-S3.

**On the ESP32-S3**, GPIO 1 and GPIO 2 are ordinary pins, so both wirings work without side effects.
The caveats below apply only to the ESP32-D.

**Caveats of the alternative wiring on the ESP32-D (GPIO 1 / GPIO 2)**

- **GPIO 1 is the Serial TX pin** (USB serial). After the sensor starts, nothing more appears in the
  Serial Monitor; use the web page for status. Boot messages still go out on GPIO 1 for a moment at
  power-up. That is harmless for the sensor.
- **GPIO 2 is a boot strapping pin.** The I2C pull-up keeps it HIGH, which can stop the board from
  entering upload mode ("Wrong boot mode detected"). If uploading fails, unplug the sensor wire from
  GPIO 2 while uploading. Normal start-up is not affected.
- **Many ESP32 dev boards have an LED on GPIO 2.** The LED may glow, and it can pull the line too low
  for reliable readings. If the Status row shows "AHT25 NOT found", use the standard wiring, or remove
  the LED or its resistor.
- Uploading also uses GPIO 1. If an upload fails with the sensor connected, disconnect it while
  uploading.

If neither wiring suits your board, other free pins also work. In `esp32_rtu/config.h`, change
`I2C_SDA_PIN` / `I2C_SCL_PIN` in your chip's section, or the `ALT_` pair. Good choices are GPIO 25/26
or 32/33 on the ESP32-D, and GPIO 4/5 or 10/11 on the ESP32-S3.

The Monitor page's Status table shows which pins are in use and whether the sensor was found.

## Arduino IDE setup

1. **Add ESP32 board support**
   - *File → Preferences → Additional boards manager URLs*: add
     `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
   - *Tools → Board → Boards Manager*: search **esp32** and install **esp32 by Espressif Systems**.
2. **Install the libraries** with *Sketch → Include Library → Manage Libraries*:
   - **Adafruit AHTX0** (if asked, accept *Install all* for Adafruit BusIO and Adafruit Unified Sensor)
   - **PubSubClient** by Nick O'Leary
   - **ArduinoJson** by Benoit Blanchon (**version 7.x**)
3. **Open the sketch**: open `esp32_rtu/esp32_rtu.ino`. The IDE opens all of the module tabs with it.
4. **Choose the board**: *Tools → Board → esp32 →* **ESP32 Dev Module** for an ESP32-D board, or
   **ESP32S3 Dev Module** for an ESP32-S3 board. Then pick the COM/serial port under *Tools → Port*.
   The sensor pins follow the board you select (see [Wiring](#wiring)). On an ESP32-S3 connected through
   its native USB port, set *Tools → USB CDC On Boot → Enabled* so the Serial Monitor shows the log.
5. Click **Upload**. Open the *Serial Monitor* at **115200 baud** to watch the log.

> If the upload stalls at `Connecting....`, hold the board's **BOOT** button until the upload starts.

## First use

1. After power-up, connect to the Wi-Fi network named after the MAC address, e.g. `A4CF12345678`.
   The default password is **`12345678`**.
2. Browse to **http://192.168.4.1**.
3. On **Device Configuration**:
   - Click *Scan for networks*, pick your network, enter its password and click *Save & Connect*.
   - Enter your MQTT server, port, username/password and base topic, then click *Save MQTT*.
   - You can also change the AP password and the AP auto-off option here.
4. On **Program Settings**, set the sensor name and location, the temperature/humidity limits, the read interval and the record interval.

All settings are stored in flash. On later power-ups the device joins the saved Wi-Fi network and MQTT
server on its own. When the device is on your network, the pages are at its station IP, which the
Monitor page and the serial log both show.

### Static IP

As in the Modbus relay controller, the station address can be **DHCP** (the default) or **static**.
Set it under *Device Configuration → IP Address (Wi-Fi network)*:

1. Choose *Static*.
2. Click *Copy current settings* to fill in what DHCP assigned (IP, mask, gateway, DNS). Then you
   usually only change the IP address.
3. Click *Save IP Settings*. The device restarts with the new address.

- **DNS:** DNS 1 defaults to the gateway when left blank. DNS 2 is optional.
- **Checks:** the same as the relay controller, run in the browser and again on the device. The mask
  must be a valid subnet mask. The gateway must be in the same subnet as the IP. Neither may be the
  subnet's network or broadcast address, and the IP must differ from the gateway.
- **Pick an address outside your router's DHCP range**, or reserve it in the router.
- **If the device can't be reached** after the change, join its own AP (SSID = MAC) at
  `http://192.168.4.1` within 5 minutes of power-up and switch back to DHCP. If the static settings stop
  it joining the network, the AP also comes back by itself after 60 s.
- The Monitor page shows the mode next to the station IP, e.g. `192.168.1.50 (static)`.

### Network name (mDNS)

As in the Modbus relay controller, the device announces itself with mDNS. You can open the web pages
as **`http://<device-id>.local`** without knowing its IP address, both on your Wi-Fi network and on the
device's AP.

- **Default Device ID:** `rtu-` plus the last 6 digits of the MAC, e.g. `http://rtu-345678.local`.
- **To change it:** *Device Configuration → Network Name (mDNS)*. It allows lowercase letters, digits
  and `-`, up to 32 characters. The device restarts to apply it. The Device ID is also the host name the
  router shows in its client list.
- **Service record:** an `_http._tcp` service is announced with TXT entries `name`, `location`, `mac`
  and `fw`, so network scanners and apps can find every sensor on the network.
- **Where it shows:** the Monitor page shows the address under *Network name*. The MQTT data includes
  it as `"hostname"`.
- `.local` names work on Windows 10 and later, macOS, iOS and Linux. Some Android phones don't support
  them; use the IP address there.

### Access Point behaviour

This matches the Modbus relay controller:

- The AP name (SSID) is always the device **MAC address** and cannot be changed. Only the password can be
  changed (default `12345678`, 8 to 63 characters).
- The AP is **on for 5 minutes after power-up**. After that it switches off, but only if
  *Disable AP 5 min after boot* is set to *Yes* (the default) **and** the device is connected to your
  Wi-Fi network.
- **Fail-safe:** if the Wi-Fi connection is down for 60 seconds, the AP comes back by itself. It also
  comes back at once if the saved network is forgotten, so the device can never become unreachable.
- Set the option to *No* to keep the AP on all the time.
- After the AP has switched off, open the device at `http://<device-id>.local` or at its IP. To use the
  AP again, power-cycle the device and connect within 5 minutes.
- The Monitor page shows whether the AP is on. The MQTT data includes `"ap": true/false`.

> **Why the default password is `12345678`, not `123456`:** WPA2 requires a passphrase of 8 to 63
> characters. The ESP32 refuses to start an Access Point with a 6-character password, so it would
> not come up at all. You can change the default in `config.h` (`DEFAULT_AP_PASSWORD`).

## Record interval (saving to the database)

The device publishes **every reading** to `<base>/data` so the server can display it live. Once per
**record interval** (Program Settings, in minutes, default 5), one reading is marked
`"record": true`. The server should:

- **`"record": true`**: display the reading **and save it to the database**
- **`"record": false`**: display the reading only

- **Clock set** (from `server_data/timeSync`): the device takes a reading **exactly on the minute** of
  the PHT clock and marks it for recording. Record times are counted from midnight, so a 5-minute
  interval records at 16:00:00, 16:05:00, 16:10:00 ..., whatever the read interval is. Intervals that
  don't divide an hour, such as 7 minutes, still restart from 00:00 each day.
- **Clock not set**: a record is sent every *interval* minutes counted from power-up, starting with the
  first reading.
- **Sensor failure at a record time**: the record moves to the next good reading.

The Monitor page shows the record interval and when the next record is due.

## Time sync

The device subscribes to the MQTT topic **`server_data/timeSync`**, where the server broadcasts its
time. Each time a message arrives, the device compares it with its own clock. If the clock has never
been set, or differs by **more than 5 seconds**, the device sets its clock to the server time.
Otherwise it leaves the clock alone.

### Time zone: Philippine Standard Time (PST / PHT, UTC+8)

The device's local time zone is **PHT (UTC+8, no daylight saving)**. It is set in `config.h` with
`LOCAL_TZ_NAME` and `LOCAL_UTC_OFFSET_MIN`. The zone is used in three places:

- **Server messages without a zone** are read as PHT. `2026-12-06 16:30:00` means 16:30 Philippine time.
- **The Monitor page** shows *Device time* and the chart times in PHT, whatever time zone the viewing
  browser is in. Example: `2026-12-06 16:30:00 PHT`.
- **MQTT readings** include `"time": "2026-12-06T16:30:00+08:00"`. It is `null` until the first sync.

### Accepted server time formats

| Example                                | Meaning                                   |
|----------------------------------------|-------------------------------------------|
| `2026-12-06 16:30:00`                  | No zone given, so PHT                     |
| `2026-12-06T16:30:00 PHT` (or `PST`)   | PHT                                       |
| `2026-12-06T16:30:00+08:00`            | ISO 8601 with an explicit offset          |
| `2026-12-06T08:30:00Z` (or `UTC`)      | UTC                                       |
| `1765010000` / `1765010000123`         | Unix time in seconds / milliseconds       |
| `{"time": "2026-12-06 16:30:00"}`      | JSON. The field can also be named `timestamp`, `epoch`, `datetime`, `ts`, `unix`, `serverTime` or `server_time`, and can hold any of the formats above |

The *Time sync* row on the Monitor page shows when the last server time arrived and how far off the
clock was. Messages the device can't read are ignored and logged on the Serial Monitor. The clock is
lost on restart and is set again by the next broadcast.

## Admin password

The **Device Configuration** and **Program Settings** pages are password protected. The Monitor page
and its live data stay open to everyone.

- The default admin password is **`123456`**. The Device Configuration page shows a warning until you
  change it.
- To change it, go to *Device Configuration → Admin Password*. Enter the current password and the new
  one twice; it must be 6 to 32 characters. Any other browser that was logged in is logged out.
- A login lasts until you click *Log out* or after 30 minutes without activity. Up to 4 browsers can be
  logged in at the same time.
- After 5 wrong passwords in a row, logins are blocked for 1 minute.
- If you forget the password, do a factory reset by holding **BOOT** for 5 seconds. This erases **all**
  settings, including Wi-Fi and MQTT, and sets the password back to `123456`.

This is not the same as the **Access Point password** (default `12345678`). That one is for joining the
device's Wi-Fi network.

> The web pages use plain HTTP, so the password is not encrypted on the network. Use the configuration
> pages from a trusted network, or from the device's own Access Point.

## CPU and memory status

The Status table on the Monitor page includes three rows, updated every 2 seconds:

- **CPU load**: the share of time the main program (`loop()`) spends working rather than waiting,
  averaged over 1 second, plus the chip model and clock speed. This measures the core that runs the
  sketch. The Wi-Fi stack runs on the other core and is not included, because the Arduino ESP32 core
  doesn't enable FreeRTOS run-time statistics.
- **Memory (RAM)**: heap used and free, and the lowest free value since start-up. If the lowest value
  keeps falling over days, memory is leaking.
- **Program storage**: flash used by the program, out of the space its partition allows.

## Trend charts

The Monitor page shows two line charts, one for temperature and one for humidity, with the configured
limits drawn as dashed lines. Hover over a chart, or tap it on a phone, to see both values at that time.
*Show data table* lists the latest 20 readings.

The device keeps the last **360 readings** in RAM. That is one hour at the default 10-second interval.
The history starts empty after each restart. To keep more readings, change `HISTORY_SIZE` in
`history.h`; each reading uses 8 bytes. The charts show times in your browser's clock, because the
device itself doesn't keep a real-time clock.

## MQTT

| Topic                 | Content                                                         |
|-----------------------|-----------------------------------------------------------------|
| `<base>/data`         | JSON reading, published every read interval                     |
| `<base>/status`       | `online` / `offline` (retained; `offline` is the Last Will)     |

The default base topic is `esp32rtu/<MAC>`. Example payload:

```json
{
  "mac": "A4:CF:12:34:56:78",
  "device": "A4CF12345678",
  "hostname": "rtu-345678",
  "ip": "192.168.1.50",
  "name": "Freezer 1",
  "location": "Server room 2",
  "time": "2026-12-06T16:30:00+08:00",
  "temperature": 24.31,
  "humidity": 51.20,
  "temperature_status": "OK",
  "humidity_status": "HIGH",
  "limits": {
    "temperature": {"low": 10, "high": 35},
    "humidity": {"low": 20, "high": 50}
  },
  "interval_s": 10,
  "record_interval_min": 5,
  "record": true,
  "rssi": -61,
  "ap": false,
  "uptime_s": 1234
}
```

`mac` is the chip's factory-programmed MAC address. It is unique per device and never changes, even
after a factory reset, so the backend can use it to identify and enrol sensors.
It is also shown on the Monitor page and in the page header. `device` is the same MAC without colons,
kept for compatibility.

`name` and `location` are the friendly sensor name (up to 32 characters) and the place it is
installed (up to 64 characters). Both are set on the Program Settings page and appear in the header of
every page. They can be changed at any time, so use them as labels; `mac` is the permanent identity.

`ip` is the device's current address on your Wi-Fi network, assigned by the router. It can change when
the device reconnects or the DHCP lease expires, so identify sensors by `mac`, not `ip`. Every reading
carries the IP the device has at that moment.

The `*_status` fields can be `OK`, `LOW`, `HIGH`, or `SENSOR_ERROR` (when the sensor could not be read).

## Factory reset

You can erase all settings in either of two ways:

- Click *Factory reset* on the Device Configuration page.
- Hold the **BOOT** button for **5 seconds** while the device is running.

## Code structure

| File                | Responsibility                                          |
|---------------------|---------------------------------------------------------|
| `esp32_rtu.ino`     | `setup()` / `loop()`, read interval, BOOT-button reset  |
| `config.*`          | Defaults, pins, persistent settings (NVS/Preferences)   |
| `sensor_aht25.*`    | AHT25 initialisation and reading                        |
| `wifi_manager.*`    | AP + Station mode, AP window, mDNS, auto-reconnect, scanning |
| `mqtt_manager.*`    | MQTT connect/reconnect, Last Will, publishing           |
| `telemetry.*`       | Builds the JSON payload                                 |
| `history.*`         | Last 360 readings in RAM for the trend charts           |
| `web_ui.*`          | Web server, HTML pages, form handling                   |
| `auth.*`            | Admin password check, login sessions, lockout           |
| `record_timer.*`    | Marks one reading per record interval for saving        |
| `system_stats.*`    | CPU load and memory usage for the Status table          |
| `time_sync.*`       | Device clock synced from `server_data/timeSync` (PHT)   |
| `logo.h`            | DEC logo (PNG bytes): page header and favicon (`/logo.png`, `/favicon.ico`) |
