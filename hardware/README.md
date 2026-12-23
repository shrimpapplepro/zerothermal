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
| `a010_case.stl` | the new A010 case (40 x 34.6 x 10.5 mm with its ears) |
| `pin.stl` | a printable LEGO Technic pin, if you have no real ones (print 6, standing up) |
| `sensor_mount.py` | the parametric source; every size is a constant at the top |

![case, screen face](renders/a010_case_screen.png) ![case, lid side](renders/a010_case_lid.png)
![case, USB end](renders/a010_case_usb.png)

## The A010 case

It has the same inside as Sipeed's resin case: the screen rim, the board cavity, the lid
recess, the snap ribs on the end walls, the USB-C and UART openings, the two side buttons and
the small hole in the right wall. You move the boards and the original lid over from the old
case. The changes:

- **Ears**: two Technic holes 32 mm apart (4 LEGO units) at the USB end, through 8 mm of ear
  flush with the screen face. The case fits real LEGO Technic beams too.
- **No screw tabs** at the other end.
- **Side buttons** stand up from the screen end. Sipeed's hang from the lid end, which an FDM
  printer can't print, because the free end would start in mid-air. The tongue is also
  thinned to 1.15 mm so PLA can flex.
- **FDM clearances**: 0.1 mm per side on the board cavity, 0.15 on the lid recess, 0.2 on the
  ports. The snap ribs are shallower (0.35 mm past Sipeed's wall, against 0.6) because PLA
  walls flex less than resin.

## Print

- PLA or PETG, 0.2 mm layers (0.12 for the case if you want the snap ribs crisp), 3 walls.
- **Plate**: lay it on its back face, the flat face the sensors sit against. No supports.
- **Case**: lay it on its **screen face**, the face the ears are flush with. No supports: the
  port openings and the button slots bridge, and the button bumps are chamfered underneath.

## Parts

- 6 x LEGO Technic pin (part 2780, the black friction pin), or 6 x `pin.stl`.
- The A010's boards and lid, out of Sipeed's case.

## Assemble

1. Move the A010 over. Put the boards in the new case the way they came out of the old one:
   screen against the rim, main board pressed down under the two snap ribs, and the sensor
   board folded over on its ribbon, under the lid. Put the original lid back in its recess. It
   was held in the old case, so use a few dots of glue or thin double-sided tape if it doesn't
   stay.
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
plug, and whether the new case reaches into the room the A010's boards had in Sipeed's case.
