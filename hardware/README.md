# Sensor mount (v2)

Holds the MaixSense A010 depth camera and the M5Stack Unit Thermal side by side on the
CardputerZero's top edge, both looking away from you (the same way as the rear camera).
Everything goes together with LEGO Technic pins.

v2 gives the A010 a new printed case with Technic-hole ears in place of Sipeed's screw
tabs, so it can stand the right way up. In v1 it hung tabs-down, and its own screen and
the app's depth image were both upside down.

![your side](renders/assembly_front.png) ![sensor side](renders/assembly_back.png)

| File | What |
| --- | --- |
| `sensor_mount.stl` | the plate (66.5 x 18.5 x 7.6 mm) |
| `a010_case.stl` | the new A010 case (40 x 34.6 x 10.9 mm with its ears) |
| `pin.stl` | a printable LEGO Technic pin, if you have no real ones (print 6, standing up) |
| `sensor_mount.py` | the parametric source; every size is a constant at the top |

![case, screen face](renders/a010_case_screen.png) ![case, lid side](renders/a010_case_lid.png)
![case, USB end](renders/a010_case_usb.png)

## The A010 case

It is built around the inside of Sipeed's resin case: the board cavity, the lid recess, the
USB-C and UART openings, the two side buttons and the small hole in the right wall. Everything
sits at the same height as in Sipeed's case, so you move the boards and the original lid over.
The changes:

- **Ears**: two Technic holes 32 mm apart (4 LEGO units) at the USB end, through 8 mm of ear
  flush with the screen face. The case fits real LEGO Technic beams too.
- **No screw tabs** at the other end.
- **Side buttons** stand up from the screen end. Sipeed's hang from the lid end, which an FDM
  printer can't print, because the free end would start in mid-air. The tongue is also
  thinned to 1.15 mm so PLA can flex.
- **Screen from the back**: Sipeed's case takes the 17.6 x 31.0 mm screen in from the front,
  as a press fit in a window only 0.05 mm bigger; the room behind it is shorter than the screen.
  An FDM print can't hold that fit (the first try was too tight). Here the screen drops in from
  the back into a pocket with 0.2 mm per side and rests on a 0.4 mm lip at the front, which
  covers 0.5 mm of its dark border. The case is 0.4 mm deeper for the lip.
- **No snap ribs**: Sipeed's end walls have ribs that would block the screen on its way in. The
  lid holds the stack down.
- **FDM clearances**: 0.2 mm per side on the board cavity, the lid recess and the ports.

## Print

- PLA or PETG, 0.2 mm layers, 3 walls.
- **Plate**: lay it on its back face, the flat face the sensors sit against. No supports.
- **Case**: lay it on its **screen face**, the face the ears are flush with. No supports: the
  port openings and the button slots bridge, and the button bumps are chamfered underneath.

## Parts

- 6 x LEGO Technic pin (part 2780, the black friction pin), or 6 x `pin.stl`.
- The A010's boards and lid, out of Sipeed's case.

## Assemble

1. Move the A010 over. Everything goes in from the lid side: the screen first, face down onto
   the lip, then the main board on top of it, then the sensor board folded over on its ribbon.
   Put the original lid back in its recess; it holds the stack in. Use a few dots of glue or
   thin double-sided tape if it doesn't stay.

   The screen hangs off the main board by a short, thin flex at the button end, so handle the
   two as one piece. To take them out again, don't pull on the board: lift the lid and the
   sensor board away, then push the screen out from the front with a thumb, flat on its dark
   area (not on the strip of bare glass at the button end), so the screen and the board come
   out together.
2. Press two pins into the two holes underneath the plate, then press the plate onto the
   Cardputer's top edge: the pins go into its two LEGO holes.
3. **Unit Thermal**: two pins in the right-hand holes of the tall part. Push the unit on with its
   **label side against the plate** (the sensor window then faces away from you) and its Grove
   connector at the bottom. The Grove cable hangs down the back to the Grove port.
4. **A010**: two pins in the plate's other two holes, one on the left post and one just left of
   the Unit Thermal. Push the case on with its **screen facing you** and the USB end down. The
   ears go behind the plate, and the screen shows above it.
5. Plug in USB-C from below. The port sits behind the Cardputer's back face, so a straight
   cable hangs down the back (the model leaves a 12.5 x 7 mm plug 1.2 mm clear of the case).
   A right-angle cable that turns away from you works too.

![from the side](renders/assembly_side.png)

## A010 on the HAT port instead of USB

The A010's 4-pin UART plug (TX, RX, GND, 5V) can go to the Cardputer's 2x7 HAT socket on the top edge,
in front of the plate. The app (0.1.3+) looks there when no A010 is on USB: it switches the
port's 5 V on, finds the module's baud, moves it to 921600 and streams 50x50 at up to 15 fps.
Set `ZT_A010_BAUD` (for example 2000000 for 100x100) or `ZT_A010_HAT=0` to leave the port alone.

The socket's **back row** (the one nearer the plate), counting from the power-switch end:

| # | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Socket | 5V IN | GND | 5V OUT | SDA | SCL | TX (G14) | RX (G15) |
| M5 pin | 2 | 4 | 6 | 8 | 10 | 12 | 14 |
| A010 | **never** | GND | 5V | | | RX | TX |

- Power the Cardputer off before you plug wires into the socket.
- **Never use 5V IN** (the end next to the power switch): it feeds power *into* the Cardputer.
- TX goes to RX: the A010's TX wire goes to the socket's RX (G15), and its RX to TX (G14).
- If you don't know which wire of the lead is which: power the A010 over USB-C and measure
  against its GND wire. 5V reads about 5 V, and the A010's TX idles at about 3.3 V.
- M5 rates the port's 5 V output at under 500 mA; Sipeed rates the A010 at 0.5 A at most.
- The four wires run back under the plate through the notch between the Cardputer pins, then up
  to the A010's plug.

## Where the numbers come from

- CardputerZero: M5Stack's model, `M5_Hardware/Products/C154_CardputerZero/Structures`. Two LEGO
  holes on the top edge, 16 mm apart, centred, 4.06 mm from the back face; hexagonal, 4.22 mm across
  the flats. The plate stays 7.6 mm deep so it does not cover the top-edge vents.
- Unit Thermal (U016): M5Stack's model, `M5_Hardware/Products/U016_Unit_Thermal/Structures`.
  24 x 32 x 8 mm, LEGO holes 16 mm apart, 12 mm up from the connector end, open on the label side.
- MaixSense A010: Sipeed's STEP model of the case (dl.sipeed.com, `MaixSense/MaixSense_A010`),
  measured by slicing it. The case here is drawn from those measurements and does not contain
  Sipeed's geometry.
- The CardputerZero's hole measurements were first written up by
  [cardputer-zero-tracker](https://github.com/malonestar/cardputer-zero-tracker) (MIT).

To check a change against the models: download the three models, convert Sipeed's STEP to STL
(gmsh does it), then

    python3 sensor_mount.py --check CardputerZero.stl Unit_Thermal.stl A010_frame.stl

It reports any overlap between the printed parts, the Cardputer, the Unit Thermal and a USB-C
plug, whether the new case reaches into the room the A010's boards had in Sipeed's case, and
whether the screen can come in from the back.
