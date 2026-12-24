# Switch Dingle

A chunky dongle alternative to the 8BitDo Wireless Adapter 2, Switch compatible and able to receive rumble, unlike the official replacement.

The Switch won't accept the 8BitDo dongle directly, so the Pico reads the dongle and pretends to be a Pro Controller.

![assembly](screenshots/3d-full-assembly.png)

## Why I made this
I had received an 8bitdo ultimate 2c controller from another hack club program. I had to leave it in the box till after finals. 2 months after receiving the box i finally opened it, and tried to use it with my switch, only to realize it didn't work with my Switch OLED. I got extremely upset and decided to build my own solution using parts available to me instead of paying 20 bucks for an official compatibility dongle without any rumble.n.

## How it works

- The Pico 2 W has 2 cores (not sure if this works with other rp2040/rp2350 boards, ideally it shld)
- **Core 1 = USB host.** Reads the dongle over PIO USB. The dongle stays quiet until it gets the Xbox 360 LED bytes `01 03 06`, then sends 20-byte Xbox 360 reports.
- **Core 0 = USB device.** Shows up as a Pro Controller (057e:2009), does the Switch handshake, and has a polling rate of 125 Hz.
- Rumble: Switch rumble turns into an Xbox 360 motor packet (`00 08 00 L R 00 00 00`) and goes to the dongle.

## Board

Front, KiCad 3D render.

![annotated board](screenshots/annotated-3d-front.png)

PCB layout.

![PCB layout](screenshots/pcb-layout-front.png)

Schematic:

![schematic](screenshots/schematic.png)

## Case
LEGO-style case with two halves: the tray holds the PCB and light strip and the cover goes on top.

### Outside

Studs on the lid, Technic pinholes in both long walls. There is a window over J2 so the dongle plugs straight into the board, with the 8BitDo heart engraved next to it. A second hole over J5 lets the extra GPIO pins come out the top.

![case top](screenshots/annotated-case-top.png)

The neck end is the USB-A plug J1, with a Joy-Con engraved on each side.

![case front](screenshots/annotated-case-front.png)

The USB-C breakout J3 comes out of a slot in the long wall.

![case side](screenshots/annotated-case-side.png)

The other end has a window for the Pico's micro-USB port (for flashing). The round hole next to it lets a micro-USB cable come in from outside and go to the J4 pins (D-, D+, G).

![case back](screenshots/annotated-case-back.png)

### Inside

- **Screw posts:** 3 in the tray. The PCB sits on them and is held by 3x M3 x 6 mm screws.
- **RGB notches:** 1 at the Pico end and 2 at the neck end in the tray lip, with matching gaps in the cover. The LED strip wires (J6, J7) go out through them.
- **Fit:** the cover has a groove and lip that match the tray, with a stop at the neck end.

![case inside](screenshots/annotated-case-inside.png)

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
| `fabrication/` | Just a clean folder of stuff if you want to build it yourself and don't care much for the details. |

## Firmware
- Board: Raspberry Pi Pico 2 W.
- USB stack: Adafruit TinyUSB.
- CPU speed: 120 MHz.
- Library: `Pico_PIO_USB`.
- Set `is_bb = false` for the real PCB (pins 18/19). `true` is my breadboard (pins 16/17).
- `SWITCH_MODE 1` = real Pro Controller. `SWITCH_MODE 0` = test build, prints the raw dongle reports in the Serial Monitor.
- PLEASE FOR THE LOVE OF GOD DONT FORGET TO DO THIS ON UR SWITCH ---> Settings > Controllers and Sensors > Pro Controller Wired Communication = On.

## Status

- Works: dongle, every button including Home, both sticks, triggers, rumble.
- Tested on a real Switch (wired), in Steam (shows up as a Pro Controller) and on (controllerbuzz.com)[controllerbuzz.com].
- Home is the big Guide button on the controller.
- Not done: Capture. The Xbox 360 report has no button for it.

## Credits and AI use

- `switchpro_core.h` and `pro_desc.h` (Switch handshake and Pro Controller descriptor) are from GP2040-CE, MIT license.
- AI was used as a tool to explain C++ and teach me how to accepts and spit out in/out for controller and switch, and was used to verify my controller bytes match the Xbox 360 ones.
- Experiments is entirely vibe-coded as a fun little plaything, may turn it into a dock with wired and wireless modes.

## BOM

Also in [BOM.csv](BOM.csv). Prices are in SGD, shipping included in the total.

| Part | Qty | Unit price | Line total | Source | Paid by |
|---|---|---|---|---|---|
| Pico 2 | 1 | - | - | - | Already own |
| 1x20 female socket | 2 | - | - | - | Already own |
| 2x12 female socket | 1 | - | - | - | Already own |
| 1x40 male pin header | 1 | - | - | - | Already own |
| 1N5819 diode | 2 | - | - | - | Already own |
| 22 ohm resistor | 2 | - | - | - | Already own |
| 10 kohm resistor | 2 | - | - | - | Already own |
| 10 uF 16 V electrolytic capacitor, pack of 50 | 1 | 2.30 | 2.30 | [AliExpress](https://www.aliexpress.com/item/1005003418743240.html) | Grant |
| USB-A male plug, 90 degree, DIP, pack of 10 | 1 | 1.13 | 1.13 | [AliExpress](https://www.aliexpress.com/item/32238711276.html) | Grant |
| USB-A female socket, vertical, DIP, pack of 10 | 1 | 1.06 | 1.06 | [AliExpress](https://www.aliexpress.com/item/1005005593982042.html) | Grant |
| USB-C plug breakout (Solder Party, USB 2.0 only) | 1 | 3.48 | 3.48 | [Lectronz (Solder Party)](https://www.lectronz.com/products/usb-type-c-plug-breakout-usb-20-only) | Grant |
| WS2812B LED strip, 3 mm wide, 1 m | 1 | 11.17 | 11.17 | [AliExpress](https://www.aliexpress.com/item/1005009141310697.html) | Grant |
| M3 x 6 mm screws, pack of 50 | 1 | 2.96 | 2.96 | [AliExpress](https://www.aliexpress.com/item/1005006806801495.html) | Grant |
| PCB (JLCPCB, 2 layer, 1.6 mm, black, lead-free HASL, qty 5) | 1 | 9.88 | 9.88 | [JLCPCB](https://jlcpcb.com/) | Grant |
| 3D printed case | 1 | - | - | personal printer | Paying myself |
| Micro-USB cable | 1 | - | - | - | Already own |
| 8BitDo Ultimate 2C dongle | 1 | - | - | - | Already own |
| AliExpress shipping | 1 | 6.85 | 6.85 | AliExpress | Grant |
| Lectronz shipping | 1 | 8.36 | 8.36 | Lectronz (Solder Party) | Grant |
| JLCPCB shipping | 1 | 1.95 | 1.95 | JLCPCB | Grant |
| **Total** | | | **49.14** | | |
