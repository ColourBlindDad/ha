# Tigo Monitor: questions and answers

Answers to the questions that come up most. Setup steps are in the
[README](README.md).

## Finding the optimisers

### Do the panels need to be in the sun for it to find the optimisers?

No for finding them, yes for their readings.

| What | Needs sun? | Why |
| --- | --- | --- |
| Hearing the bus (frames, bytes, error rate) | No | The CCA and the TAP talk all the time, day and night. |
| Learning the barcodes (which optimiser is which) | No | The CCA sends its list of optimisers on the bus, day and night. |
| Panel readings (power, volts, amps, temperature, signal) | Yes | Each optimiser runs off its own panel, so it sleeps at night. |
| Finding barcodes you don't know (**Tigo Unmatched Optimisers**) | Yes | It lists optimisers heard reporting in the last two minutes. |

### How long until it knows my panels?

The CCA sends each optimiser's barcode on the bus from time to time. On the
system in the video that took about 3 minutes after the ESP32 started, at
night. It can take a few hours. Until then a panel shows 0, and its name is
listed in **Tigo Panels Not Heard**.

The ESP32 saves what it learns (at most once every ten minutes) and remembers
up to 64 optimisers after a restart, so it only waits like this the first
time.

### Where do I find my optimisers' barcodes?

- On the label on each optimiser, for example `4-D0A001L`.
- In the panel layout in the Tigo app or on Tigo's website.
- In daylight, **Tigo Unmatched Optimisers** lists the barcodes of optimisers
  the ESP32 hears that aren't in your code yet, ready to copy into a panel line.
  **Tigo Barcodes Heard** lists every barcode it has learned.

### A panel is still in "Tigo Panels Not Heard" after a day

Check the barcode on that panel's line against the optimiser's label. The last
letter of a barcode is a check letter: if you mistype one, the install usually
stops with an error that names the letter it expected.

## Readings

### Why does everything show 0 or Unknown at night?

The optimisers are asleep. Two minutes after the last report, volts, amps and
power go to 0, and temperature, signal and duty cycle show Unknown. **Tigo
Status** says **Asleep (no sun)**. The readings come back by themselves in the
morning.

### How often do the readings update?

Once a minute, set by `update_interval: 60s` under `tigo_monitor:`. For
faster readings change it to `10s`, but Home Assistant then stores more
history. The optimisers themselves report about every 20 seconds.

### What does Tigo Status mean?

| Status | Meaning |
| --- | --- |
| Starting - listening to the CCA | The ESP32 has just started. |
| Starting - waiting for the optimisers | Data is arriving; the first few minutes after a start. |
| Reporting 9 of 9 panels | Working. "(+2 not in the code)" means it hears optimisers that have no panel line yet. |
| Asleep (no sun) | The bus is fine; the optimisers are asleep. Normal at night. |
| No data from the CCA - check the wiring | Nothing has arrived for 10 seconds. Check the wires and the module's power. |
| Data garbled - swap the A and B wires | Data arrives but it can't be read: A and B are the wrong way round. |

### How can I tell it's working at night?

Look at **Tigo Frames Per Minute**, **RS485 Bytes Per Minute** and **Tigo
CRC Error Rate**. On the system in the video that's about 11,500 frames and
about 200,000 bytes a minute, even at night, with an error rate near 0 %.
Your numbers depend on your system, but frames should be in the thousands and
errors near 0 %.

## Wiring and power

### The RS485 module's RXD light stays off

Swap the RXD and TXD wires at the ESP32. On these modules the names say which
ESP32 pin to use: RXD to RX2 (GPIO16) and TXD to TX2 (GPIO17). With the code
running, the RXD light flickers when it's right.

### Does it change anything on my Tigo system?

No. It only listens: it never sends anything on the bus. The CCA keeps control
of rapid shutdown, and the Tigo app and website keep working as before. Leave
the CCA's GATEWAY **+** terminal alone: it powers the TAP.

### Can I power the ESP32 from the CCA's USB port?

Yes, with a power-only (charge-only) cable or a USB data blocker. With a data
cable, the CCA can see the ESP32's USB chip, which may reset the ESP32. If the
ESP32 keeps restarting on the CCA's port, use a USB mains plug instead.

## Installing

### There's no port to pick when I click "Plug into this computer"

- The cable may be charge-only: try another one. A data cable makes the board
  show up as a new port (COM port on Windows) when you plug it in.
- Your computer needs the driver for the board's USB chip: Silicon Labs'
  **CP210x** driver for a CP2102 (as on the board in the video), or the WCH
  **CH340** driver for a CH340. The chip's name is printed on it, next to the
  USB socket.

### "Plug into this computer" doesn't work at all

It needs Chrome or Edge on a computer, and Home Assistant opened with an
`https://` address (a browser only lets web pages use USB ports on secure
pages). Otherwise, plug the ESP32 into the machine Home Assistant runs on and
pick **Plug into your Home Assistant server** instead. After the first
install, updates go over Wi-Fi.

### Which ESP32 board do I need?

The board in the video is a 30-pin ESP32 DevKit with a USB-C socket and a
CP2102 USB chip. Most ESP32 boards work the same way: in ESPHome Device
Builder pick **Generic ESP32 Board**, and use GPIO16 and GPIO17 for the
module.

### Which ESPHome version do I need?

ESPHome 2026.6 or newer. It's tested with 2026.6 and 2026.11, on both the
esp-idf and arduino frameworks. Update the ESPHome Device Builder app first.

### Will it stop working when ESPHome changes in May 2027?

No. Some older Tigo guides add up the total power with code that reads each
sensor's name, which ESPHome removes in May 2027. Here the Tigo component works
out the total itself, so there's nothing to break.

## Credits

The protocol work comes from Will Glynn's MIT-licensed
[TapTap](https://github.com/willglynn/taptap). See the
[third-party notices](THIRD_PARTY_NOTICES.md).
