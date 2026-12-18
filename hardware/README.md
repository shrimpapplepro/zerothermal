# Sensor mount

Holds the MaixSense A010 depth camera and the M5Stack Unit Thermal side by side on the
CardputerZero's top edge, both looking away from you (the same way as the rear camera).
One printed part, no supports. **Not printed and tried yet**: the fit comes from the
manufacturers' 3D models (see below), checked for overlaps in software only.

![sensor side](renders/assembly_back.png) ![your side](renders/assembly_front.png)

| File | What |
| --- | --- |
| `sensor_mount.stl` | the mount (51 x 18.5 x 7.6 mm) |
| `pin.stl` | a printable LEGO Technic pin, if you have no real ones (print 4, standing up) |
| `sensor_mount.py` | the parametric source; every size is a constant at the top |

## Print

- PLA or PETG, 0.2 mm layers, 3 walls, 30%+ infill.
- Lay it on its **back face** (the flat face the sensors sit against) on the bed. No supports.

## Parts

- 4 x LEGO Technic pin (part 2780, the black friction pin), or 4 x `pin.stl`.
- 2 x M2.5 x 8 self-tapping screws (M2 x 8 also works) for the A010's tabs.

## Assemble

1. Press two pins into the two holes underneath, then press the mount onto the Cardputer's top
   edge: the pins go into its two LEGO holes. The face with the counterbored holes faces away from you.
2. Unit Thermal: press two pins into the counterbored holes on the tall part, then push the unit on
   with its **label side against the mount** (the sensor window then faces away from you) and its
   Grove connector at the bottom. The Grove cable hangs down the back to the Grove port.
3. A010: its tabs are flush with its **screen** face. Hold it lens away from you, tabs down, and put
   the tabs against the mount's back face (the same face the Unit Thermal sits on); fit the two screws
   through the tabs from that side. The body hangs behind the mount, beside the Unit Thermal, and its
   screen shows just above the mount, facing you.

## Where the numbers come from

- CardputerZero: M5Stack's model, `M5_Hardware/Products/C154_CardputerZero/Structures`. Two LEGO
  holes on the top edge, 16 mm apart, centred, 4.06 mm from the back face; hexagonal, 4.22 mm across
  the flats. The mount stays 7.6 mm deep so it does not cover the top-edge vents.
- Unit Thermal (U016): M5Stack's model, `M5_Hardware/Products/U016_Unit_Thermal/Structures`.
  24 x 32 x 8 mm, LEGO holes 16 mm apart, 12 mm up from the connector end, open on the label side.
- MaixSense A010: Sipeed's drawing and STEP model (dl.sipeed.com, `MaixSense/MaixSense_A010`).
  Body 23.25 x 34.68 x 10.5 mm, two tabs at one end with 3 mm holes 17.25 mm apart, flush with
  the screen face (the model's tab layer runs into the rim round the screen; Sipeed's product photo agrees).
- The CardputerZero's hole measurements were first written up by
  [cardputer-zero-tracker](https://github.com/malonestar/cardputer-zero-tracker) (MIT).

To check a change against the models: download the three models, convert Sipeed's STEP to STL, then

    python3 sensor_mount.py --check CardputerZero.stl Unit_Thermal.stl A010.stl
