Pimoroni USB Type-C Plug Breakout - USB 2.0 (shop.pimoroni.com/products/usb-type-c-plug-breakout-usb-2-0)

Pimoroni_USBC_plug_breakout_plate.step  -  PLATE ONLY, NOT A MANUFACTURER MODEL
  The board shape as a flat 1.6 mm plate, for casing clearance. No holes, no components.
  Dimensions measured from the dimensioned drawing on Pimoroni's product page (screenshot supplied by the user):
    - board 17.6 mm long x 23.4 mm wide (wide section) / 13.0 mm wide (narrow plug-side section, 5.9 mm long)
    - header column 1.9 mm from the right edge, 6 pins, 2.54 mm pitch, centred on the plug axis
    - corner radii (1.3 / 1.5 / 2.4 mm) are estimated from the picture
  ASSUMED: 1.6 mm board thickness. NOT MODELLED: the two mounting holes (about 8.4 mm from the plug-side edge,
  roughly 18 mm apart, hole diameter unknown), the header holes, the on-board resistor.

The plug itself uses the real model ../../C-UTC009.step (Pimoroni lists the part as C-UTC009-0C USB Type-C SMT plug).
Both models are attached to schematic part J3 (PinHeader_1x06): the plate sits 2.54 mm above the main board (header body height),
the plug on top of the plate, tip pointing out of the left board edge, breakout edge flush with the main board edge.

Header pinout (from the Pimoroni drawing):  1 VCONN  2 D-  3 D+  4 CC  5 VBUS  6 GND
CC already has a 5.1k to GND on the board (per the product page), so the main board has no CC resistor.

Regenerate the plate: python mkplate.py Pimoroni_USBC_plug_breakout_plate.step   (edit the numbers at the top of the file)
