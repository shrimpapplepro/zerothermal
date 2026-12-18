#!/usr/bin/env python3
"""Sensor mount for the CardputerZero: a MaixSense A010 ToF camera and an M5Stack
Unit Thermal (MLX90640) side by side on the Cardputer's top edge, both looking
away from you (the way the rear camera looks).

One printed part, flat on both faces: print it lying on its back face (the face
the sensors sit on), no supports. It stands on the top edge, held by two LEGO
Technic pins in the Cardputer's two LEGO holes. The A010 screws on through its two tabs (M2.5 self-tapping, or M2);
the plate stops under its body, so its screen stays clear whichever face the tabs
sit on: they are flush with its screen face, so the body hangs behind the plate,
lens away from you, screen just above the plate facing you. The Unit Thermal fits
on with two more Technic pins in its LEGO holes, label side against the plate.

    python3 sensor_mount.py            # writes sensor_mount.stl and pin.stl
    python3 sensor_mount.py --check CardputerZero.stl Unit_Thermal.stl A010.stl
                                       # also places M5's / Sipeed's models and
                                       # reports any overlap with the mount

Needs: pip install manifold3d trimesh numpy
Frame (mm): X across the Cardputer (0 = between its LEGO holes), Y up (0 = top
edge), Z toward you (0 = the Cardputer's back face).
"""
import sys

import numpy as np
import trimesh
from manifold3d import Manifold

# --------------------------------------------------------------- measurements
# CardputerZero (M5's model, C154): two LEGO holes on the top edge, 16 mm apart,
# centred, 4.06 mm from the back face; hexagonal, 4.22 across flats, ~7 deep.
# Top-edge vents start ~7.6 mm from the back. Rear camera centred, ~6.3 mm below
# the top edge.
CP0_PIN_X = (-8.0, 8.0)
CP0_PIN_Z = 4.06
VENT_Z = 7.6

# Technic pin holes (LEGO: 4.8 bore, 6.2 x 0.8 counterbore). Printers shrink
# holes; open these up if pins are too tight.
PIN_HOLE = 4.9
PIN_CB_D, PIN_CB_H = 6.3, 0.8

# MaixSense A010 (Sipeed STEP): body 23.25 x 34.68 x 10.5, plus a 0.5 mm strip on
# the tab end; two 2 mm tabs at that end, holes Ø3 17.25 apart, 2.37 below the
# lowest point of the body; side latches stick out ~1 mm each side.
A010_W, A010_H, A010_D = 23.25, 34.68, 10.5
A010_HOLE_DX = (2.96, 20.21)   # from the body's left edge
A010_HOLE_DY = 2.37            # below the body's lowest point
SCREW_PILOT = 2.2              # M2.5 self-tapping into plastic

# M5Stack Unit Thermal (M5's model, U016): 24 x 32 x 8. LEGO holes 16 mm apart,
# 12.03 up from the connector end, open on the label face; sensor window on the
# other face, 24 mm up.
UNIT_W, UNIT_H, UNIT_D = 24.0, 32.0, 8.0
UNIT_PIN_DX = (3.93, 19.93)
UNIT_PIN_DY = 12.03

# --------------------------------------------------------------- layout
GAP = 2.0
A010_LEFT = -20.21                     # puts its right tab hole at X = 0, between the CP0 pins
A010_BOTTOM = 8.0                      # body bottom; the plate under it stops here
UNIT_LEFT = A010_LEFT + A010_W + 1.0 + GAP   # +1: the A010's side latch
UNIT_BOTTOM = 1.0

PLATE_T = VENT_Z                       # plate Z 0 .. 7.6, stays off the vents
PLATE_X0 = A010_LEFT - 1.0
PLATE_X1 = UNIT_LEFT + UNIT_W
UNIT_PLATE_TOP = UNIT_BOTTOM + UNIT_PIN_DY + 5.5
SEG = 48


def box(x0, y0, z0, x1, y1, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


def cyl_z(d, z0, z1, x, y):
    return Manifold.cylinder(z1 - z0, d / 2, quality=SEG).translate([x, y, z0])


def cyl_y(d, y0, y1, x, z):
    # a Z cylinder turned to run along +Y
    return Manifold.cylinder(y1 - y0, d / 2, quality=SEG).rotate([-90, 0, 0]).translate([x, y0, z])


def mount():
    m = box(PLATE_X0, 0, 0, PLATE_X1, A010_BOTTOM, PLATE_T)
    m += box(UNIT_LEFT - 0.5, 0, 0, PLATE_X1, UNIT_PLATE_TOP, PLATE_T)
    # Technic pin sockets into the Cardputer (from below), counterbored at the edge
    for x in CP0_PIN_X:
        m -= cyl_y(PIN_HOLE, -1, 8.4, x, CP0_PIN_Z)
        m -= cyl_y(PIN_CB_D, -1, PIN_CB_H, x, CP0_PIN_Z)
    # A010 tab screws
    for dx in A010_HOLE_DX:
        m -= cyl_z(SCREW_PILOT, -1, PLATE_T + 1, A010_LEFT + dx, A010_BOTTOM - A010_HOLE_DY)
    # Unit Thermal pins, counterbored on the face the unit sits on
    for dx in UNIT_PIN_DX:
        x, y = UNIT_LEFT + dx, UNIT_BOTTOM + UNIT_PIN_DY
        m -= cyl_z(PIN_HOLE, -1, PLATE_T + 1, x, y)
        m -= cyl_z(PIN_CB_D, -1, PIN_CB_H, x, y)
        m -= cyl_z(PIN_CB_D, PLATE_T - PIN_CB_H, PLATE_T + 1, x, y)
    return m


def pin():
    """A printable stand-in for a LEGO 2780 pin: 15.6 long, slotted ends, a collar in the middle.
    Print standing up. Real LEGO pins are better if you have them."""
    half, r, total = 7.4, 4.75 / 2, 15.6
    p = Manifold.cylinder(total, r, quality=SEG)
    p += Manifold.cylinder(0.8, 5.8 / 2, quality=SEG).translate([0, 0, half])
    for z0 in (-1.0, total - 5.0):  # a slot 5 deep at each end, so the halves can flex
        p -= Manifold.cube([0.9, 6, 6]).translate([-0.45, -3, z0])
    # chamfered tips
    env = Manifold.cylinder(0.6, r - 0.5, r, quality=SEG)
    env += Manifold.cylinder(total - 1.2, 3.0, quality=SEG).translate([0, 0, 0.6])
    env += Manifold.cylinder(0.6, r, r - 0.5, quality=SEG).translate([0, 0, total - 0.6])
    return p ^ env


def to_trimesh(m):
    mesh = m.to_mesh()
    return trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts))


def placed_models(cp0_stl, unit_stl, a010_stl):
    """M5's and Sipeed's models moved into the mount's frame (their files hold several copies)."""
    out = {}
    cp = trimesh.load(cp0_stl)
    parts = cp.split(only_watertight=False)
    pair = trimesh.util.concatenate([p for p in parts if p.bounds[0][0] < -90 and p.extents[0] > 80])
    pair.apply_translation([56.26, -59.0, 23.25])
    out["CardputerZero"] = pair

    ut = trimesh.load(unit_stl)
    parts = ut.split(only_watertight=False)
    unit = trimesh.util.concatenate([p for p in parts if abs(p.bounds[0][0] - 460.1) < 0.3])
    unit.apply_translation([-unit.bounds[0][0] + UNIT_LEFT, -unit.bounds[0][1] + UNIT_BOTTOM, -8.02])
    out["Unit Thermal"] = unit  # label face (z 8) on the plate at Z 0 (0.02 gap: touching is not overlap)

    a = trimesh.load(a010_stl)
    # Sipeed's frame: body x -2.1..21.15, y -2.6..32.58; the tabs (y < -2.6) and a rim
    # round the screen are the layer z -2..0, so the tabs are flush with the screen face
    # (Sipeed's product photo agrees). Turn it round (180 deg about Y): screen face on the
    # plate's back face at Z 0, facing you; lens face at Z -10.5, facing away.
    a.apply_transform(trimesh.transformations.rotation_matrix(np.pi, [0, 1, 0]))
    a.apply_translation([A010_LEFT + 21.15, A010_BOTTOM + 2.6, -2.0 - 0.02])
    out["A010"] = a
    return out


def check(m, models):
    mt = to_trimesh(m)
    ok = True
    for name, other in models.items():
        # sample the other model's surface and test points against the mount
        pts, _ = trimesh.sample.sample_surface(other, 60000, seed=1)
        inside = mt.contains(pts)
        n = int(inside.sum())
        if n:
            ok = False
            bad = pts[inside]
            print(f"  {name}: {n} surface samples inside the mount, around "
                  f"X {bad[:,0].min():.1f}..{bad[:,0].max():.1f} Y {bad[:,1].min():.1f}..{bad[:,1].max():.1f} "
                  f"Z {bad[:,2].min():.1f}..{bad[:,2].max():.1f}")
        else:
            print(f"  {name}: clear")
    return ok


def main():
    m = mount()
    t = to_trimesh(m)
    t.export("sensor_mount.stl")
    pm = to_trimesh(pin())
    pm.export("pin.stl")
    print(f"sensor_mount.stl  {t.extents.round(1).tolist()} mm  watertight={t.is_watertight}  "
          f"volume={t.volume / 1000:.1f} cm3")
    print(f"pin.stl           {pm.extents.round(1).tolist()} mm  watertight={pm.is_watertight}")
    if "--check" in sys.argv:
        files = [a for a in sys.argv[1:] if a != "--check"]
        models = placed_models(*files)
        print("overlap check:")
        good = check(m, models)
        trimesh.util.concatenate(list(models.values())).export("assembly_models.stl")
        print("all clear" if good else "OVERLAPS FOUND")


if __name__ == "__main__":
    main()
