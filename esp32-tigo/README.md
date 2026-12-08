# Tigo Monitor for ESPHome

An ESP32 listens to the RS485 bus between a Tigo Cloud Connect Advanced (CCA)
and its Tigo Access Point (TAP), bringing TS4 optimiser readings into Home
Assistant. The monitor never sends on the bus. The CCA retains control of
Tigo's rapid shutdown.

Questions? See the [questions and answers](FAQ.md): finding the optimisers,
readings at night, what Tigo Status means, wiring, power and installing.

## Parts and wiring

You need an ESP32 development board, an automatic-direction RS485-to-UART
module with ESP32-compatible 3.3 V logic, a suitable power supply and wires.
Power the module according to its markings. With the equipment powered down,
connect the monitor in parallel with the existing TAP bus.

| RS485 module | Connect to |
| --- | --- |
| RXD | ESP32 GPIO16 (UART RX) |
| TXD | ESP32 GPIO17 (UART TX, kept idle) |
| UART ground | ESP32 ground |
| A+ | CCA GATEWAY A |
| B- | CCA GATEWAY B |
| RS485 ground | CCA GATEWAY ground |

Connect RXD to RX and TXD to TX straight through. Check that the module's RXD
light flickers when the CCA and TAP communicate. Leave the CCA GATEWAY +
terminal alone. If bytes arrive but the status says data is garbled, check
A/B polarity with the equipment powered down.

## Install with ESPHome Device Builder

1. In Home Assistant, install the **ESPHome Device Builder** app (Settings >
   Apps > Install app). Create a device: **Create new project**, **Generic
   ESP32 Board**, a name such as Tigo Monitor, and your Wi-Fi.
2. Install the **File editor** app. In the `esphome` folder make a folder
   called `tigo`, and in it a file called `panel.yaml`. Paste
   [example/tigo/panel.yaml](example/tigo/panel.yaml) into it (the **Copy raw
   file** button at the top right of the file on GitHub copies all of it) and
   save.
3. In Device Builder, click **Edit** on your device and paste
   [example/board-code.yaml](example/board-code.yaml) under the lines Device
   Builder made. Copy one `packages:` line per panel, changing the two names
   and the barcode. Save.
4. Plug the ESP32 into your computer with a USB cable, click **Install**, then
   **Plug into this computer**, and pick the board's port. After this first
   install, updates go over Wi-Fi.

No port to pick? The cable may be charge-only: try another one. Or the
computer needs the driver for the board's USB chip: Silicon Labs' **CP210x**
driver for a CP2102, or the WCH **CH340** driver for a CH340.

Tested on a 30-pin ESP32 DevKit (ESP-WROOM-32 module, USB-C, CP2102 USB
chip). Most ESP32 boards work the same way.

## Install with the ESPHome command line

Copy [example/tigo-monitor.yaml](example/tigo-monitor.yaml) into your ESPHome
configuration directory and put [example/tigo/panel.yaml](example/tigo/panel.yaml)
in its `tigo/` subdirectory. Set the Wi-Fi credentials, OTA password and API
encryption key in your ESPHome secrets file. The example loads the component
with this block.

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/ColourBlindDad/ha
      path: esp32-tigo/components
    components: [tigo_monitor]
```

Validate and install the device from ESPHome, then add it to Home Assistant
with the ESPHome integration and its encryption key.

Tested with ESPHome 2026.6 and 2026.11, on both the esp-idf and arduino
frameworks. Keep `rx_buffer_size: 4096` in the `uart:` block: the bus is busy
(about 3 KB a second, even at night), and a smaller buffer loses data while
Wi-Fi is busy.

### Find the barcodes from the ground

Start in daylight with the hub and text sensors enabled. You can omit the
example panel packages while identifying your own panels. Watch **Tigo
Unmatched Optimisers** in Home Assistant for the barcode of each reporting
device. A node number alone means the monitor has yet to hear the address.
Wait for the CCA and TAP to exchange the mapping. **Tigo Barcodes Heard**
lists learned barcodes with their node numbers. Use the Tigo installation
layout or portal to match those barcodes to physical panels.

Add one line under `packages:` for each panel with a unique package key and
a label you will recognise.

```yaml
packages:
  a01: !include {file: tigo/panel.yaml, vars: {panel: A01, barcode: "4-D0A001L"}}
```

## Readings

- **Input voltage and current** are measured on the panel side of the
  optimiser. **Output voltage** is measured on the string side.
- **Power** is input voltage times input current. Total power adds the fresh
  configured panels. The example integrates this reading into energy in kWh.
- **Temperature** is measured at the optimiser. **Signal strength** estimates
  the received radio signal in dBm at the TAP. A value closer to zero is
  stronger. **Duty cycle** shows the optimiser's voltage-conversion duty
  percentage.
- **Optimisers reporting** counts fresh configured panels and recently
  reporting unmatched nodes. **Unmatched count** counts recently reporting
  nodes without a configured barcode. **Barcodes known** counts learned
  node-to-address mappings across TAPs.
- **Panels not heard** lists configured labels without a learned address
  mapping. **Barcodes heard** shows learned and restored mappings.
  **Unmatched optimisers** shows unconfigured nodes heard in the last two
  minutes.
- **RS485 bytes, frames, power reports and CRC errors per minute** measure
  activity and link health. The **CRC error rate** divides checksum failures
  by all frame endings in the same interval.

The default `update_interval: 60s` sets how often ESPHome publishes panel,
summary and text readings. Shortening it shows changes sooner. Bus diagnostics
have their own one-minute interval. Optimisers typically report about every
20 seconds.

At first startup the monitor listens for the CCA and then waits for optimiser
reports. It saves learned mappings at most once every ten minutes and restores
up to 64 after a restart. Measurements fill in as new reports arrive. After
`stale_timeout` (120 seconds by default), voltage, current and power go to
zero. Temperature, signal and duty show as unknown. At night, **Asleep (no
sun)** means the CCA is still exchanging valid frames but no optimiser has
sent a power report for two minutes after the startup period.

## Graphs page

[example/dashboard.yaml](example/dashboard.yaml) is a ready-made Home
Assistant page. Bar charts compare every panel's power, panel volts (Vin) and
optimiser duty right now, so a quiet or weak panel stands out: a panel that
has gone quiet shows **no data** instead of a bar. Below them, a small graph
per panel shows its power over the day.

1. In Home Assistant, install **Plotly Graph Card** and **mini-graph-card**
   (Settings > Marketplace), and reload the page when it asks.
2. Make a new dashboard (Settings > Dashboards > Add dashboard > New dashboard
   from scratch) and open it.
3. Click **Edit dashboard**, then the three dots > **Raw configuration
   editor**. Paste the file over what is there, save and close.

The page expects the device to be called Tigo Monitor (entities such as
`sensor.tigo_monitor_a04_power`). Other panel names? Change A04 ... B02 to
yours in the three `panels` lists and in the String A and String B graphs.

## Credits and licence

The protocol implementation and test capture come from Will Glynn's
MIT-licensed [TapTap](https://github.com/willglynn/taptap). See
[Third-party notices](THIRD_PARTY_NOTICES.md) and the project's
[MIT licence](LICENSE).
