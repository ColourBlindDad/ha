# Sunsynk inverter for ESPHome

An ESP32 talks to a Sunsynk single-phase hybrid inverter through its RS485
port (Modbus RTU) and brings live readings and the main settings into Home
Assistant, with no cloud.

## What you get

**Live readings, every 10 seconds:** battery charge (%), power, current and
voltage; solar power for each string (PV1, PV2) with its volts and amps, and
the total; grid power, grid CT power, grid voltage and frequency, and whether
the grid is connected; house load; inverter power, voltage and frequency.

Also live: the battery's own system (BMS) charge, voltage and current; grid
and house power on each phase (L2 stays at 0 in a single-phase home); grid and
inverter current; AUX port power and load frequency; essential (backup) and
non-essential load.

**Slower readings, every minute:** today's solar, house, bought, sold, battery
in and battery out (kWh); this month's, this year's and lifetime totals;
battery, BMS, DC transformer and radiator temperatures; the inverter's status
(Standby, Self-checking, Normal, Alarm or Fault), its fault codes (F01 to F64)
and the BMS alarm and fault words; the BMS charge and discharge limits.

**Details (under Diagnostic in Home Assistant):** the battery settings, read
only (shutdown, restart and low capacity and voltage; equalization, absorption
and float voltage; capacity in Ah); rated power; firmware versions; Wi-Fi
signal; whether the inverter is switched on; the serial number (off until you
turn it on).

**Controls:** Work Mode, Solar Sell, Battery Max Charge Current, Battery Max
Discharge Current, Grid Charge and its current, and the timer: Time of Use
plus six slots, each with a start time, power, battery % and grid charge.

**Advanced controls, off until you turn them on:** each slot's battery voltage
and generator charge; Energy Pattern; AUX port use; Generator Charge; Max Sell
Power; Max Solar Power; Grid Peak Shaving and its power; and a button that
sets the inverter's clock from Home Assistant.

In all: 126 entities, 21 of them off until you turn them on.

Signs: **Battery Power** above zero means the battery is discharging (feeding
the house); below zero means it is charging. **Grid Power** above zero means
buying from the grid; below zero means selling.

## Turning on the advanced controls

Only turn these on if you know what each setting does on your inverter. A
wrong value can stop the battery charging, stop export, or change how the
generator port works.

In Home Assistant: **Settings > Devices & services > ESPHome > Sunsynk**, open
the **entities not shown** line, pick the entity, then the cog, and turn on
**Enabled**.

## Parts and wiring

You need:

- an ESP32 DevKit board, the 30-pin kind (USB-C with a CP2102 USB chip, or
  micro-USB with a CH340, both work);
- a TTL-to-RS485 module, MAX485 type: the small board with DI, DE, RE and RO
  on one side and VCC, A, B and GND with a two-screw terminal on the other;
- five short wires, or a piece of perfboard to solder both boards on;
- an Ethernet cable with an RJ45 plug on one end (a patch lead cut in half);
- a USB charger and lead to power the ESP32 next to the inverter.

### ESP32 to the module

| Module | ESP32 |
| --- | --- |
| DI | TX2 (GPIO17) |
| RO | RX2 (GPIO16) |
| DE and RE, joined together | D4 (GPIO4) |
| VCC | VIN (printed VN on some boards): 5 V from the USB lead |
| GND | GND |

These are the `tx_pin`, `rx_pin` and `flow_control_pin` in the code. If you use
other pins, change them there too. Keep off TX0 and RX0 (GPIO1 and GPIO3):
the USB port uses them.

Powered from VIN, a 5 V MAX485 module sends 5 V signals into the ESP32's
3.3 V RX2 pin. Most people wire these modules this way and it works; a 3.3 V
module (MAX3485 type, powered from 3V3) avoids it.

### The module to the inverter

The inverter's RS485 socket is an RJ45. Use its pins 1 and 2:

| RJ45 pin | Signal | Module |
| --- | --- | --- |
| 2 | A+ | A |
| 1 | B− | B |

Pin 1 is on the left when you look at the plug's metal contacts with the clip
facing away from you. On a T568B cable pin 1 is orange-white and pin 2 is
orange; on a T568A cable pin 1 is green-white and pin 2 is green.

Which socket: on the Sunsynk 3.6 kW ECCO it's the one printed **RS485**, next
to **Meter**. Other models label their sockets differently, so check your
inverter's manual. The socket is behind the inverter's wiring cover: switch off
and isolate the AC, solar and battery before opening it, or ask your
installer.

No readings?

1. Swap the A and B wires. It does no harm.
2. Many MAX485 modules have a terminating resistor marked **R7**. Some
   inverters already end the line, and then R7 can stop the readings: remove
   it.
3. Check the pins in the code match your wiring.

The ESPHome log shows the readings arriving once it works.

## Install with ESPHome Device Builder

Needs ESPHome 2026.11 or newer. Update the ESPHome Device Builder app first.

1. In Home Assistant, install the **ESPHome Device Builder** app (Settings >
   Apps > Install app). Create a device: **Create new project**, **Generic
   ESP32 Board**, the name Sunsynk, and your Wi-Fi.
2. Click **Edit** on the device and paste
   [example/board-code.yaml](example/board-code.yaml) under the lines Device
   Builder made (the **Copy raw file** button at the top right of the file on
   GitHub copies all of it). Check the three limits at the top,
   `max_power`, `max_battery_current` and `max_solar_power`, against your
   inverter's manual. Save.
3. Plug the ESP32 into your computer with a USB cable, click **Install**, then
   **Plug into this computer**, and pick the board's port. After this first
   install, updates go over Wi-Fi.
4. Home Assistant finds the board: add it with the ESPHome integration.

No port to pick? The cable may be charge-only: try another one. Or the
computer needs the driver for the board's USB chip: Silicon Labs' **CP210x**
driver for a CP2102, or the WCH **CH340** driver for a CH340.

## Dashboard

[example/dashboard.yaml](example/dashboard.yaml) is a ready-made Home
Assistant dashboard with two pages. **Live** has the Sunsynk Power Flow Card,
today's totals (solar, house, bought, sold, battery in and out) and a graph of
the last 12 hours. **Controls** has the inverter settings, grid charging and
the timer's six slots.

1. In Home Assistant, install the **Sunsynk Power Flow Card** (Settings >
   Marketplace), and reload the page when it asks.
2. Make a new dashboard (Settings > Dashboards > Add dashboard > New dashboard
   from scratch) and open it.
3. Click **Edit dashboard**, then the three dots > **Raw configuration
   editor**. Paste the file over what is there, save and close.

Change the sizes in the card's settings to your own system: the battery's
`energy` (Wh) and `shutdown_soc` (%), and the solar `max_power`,
`pv1_max_power` and `pv2_max_power` (W). The card uses them for the battery
time left and the solar percentages. The page expects the device to be called
Sunsynk (entities such as `sensor.sunsynk_battery_soc`).

## Install with the ESPHome command line

Copy [example/sunsynk.yaml](example/sunsynk.yaml) into your ESPHome
configuration directory, and put `wifi_ssid`, `wifi_password` and
`api_encryption_key` in your secrets file. Validate and install, then add the
device to Home Assistant with the ESPHome integration and its encryption key.

## Good to know

- The controls change the inverter's own settings straight away, the same as
  changing them on its screen.
- **Time of Use**, each slot's **Grid Charge** and **Generator Charge**, and
  **Grid Peak Shaving** change only their own bit. The inverter keeps other
  settings in the same place, and those are left as they are. Nothing is
  written until the board has read the setting once after it starts.
- **Sync Inverter Clock** sends Home Assistant's time to the inverter. It does
  nothing until the board has the time from Home Assistant.
- Slot start times are 24-hour times. The inverter stores them as one number
  (13:30 is 1330).
- `update_interval` under each `modbus_controller` sets how often readings go
  to Home Assistant: 10 seconds for live readings, 60 seconds for the slower
  ones.
- The inverter's Modbus address is 1 by default. If yours is different, change
  `address: 0x01` in both `modbus_controller` entries and in the clock button.

## Which inverters

Written for the **Sunsynk 3.6 kW ECCO** (single phase): the wiring and the main
registers come from the author's own working board on that inverter. Deye
single-phase hybrid inverters use the same registers and should work, but
haven't been tested. Three-phase models use different registers and won't
work with this code.

## Credits and licence

Register numbers were checked against the Sunsynk Modbus protocol and
cross-checked against kellerza/sunsynk. The dashboard uses slipx06's
[Sunsynk Power Flow Card](https://github.com/slipx06/sunsynk-power-flow-card),
which you install separately; none of its code is included here. See
[Third-party notices](THIRD_PARTY_NOTICES.md) and the project's
[MIT licence](LICENSE).
