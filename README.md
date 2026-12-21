# Switch Dingle

A chunky dongle alternative to the 8BitDo Wireless Adapter 2, Switch compatible and able to receive rumble, unlike the official replacement.

The Switch won't accept the 8BitDo dongle directly, so the Pico reads the dongle and pretends to be a Pro Controller.

![assembly](screenshots/3d-full-assembly.png)

## How it works

- Pico 2 W, one job per core.
- **Core 1 = USB host.** Reads the dongle over PIO USB. The dongle stays quiet until it gets the Xbox 360 LED bytes `01 03 06`, then sends 20-byte Xbox 360 reports.
- **Core 0 = USB device.** Shows up as a Pro Controller (057e:2009), does the Switch handshake, and has a polling rate of 125 Hz, like the original controller.
- Rumble: Switch rumble turns into an Xbox 360 motor packet (`00 08 00 L R 00 00 00`) and goes to the dongle.

## Board

Front, KiCad 3D render. The numbers match the legend.

![annotated 3D front](screenshots/annotated-3d-front.png)

Schematic:

![schematic](screenshots/schematic.png)

## Case

Printed LEGO-style case, made in Fusion. Two halves: the tray holds the PCB and the cover goes on top.

### Outside

Studs on the lid, Technic pinholes in both long walls. There is a window over J2 so the dongle plugs straight into the board, with the 8BitDo heart engraved next to it.

![case top](screenshots/case-top.png)

The neck end is the USB-A plug J1, with a Joy-Con engraved on each side.

![case front](screenshots/case-front.png)

The USB-C breakout J3 comes out of a slot in the long wall.

![case side](screenshots/case-side.png)

The other end has a window for the Pico's micro-USB port (for flashing). The round hole next to it lets a micro-USB cable come in from outside and go to the J4 pins (D-, D+, G).

![case back](screenshots/case-back.png)

### Inside

- **Screw posts:** 3 in the tray. The PCB sits on them and is held by 3x M3 x 6 mm screws.
- **RGB notches:** 1 at the Pico end and 2 at the neck end in the tray lip, with matching gaps in the cover. The LED strip wires (J6, J7) go out through them.
- **Fit:** the cover has a groove and lip that match the tray, with a stop at the neck end.

![case inside](screenshots/case-inside.png)

## Hardware

- Pico 2 W
- J1 USB-A plug (to the Switch), J2 USB-A socket (dongle), J3 USB-C plug breakout
- J4 pads for a cut micro-USB cable, J5 2x12 socket for the Pico
- J6 and J7 LED strip headers (the firmware doesn't drive them yet)
- 3 M3 holes

| Folder | Contents |
|---|---|
| `pcb/` | KiCad project, gerbers.zip |
| `3d/` | Fusion case (.f3z), STEP files |
| `firmware/switch_dingle/` | Arduino sketch |
| `screenshots/` | Schematic, PCB, 3D renders |
| `experiments/` | Bluetooth bridge toy, not needed to build |
| `BOM.csv` | Parts list |

## BOM

See [BOM.csv](BOM.csv). Prices are in SGD.

## Firmware
- Board: Raspberry Pi Pico 2 W.
- USB stack: Adafruit TinyUSB.
- CPU speed: 120 MHz.
- Library: `Pico_PIO_USB`.
- Set `is_bb = false` for the real PCB (pins 18/19). `true` is my breadboard (pins 16/17).
- `SWITCH_MODE 1` = real Pro Controller. `SWITCH_MODE 0` = test build, prints the raw dongle reports in the Serial Monitor.
- PLEASE FOR THE LOVE OF GOD DONT FORGET TO DO THIS ON UR SWITCH ---> Settings > Controllers and Sensors > Pro Controller Wired Communication = On.

## Status

- Works: dongle, every button, both sticks, triggers, rumble.
- Tested in Steam (shows up as a Pro Controller) and on controllerbuzz.com (rumble).
- **Not tested on a real Switch yet.**
- Not done: Home and Capture. The dongle never sends a Guide button.

## Credits and AI use

- `switchpro_core.h` and `pro_desc.h` (Switch handshake and Pro Controller descriptor) are from GP2040-CE, MIT license.
- AI was used as a tool to explain C++ and teach me how to accepts and spit out in/out for controller and switch, and was used to verify my controller bytes match the Xbox 360 ones.
- Experiments is entirely vibe-coded as a fun little plaything, may turn it into a dock with wired and wireless modes.