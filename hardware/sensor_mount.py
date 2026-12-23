#!/usr/bin/env python3
"""Sensor mount for the CardputerZero, v2: a MaixSense A010 ToF camera and an M5Stack
Unit Thermal (MLX90640) side by side on the Cardputer's top edge, both looking away
from you (the way the rear camera looks). Everything is held by LEGO Technic pins.

Three printed parts:
  sensor_mount.stl  the plate. It stands on the top edge on two pins in the Cardputer's
                    LEGO holes; both sensors pin onto its back face.
  a010_case.stl     a new case for the A010's boards, in place of Sipeed's resin case:
                    the same inside, with Technic-hole ears in place of the screw tabs.
                    It mounts upright (screen and depth image the right way up), with
                    its USB-C end down: the port is behind the Cardputer's back face,
                    so the cable hangs straight down the back.
  pin.stl           a printable LEGO 2780 pin, if you have no real ones.

    python3 sensor_mount.py            # writes the three STLs
    python3 sensor_mount.py --check CardputerZero.stl Unit_Thermal.stl A010_frame.stl
                                       # also places M5's / Sipeed's models and reports
                                       # any overlap with the printed parts

Needs: pip install manifold3d trimesh numpy
Mount frame (mm): X across the Cardputer (0 = between its LEGO holes), Y up (0 = top
edge), Z toward you (0 = the Cardputer's back face).
Case frame: Sipeed's own model frame, so the two can be compared directly: X across,
Y from the old tab end (0) to the USB end (32.55), Z from Sipeed's screen face (-2; ours
has a 0.4 lip in front of it, so -2.4) to the
lid face (8.5).
"""
import sys

import numpy as np
import trimesh
from manifold3d import Manifold, Mesh

SEG = 48

# --------------------------------------------------------------- measurements
# CardputerZero (M5's model, C154): two LEGO holes on the top edge, 16 mm apart,
# centred, 4.06 mm from the back face; hexagonal, 4.22 across flats, ~7 deep.
# Top-edge vents start ~7.6 mm from the back.
CP0_PIN_X = (-8.0, 8.0)
CP0_PIN_Z = 4.06
VENT_Z = 7.6

# Technic pin holes (LEGO: 4.8 bore, 6.2 x 0.8 counterbore). Printers shrink
# holes; open these up if pins are too tight. 4.9 fits on the user's printer.
PIN_HOLE = 4.9
PIN_CB_D, PIN_CB_H = 6.3, 0.8

# M5Stack Unit Thermal (M5's model, U016): 24 x 32 x 8. LEGO holes 16 mm apart,
# 12.03 up from the connector end, open on the label face; sensor window on the
# other face, 24 mm up.
UNIT_W, UNIT_H, UNIT_D = 24.0, 32.0, 8.0
UNIT_PIN_DX = (3.93, 19.93)
UNIT_PIN_DY = 12.03

# MaixSense A010 with screen: Sipeed's case (STEP, case frame), measured by slicing it.
# Outside 23.25 x 34.65 x 10.5, corners R2.5, 0.5 chamfer on both faces (ours: 0.25 on the lid face).
A_X0, A_X1 = -2.1, 21.15
A_Y0, A_Y1 = -2.1, 32.55
SIP_FACE = -2.0                          # Sipeed's screen face
LIP_T = 0.4                              # ours adds a lip in front of it (see the screen below)
A_Z0, A_Z1 = SIP_FACE - LIP_T, 8.5
A_R = 2.5
A_CHAMFER = 0.5                          # screen face
A_CHAMFER_LID = 0.25                     # lid face: Sipeed's 0.5 leaves a 0.3 wall round the lid on FDM
# Screen: a 1.14in 135x240 panel, N114-2413THBIG01; modules like it are 17.6 x 31.0 x 1.56.
# Sipeed's case has a 2 mm deep window of 17.65 x 31.05 for it, 0.05 bigger, and the
# room behind is only 30.75 long: their screen is pressed in from the front. Ours goes
# in from the back into a pocket with clearance and rests on a 0.4 mm lip, so it can't
# fall out of the front and sits at the same height as in Sipeed's case (front at Z -2).
WIN = (0.6, -0.3, 18.25, 30.75)          # Sipeed's window
LCD_W, LCD_L = 17.6, 31.0
LCD_CLEAR = 0.2                          # per side
LIP = 0.5                                # the lip covers this much of the panel's edge (border is ~1.4)
# Inside: boards and LCD, Z 0 .. 7.5; then a 1 mm recess the lid sits in.
CAV = (-0.15, -0.15, 19.2, 30.6)
CAV_TOP = 7.5
LID = (-1.15, -1.15, 20.2, 31.6)
# Sipeed's end walls also carry snap ribs (X 5.45..13.6, Z 5.55..6.75, 0.6 deep). Ours
# has none: the screen has to pass them on the way in. The lid holds the stack down.
# USB end wall (Y 30.6..32.55): USB-C slot X 0.44..9.72 Z 0.94..4.48 (round ends);
# 4-pin UART opening X 11.4..19.1 Z 0..4.2.
USB = (0.44, 0.94, 9.72, 4.48)
UART = (11.4, 0.0, 19.1, 4.2)
# Side buttons: on each long side near the old tab end, a tongue in the wall presses a
# side switch. Sipeed's hangs from the lid end (can't be printed on FDM: its free end
# would start in mid-air), so ours stands up from the screen end instead.
BTN_Y = (3.12, 7.02)
BTN_Z = (0.6, 6.4)                       # hinge .. free end
BTN_SLOT = 0.6
BTN_T = 1.15                             # tongue thickness (wall is 1.95)
BTN_BUMP = 1.0                           # sticks out past the wall, like Sipeed's
# A Ø2 hole in the right wall (light pipe / LED), Y 12.68 Z 1.95.
LED = (12.68, 1.95, 2.0)

# FDM clearances (Sipeed's case is resin; ours prints a little tight)
CLEAR = 0.2                              # inside walls, per side
LID_CLEAR = 0.2                          # lid recess, per side
PORT_CLEAR = 0.2                         # USB / UART openings, per side

# Ears: Technic holes 32 mm apart (4 LEGO units), centred on the case, 4 up from the
# USB end, through 8 mm of ear (a LEGO beam's width) flush with the screen face.
EAR_DX = 16.0
EAR_FROM_END = 4.0
EAR_T = 8.0
EAR_R = 4.0
A_CX = (A_X0 + A_X1) / 2                 # 9.525

# --------------------------------------------------------------- layout (mount frame)
# A010 upright, screen toward you on the plate's back face, USB end down.
# Case -> mount: X = x + A_OX, Y = A_OY - y, Z = A_Z0 - z (screen face at Z 0).
A010_CX = -16.0                          # ear holes at X -32 and 0
A010_BOTTOM = 8.0                        # USB end; the window starts 1.8 above it
A_OX = A010_CX - A_CX
A_OY = A010_BOTTOM + A_Y1
EAR_Y = A010_BOTTOM + EAR_FROM_END       # 12
EAR_HOLES = [(A010_CX - EAR_DX, EAR_Y), (A010_CX + EAR_DX, EAR_Y)]

UNIT_LEFT = 6.04                         # where v1 had it: 2 mm clear of the right ear
UNIT_BOTTOM = 1.0
UNIT_PLATE_TOP = UNIT_BOTTOM + UNIT_PIN_DY + 5.5

PLATE_T = VENT_Z                         # plate Z 0 .. 7.6, stays off the vents
PLATE_X0 = A010_CX - EAR_DX - 4.5
PLATE_X1 = UNIT_LEFT + UNIT_W
BASE_TOP = 9.6                           # covers the CP0 pin sockets (8.4 deep); under
                                         # the A010 it stops below its screen window
EAR_POST_TOP = EAR_Y + 4.5
# For the A010 on the HAT port (UART + 5V on the socket in front of the plate, its plug at the
# back): a notch under the plate, between the Cardputer pins, so 4 wires pass under it.
WIRE_NOTCH = (-3.5, 3.5, 3.5)            # X from, X to, height
A010_BODY_X = (A_X0 + A_OX, A_X1 + A_OX)


def box(x0, y0, z0, x1, y1, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


def cyl_z(d, z0, z1, x, y):
    return Manifold.cylinder(z1 - z0, d / 2, quality=SEG).translate([x, y, z0])


def cyl_y(d, y0, y1, x, z):
    # a Z cylinder turned to run along +Y
    return Manifold.cylinder(y1 - y0, d / 2, quality=SEG).rotate([-90, 0, 0]).translate([x, y0, z])


def cyl_x(d, x0, x1, y, z):
    return Manifold.cylinder(x1 - x0, d / 2, quality=SEG).rotate([0, 90, 0]).translate([x0, y, z])


def rrect(x0, y0, x1, y1, r, z0, z1):
    """Rounded rectangle slab."""
    cs = [cyl_z(2 * r, z0, z1, x, y) for x in (x0 + r, x1 - r) for y in (y0 + r, y1 - r)]
    return Manifold.batch_hull(cs)


# --------------------------------------------------------------- A010 case (case frame)
def lcd_pocket():
    """The pocket the panel sits in, centred on Sipeed's window, with clearance."""
    cx, cy = (WIN[0] + WIN[2]) / 2, (WIN[1] + WIN[3]) / 2
    hw, hl = LCD_W / 2 + LCD_CLEAR, LCD_L / 2 + LCD_CLEAR
    return cx - hw, cy - hl, cx + hw, cy + hl


def cavity():
    """Sipeed's board room plus clearance, made long enough for the panel to come in from the back."""
    lx0, ly0, lx1, ly1 = lcd_pocket()
    return (min(CAV[0] - CLEAR, lx0), min(CAV[1] - CLEAR, ly0),
            max(CAV[2] + CLEAR, lx1), max(CAV[3] + CLEAR, ly1))


def a010_case():
    c, cl = A_CHAMFER, A_CHAMFER_LID
    body = Manifold.batch_hull([
        rrect(A_X0 + c, A_Y0 + c, A_X1 - c, A_Y1 - c, A_R - c, A_Z0, A_Z0 + 0.01),
        rrect(A_X0, A_Y0, A_X1, A_Y1, A_R, A_Z0 + c, A_Z1 - cl),
        rrect(A_X0 + cl, A_Y0 + cl, A_X1 - cl, A_Y1 - cl, A_R - cl, A_Z1 - 0.01, A_Z1),
    ])
    # ears: flush with the screen face, 8 deep, at the USB end
    ey = A_Y1 - EAR_FROM_END
    for sx in (-1, 1):
        hx = A_CX + sx * EAR_DX
        wall_x = A_X1 - 1.0 if sx > 0 else A_X0 + 1.0
        ear = Manifold.batch_hull([
            cyl_z(2 * EAR_R, A_Z0, A_Z0 + EAR_T, hx, ey),
            box(min(wall_x, hx), ey - EAR_R, A_Z0, max(wall_x, hx), A_Y1, A_Z0 + EAR_T),
        ])
        body += ear

    m = body
    # screen: the opening in the lip, then the pocket the panel sits in
    lx0, ly0, lx1, ly1 = lcd_pocket()
    m -= box(lx0 + LCD_CLEAR + LIP, ly0 + LCD_CLEAR + LIP, A_Z0 - 1,
             lx1 - LCD_CLEAR - LIP, ly1 - LCD_CLEAR - LIP, SIP_FACE + 0.01)
    m -= box(lx0, ly0, SIP_FACE, lx1, ly1, 0.01)
    # board cavity, long enough for the panel to pass, then the lid recess
    cx0, cy0, cx1, cy1 = cavity()
    m -= box(cx0, cy0, 0, cx1, cy1, CAV_TOP + 0.01)
    m -= box(min(LID[0] - LID_CLEAR, cx0), min(LID[1] - LID_CLEAR, cy0), CAV_TOP,
             max(LID[2] + LID_CLEAR, cx1), max(LID[3] + LID_CLEAR, cy1), A_Z1 + 1)
    # USB-C slot (round ends) and UART opening in the USB end wall
    x0, z0, x1, z1 = USB[0] - PORT_CLEAR, USB[1] - PORT_CLEAR, USB[2] + PORT_CLEAR, USB[3] + PORT_CLEAR
    r = (z1 - z0) / 2
    m -= Manifold.batch_hull([
        Manifold.cylinder(6, r, quality=SEG).rotate([-90, 0, 0]).translate([x, A_Y1 - 4, z0 + r])
        for x in (x0 + r, x1 - r)])
    m -= box(UART[0] - PORT_CLEAR, A_Y1 - 4, UART[1] - PORT_CLEAR, UART[2] + PORT_CLEAR, A_Y1 + 1,
             UART[3] + PORT_CLEAR)
    # side buttons: an upside-down U slot leaves a tongue standing on a hinge at BTN_Z[0]
    by0, by1 = BTN_Y
    bz0, bz1 = BTN_Z
    s = BTN_SLOT
    for inner, outer in ((cx1, A_X1), (cx0, A_X0)):
        lo, hi = min(inner, outer), max(inner, outer)
        cut = box(lo - 0.5, by0 - s, bz0, hi + 0.5, by0, bz1 + s)
        cut += box(lo - 0.5, by1, bz0, hi + 0.5, by1 + s, bz1 + s)
        cut += box(lo - 0.5, by0 - s, bz1, hi + 0.5, by1 + s, bz1 + s)
        m -= cut
        # thin the tongue from outside so PLA flexes; its inner face is the cavity wall
        sgn = 1 if outer > inner else -1
        t_out = inner + sgn * BTN_T
        t_lo, t_hi = sorted((t_out, outer + sgn * 0.5))
        m -= box(t_lo, by0, bz0 + 1.0, t_hi, by1, bz1 + 0.01)
        # the bump you press, near the free end, chamfered underneath (no overhang)
        tip = outer + sgn * BTN_BUMP
        bz_top, bz_bot = bz1 - 0.3, bz1 - 2.6
        pts = []
        for y in (by0 + 0.5, by1 - 0.5):
            pts += [(t_out - sgn * 0.2, y, bz_bot - (abs(tip - t_out) + 0.2)), (t_out - sgn * 0.2, y, bz_top),
                    (tip, y, bz_bot), (tip, y, bz_top)]
        m += Manifold.hull_points(pts)
    # LED hole, right wall
    m -= cyl_x(LED[2], cx1 - 0.1, A_X1 + 1, LED[0], LED[1])
    # Technic holes through the ears, counterbored on both faces like a LEGO beam
    for sx in (-1, 1):
        hx = A_CX + sx * EAR_DX
        m -= cyl_z(PIN_HOLE, A_Z0 - 1, A_Z0 + EAR_T + 1, hx, ey)
        m -= cyl_z(PIN_CB_D, A_Z0 - 1, A_Z0 + PIN_CB_H, hx, ey)
        m -= cyl_z(PIN_CB_D, A_Z0 + EAR_T - PIN_CB_H, A_Z0 + EAR_T + 1, hx, ey)
    return m


def case_to_mount(m):
    """Case frame -> mount frame: turned over (180 deg about X), screen face at Z 0."""
    return m.rotate([180, 0, 0]).translate([A_OX, A_OY, A_Z0])


def case_to_mount_np(p):
    p = np.asarray(p, float)
    return np.c_[p[:, 0] + A_OX, A_OY - p[:, 1], A_Z0 - p[:, 2]]


# --------------------------------------------------------------- plate (mount frame)
def mount():
    m = box(PLATE_X0, 0, 0, PLATE_X1, BASE_TOP, PLATE_T)
    m += box(PLATE_X0, 0, 0, A010_BODY_X[0], EAR_POST_TOP, PLATE_T)        # left ear post
    m += box(A010_BODY_X[1], 0, 0, PLATE_X1, UNIT_PLATE_TOP, PLATE_T)      # right ear + Unit Thermal
    # wire notch, open underneath, front to back
    m -= box(WIRE_NOTCH[0], -1, -1, WIRE_NOTCH[1], WIRE_NOTCH[2], PLATE_T + 1)
    # Technic pin sockets into the Cardputer (from below), counterbored at the edge
    for x in CP0_PIN_X:
        m -= cyl_y(PIN_HOLE, -1, 8.4, x, CP0_PIN_Z)
        m -= cyl_y(PIN_CB_D, -1, PIN_CB_H, x, CP0_PIN_Z)
    # through holes for the A010's ears and the Unit Thermal, counterbored both faces
    holes = list(EAR_HOLES) + [(UNIT_LEFT + dx, UNIT_BOTTOM + UNIT_PIN_DY) for dx in UNIT_PIN_DX]
    for x, y in holes:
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


def usb_plug():
    """Room a straight USB-C plug needs, mount frame: 12.5 x 7 overmold, 30 long down from the port."""
    cx = (USB[0] + USB[2]) / 2 + A_OX
    cz = A_Z0 - (USB[1] + USB[3]) / 2
    return box(cx - 6.25, A010_BOTTOM - 30, cz - 3.5, cx + 6.25, A010_BOTTOM - 0.05, cz + 3.5)


# --------------------------------------------------------------- export / check
def to_trimesh(m):
    mesh = m.to_mesh()
    return trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts))


def from_trimesh(t):
    return Manifold(Mesh(vert_properties=np.asarray(t.vertices, np.float32),
                         tri_verts=np.asarray(t.faces, np.uint32)))


def placed_models(cp0_stl, unit_stl, a010_stl):
    """M5's and Sipeed's models moved into the mount frame (their files hold several copies)."""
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

    out["Sipeed case"] = trimesh.load(a010_stl)   # stays in the case frame
    return out


def check(parts, models):
    ok = True

    def report(name, n, bad=None):
        nonlocal ok
        if n:
            ok = False
            print(f"  {name}: {n} samples overlap, around X {bad[:,0].min():.1f}..{bad[:,0].max():.1f} "
                  f"Y {bad[:,1].min():.1f}..{bad[:,1].max():.1f} Z {bad[:,2].min():.1f}..{bad[:,2].max():.1f}")
        else:
            print(f"  {name}: clear")

    def overlap(a, b, name):
        pts, _ = trimesh.sample.sample_surface(b, 60000, seed=1)
        ins = a.contains(pts)
        report(name, int(ins.sum()), pts[ins] if ins.any() else None)

    plate, case, plug = parts["plate"], parts["case_mount"], parts["plug"]
    cp0, unit = models["CardputerZero"], models["Unit Thermal"]
    overlap(plate, cp0, "plate vs CardputerZero")
    overlap(plate, unit, "plate vs Unit Thermal")
    overlap(plate, case, "plate vs A010 case")
    overlap(case, unit, "A010 case vs Unit Thermal")
    overlap(case, cp0, "A010 case vs CardputerZero")
    for name, other in (("CardputerZero", cp0), ("plate", plate), ("Unit Thermal", unit)):
        pts, _ = trimesh.sample.sample_surface(other, 80000, seed=2)
        ins = plug.contains(pts)
        report(f"USB-C plug vs {name}", int(ins.sum()), pts[ins] if ins.any() else None)

    # the boards' room: Sipeed's cavity minus Sipeed's own ribs must be free of our case
    sip = models["Sipeed case"]
    room = from_trimesh(to_trimesh(box(CAV[0], CAV[1], 0.05, CAV[2], CAV[3], CAV_TOP - 0.05)))
    room -= from_trimesh(sip)
    ours = parts["case_raw"]
    intr = (room ^ ours)
    vol = to_trimesh(intr).volume if not intr.is_empty() else 0.0
    print(f"  A010 case inside Sipeed's board room: {vol:.2f} mm3 (0 expected)")
    ok = ok and vol < 0.01
    # and the panel must be able to come in from the back: its outline swept from the lid
    # face down to the lip must not touch the case
    cx, cy = (WIN[0] + WIN[2]) / 2, (WIN[1] + WIN[3]) / 2
    panel = box(cx - LCD_W / 2, cy - LCD_L / 2, SIP_FACE, cx + LCD_W / 2, cy + LCD_L / 2, A_Z1 + 1)
    hit = ours ^ panel
    hv = to_trimesh(hit).volume if not hit.is_empty() else 0.0
    print(f"  screen panel's way in from the back: {hv:.2f} mm3 in the way (0 expected)")
    ok = ok and hv < 0.01
    return ok


def main():
    case_raw = a010_case()
    plate = mount()
    files = {"sensor_mount.stl": plate, "a010_case.stl": case_raw, "pin.stl": pin()}
    for name, m in files.items():
        t = to_trimesh(m)
        t.export(name)
        print(f"{name:17} {t.extents.round(1).tolist()} mm  watertight={t.is_watertight}  "
              f"volume={t.volume / 1000:.2f} cm3")
    if "--check" in sys.argv:
        args = [a for a in sys.argv[1:] if a != "--check"]
        models = placed_models(*args)
        # 0.02 off the plate: touching is not overlap
        parts = {"plate": to_trimesh(plate), "case_mount": to_trimesh(case_to_mount(case_raw).translate([0, 0, -0.02])),
                 "plug": to_trimesh(usb_plug()), "case_raw": case_raw}
        print("overlap check:")
        good = check(parts, models)
        asm = [models["CardputerZero"], models["Unit Thermal"], parts["plate"], parts["case_mount"]]
        trimesh.util.concatenate(asm).export("assembly_models.stl")
        print("all clear" if good else "OVERLAPS FOUND")


if __name__ == "__main__":
    main()
