#!/usr/bin/env python3
"""
CYD-EYE-OF-RA Phase 1 — Parametric 3D-Printable Handheld Enclosure Generator
Target Hardware:
  - ESP32-2432S028R (CYD 2.8", 86.0 x 50.0 x 1.6 mm PCB, 57.6 x 43.2 mm active LCD)
  - 3.7V LiPo Battery (~500-600 mAh pouch, up to 47 x 35 x 12.8 mm bay)
  - TP4056 USB-C Charger (with protection, 28.0 x 17.3 x 4.2 mm)
  - MT3608 DC-DC 5V Boost Converter (37.0 x 17.3 x 11.5 mm)
  - Mini Slide Switch (3-Pin SPDT, SS12D00/SS12F15 ~8.6 x 4.2 x 4.0 mm)
  - 4 x M3x16mm screws (inserted from rear counterbores)

Coordinate System (Global Assembly, Right-Handed, mm):
  +X: Front-Left (WROOM antenna, x=0) -> Front-Right (USB1/P1, x=86)
  +Y: Front-Bottom (TF microSD, y=0)  -> Front-Top (BOOT/RESET, y=50)
  +Z: Back (-21.8) -> CYD PCB (0..1.6) -> Front LCD (1.6..5.4) -> Front Face (+7.6)

Requires: manifold3d, numpy
"""

from __future__ import annotations

import json
import math
import struct
from pathlib import Path
from typing import Iterable, Tuple

import manifold3d as m
import numpy as np

# ==============================================================================
# PARAMETRIC DIMENSIONS (all units in millimeters)
# Edit values here to adapt for slightly different switches, batteries, or printers.
# ==============================================================================
PARAMS = {
    # Outer case envelope (102.0 x 67.0 x 29.4 mm)
    "x_min": -4.5,
    "x_max": 97.5,
    "y_min": -8.5,
    "y_max": 58.5,
    "z_back": -21.8,
    "z_floor": -19.6,       # 2.2 mm solid back floor
    "z_mid_bot": -6.8,      # 12.8 mm clear rear power bay (-19.6 .. -6.8)
    "z_mid_top": -5.2,      # 1.6 mm solid Mid-Guard electrical isolation plate
    "z_seam": 0.0,          # CYD PCB back surface & Front/Back mating plane
    "z_pcb_top": 1.6,       # CYD PCB front surface
    "z_tft_pocket": 5.8,    # 0.4 mm air gap above 5.4 mm resistive touch glass!
    "z_front": 7.6,         # 1.8 mm front bezel faceplate thickness
    "corner_r": 4.0,

    # Outer wall thicknesses
    "wall_left": 2.4,       # x = -4.5 .. -2.1
    "wall_right": 3.0,      # x = 94.5 .. 97.5
    "wall_bot": 2.4,        # y = -8.5 .. -6.1
    "wall_top": 3.0,        # y = 55.5 .. 58.5

    # 4 corner M3 screw bosses (outside CYD PCB y in [0, 50])
    "screw_xy": [
        (4.0, -3.5),
        (89.5, -3.5),
        (4.0, 53.5),
        (89.5, 53.5),
    ],
    "m3_lower_boss_d": 9.2,     # Back shell lower column OD (z = -21.8 .. -6.8)
    "m3_upper_boss_d": 6.0,     # Mid-guard collar & Front bezel boss OD
    "m3_cbore_d": 6.0,          # Counterbore diameter for M3 head (2.0 mm wall left!)
    "m3_cbore_z_top": -11.0,    # Head seat Z -> M3x16 reaches z = +5.0 inside bezel
    "m3_clear_d": 3.4,          # Clearance bore through Back Shell & Mid-Guard
    "m3_pilot_d": 2.60,         # Self-tapping pilot bore inside Front Bezel
    "m3_pilot_z_top": 6.0,      # Leaves 1.6 mm solid front face above blind hole

    # CYD 2.8" ESP32-2432S028R verified landmarks
    "cyd_w": 86.0,
    "cyd_h": 50.0,
    "pcb_tol": 0.35,            # Per-side XY pocket tolerance
    # Off-center active display window (11.0 mm from WROOM left, 17.4 mm from USB right)
    "win_x0": 10.3,
    "win_x1": 69.3,             # 59.0 mm wide (+0.7 mm margin around 57.6 mm active)
    "win_y0": 2.7,
    "win_y1": 47.3,             # 44.6 mm tall (+0.7 mm margin around 43.2 mm active)
    "win_chamfer": 1.8,         # 45 deg outward chamfer on front face

    # TFT glass/frame pocket (70 x 50 x 3.8 mm + clearance)
    "tft_x0": 6.8,
    "tft_x1": 78.2,
    "tft_y0": -0.4,
    "tft_y1": 50.4,

    # Rear CYD ports & buttons (supports CYD-2USB: USB-C + Micro-USB, and 1-USB CYD)
    "dual_usb_y0": 7.5,         # Right-edge Dual-USB continuous bay (35.0 mm wide, clears USB-C + Micro-USB)
    "dual_usb_y1": 42.5,
    "dual_usb_z0": -5.8,        # 8.0 mm tall overmold clearance straddling z=0 seam (0 supports!)
    "dual_usb_z1": 2.2,
    "tf_x": 48.0,               # CYD microSD center X (bottom wall y = 0..-0.6)
    "reset_xy": (8.1, 45.5),
    "boot_xy": (12.3, 45.3),

    # Phase 1 Power Components (in Back Shell floor z = -19.6)
    "lipo_x0": -1.0,
    "lipo_x1": 46.0,
    "lipo_y0": 3.0,
    "lipo_y1": 38.0,

    "tp4056_x0": 64.0,
    "tp4056_x1": 94.5,
    "tp4056_y0": 28.0,
    "tp4056_y1": 46.4,
    "tp4056_usbc_y": 37.2,
    "tp4056_usbc_z": -17.2,
    "tp4056_led_xy": (83.0, 37.2),

    "mt3608_x0": 52.0,
    "mt3608_x1": 91.5,
    "mt3608_y0": 4.0,
    "mt3608_y1": 22.4,

    # Mini Slide Switch (3-Pin SPDT, SS12D00/SS12F15) on Top Wall
    "sw_x": 55.0,
    "sw_body_w": 9.2,           # X pocket width
    "sw_body_d": 4.6,           # Y pocket depth inside y_top_inner=55.5
    "sw_slot_w": 6.8,           # Exterior toggle cutout width
    "sw_slot_h": 3.6,           # Exterior toggle cutout height (Z)
    "sw_slot_z_bot": -18.8,

    # Mid-Guard clearance inside Back Shell cavity
    "mid_xy_clear": 0.25,
}


# ==============================================================================
# GEOMETRY HELPERS
# ==============================================================================
def box(x0: float, x1: float, y0: float, y1: float, z0: float, z1: float) -> m.Manifold:
    """Axis-aligned solid box [x0,x1] x [y0,y1] x [z0,z1]."""
    assert x1 > x0 and y1 > y0 and z1 > z0, f"Invalid box: {x0},{x1} {y0},{y1} {z0},{z1}"
    return m.Manifold.cube([x1 - x0, y1 - y0, z1 - z0], center=False).translate([x0, y0, z0])


def cyl(cx: float, cy: float, z0: float, z1: float, d: float, segs: int = 36) -> m.Manifold:
    """Vertical cylinder centered at (cx, cy) from z0 to z1 with diameter d."""
    assert z1 > z0 and d > 0
    return m.Manifold.cylinder(z1 - z0, d / 2.0, d / 2.0, circular_segments=segs, center=False).translate([cx, cy, z0])


def rounded_box(
    x0: float, x1: float, y0: float, y1: float, z0: float, z1: float, r: float, segs: int = 24
) -> m.Manifold:
    """Vertical prism with rounded XY corners of radius r."""
    if r <= 0:
        return box(x0, x1, y0, y1, z0, z1)
    assert (x1 - x0) > 2 * r and (y1 - y0) > 2 * r
    c1 = cyl(x0 + r, y0 + r, z0, z1, 2 * r, segs=segs)
    c2 = cyl(x1 - r, y0 + r, z0, z1, 2 * r, segs=segs)
    c3 = cyl(x1 - r, y1 - r, z0, z1, 2 * r, segs=segs)
    c4 = cyl(x0 + r, y1 - r, z0, z1, 2 * r, segs=segs)
    return m.Manifold.hull(m.Manifold.batch_boolean([c1, c2, c3, c4], m.OpType.Add))


def union_all(parts: Iterable[m.Manifold]) -> m.Manifold:
    plist = list(parts)
    if not plist:
        return m.Manifold()
    if len(plist) == 1:
        return plist[0]
    return m.Manifold.batch_boolean(plist, m.OpType.Add)


def build_eye_of_ra_emblem(cx: float, cy: float, z0: float, z1: float) -> m.Manifold:
    """Clean, print-safe geometric Eye of Ra emblem (no tiny floating islands) for front bezel."""
    parts = []
    # Stylized almond outer eye outline (upper & lower chevrons + diamond iris)
    eye_w = 14.0
    eye_h = 6.2
    stroke = 1.15
    # Four diagonal segments forming a crisp geometric eye diamond
    pts = [
        (cx - eye_w / 2, cy),
        (cx, cy + eye_h / 2),
        (cx + eye_w / 2, cy),
        (cx, cy - eye_h / 2),
    ]
    for i in range(4):
        ax, ay = pts[i]
        bx, by = pts[(i + 1) % 4]
        seg = m.Manifold.hull(
            union_all([
                cyl(ax, ay, z0, z1, stroke, segs=16),
                cyl(bx, by, z0, z1, stroke, segs=16),
            ])
        )
        parts.append(seg)
    # Central iris circle
    parts.append(cyl(cx, cy, z0, z1, 3.0, segs=24))
    # Iconic Eye of Ra vertical teardrop + angled brow bar
    parts.append(
        m.Manifold.hull(
            union_all([
                cyl(cx, cy - 3.6, z0, z1, stroke, segs=16),
                cyl(cx, cy - 8.2, z0, z1, stroke, segs=16),
            ])
        )
    )
    parts.append(
        m.Manifold.hull(
            union_all([
                cyl(cx - 2.6, cy - 3.5, z0, z1, stroke, segs=16),
                cyl(cx - 5.2, cy - 7.4, z0, z1, stroke, segs=16),
            ])
        )
    )
    # Minimalist top eyebrow bar
    parts.append(
        m.Manifold.hull(
            union_all([
                cyl(cx - 6.2, cy + 4.8, z0, z1, stroke, segs=16),
                cyl(cx + 6.2, cy + 4.8, z0, z1, stroke, segs=16),
            ])
        )
    )
    # Subtle horizontal accent bars below emblem
    parts.append(box(cx - 6.0, cx + 6.0, cy - 11.4, cy - 10.3, z0, z1))
    parts.append(box(cx - 4.0, cx + 4.0, cy - 13.4, cy - 12.4, z0, z1))
    return union_all(parts)


# ==============================================================================
# PART 1: FRONT BEZEL (z in [0.0, +7.6], prints upside-down on z=+7.6 face)
# ==============================================================================
def build_front_bezel() -> m.Manifold:
    p = PARAMS
    x0, x1 = p["x_min"], p["x_max"]
    y0, y1 = p["y_min"], p["y_max"]
    z0, z1 = p["z_seam"], p["z_front"]

    body = rounded_box(x0, x1, y0, y1, z0, z1, p["corner_r"])

    cuts = []

    # 1. CYD PCB pocket (z = 0.0 .. 1.6) + per-side clearance
    tol = p["pcb_tol"]
    cuts.append(box(-tol, p["cyd_w"] + tol, -tol, p["cyd_h"] + tol, -0.2, p["z_pcb_top"]))

    # 2. Left ESP-WROOM-32 antenna relief (z = 0.0 .. 1.6, x = -1.6 .. 0)
    cuts.append(box(-1.6, 0.2, 14.5, 35.5, -0.2, p["z_pcb_top"]))

    # 3. Right internal P1/Dual-USB bay clearance (z = 0.0 .. 1.6, x = 85.8 .. 94.5, y = 7.0 .. 43.0)
    cuts.append(box(p["cyd_w"] - 0.2, x1 - p["wall_right"], 7.0, 43.0, -0.2, p["z_pcb_top"]))

    # 4. TFT glass/frame pocket (z = 1.6 .. 5.8) — leaves 0.4 mm air gap over 5.4 mm touch screen!
    #    Note: clamping ledges remain strictly on bare yellow PCB margins:
    #      Left bare margin:  x in [-0.35, 6.8]
    #      Right bare margin: x in [78.2, 86.35]
    cuts.append(box(p["tft_x0"], p["tft_x1"], p["tft_y0"], p["tft_y1"], p["z_pcb_top"] - 0.05, p["z_tft_pocket"]))

    # 5. Active LCD viewing aperture (z = 5.75 .. 7.6) with 45 deg outward chamfer
    ch = p["win_chamfer"]
    win_inner = box(p["win_x0"], p["win_x1"], p["win_y0"], p["win_y1"], p["z_tft_pocket"] - 0.1, p["z_tft_pocket"] + 0.02)
    win_outer = box(p["win_x0"] - ch, p["win_x1"] + ch, p["win_y0"] - ch, p["win_y1"] + ch, z1 - 0.02, z1 + 0.2)
    cuts.append(m.Manifold.hull(union_all([win_inner, win_outer])))

    # 6. Upper half of Right-Wall CYD-2USB Dual-USB overmold bay (USB-C + Micro-USB, z = 0.0 .. +2.2)
    #    Opens cleanly at Front Bezel's print-top (z=0.0) -> 0 supports!
    cuts.append(box(88.5, x1 + 1.0, p["dual_usb_y0"], p["dual_usb_y1"], -0.2, p["dual_usb_z1"]))

    # 7. Upper half of Bottom-Wall TF microSD card slot & ergonomic thumb-scoop (z = 0.0 .. +2.2)
    tf_x = p["tf_x"]
    cuts.append(box(tf_x - 8.75, tf_x + 8.75, y0 - 1.0, 0.5, -0.2, 0.8))
    cuts.append(box(tf_x - 12.0, tf_x + 12.0, y0 - 1.0, -1.8, -0.2, 2.2))

    # 8. 4 x M3 self-tapping pilot blind bores (Ø 2.60 mm, z = 0.0 .. +6.0)
    for sx, sy in p["screw_xy"]:
        cuts.append(cyl(sx, sy, -0.2, p["m3_pilot_z_top"], p["m3_pilot_d"], segs=32))

    # 9. Shallow debossed Eye of Ra emblem on the wider right front bezel strip (x in [72.5, 93.0])
    emblem = build_eye_of_ra_emblem(cx=83.2, cy=27.5, z0=z1 - 0.55, z1=z1 + 0.2)
    cuts.append(emblem)

    bezel = body - union_all(cuts)
    return bezel


# ==============================================================================
# PART 2: MID-GUARD ISOLATION TRAY (z in [-6.8, 0.0], prints flat on z=-6.8)
# ==============================================================================
def build_mid_guard() -> m.Manifold:
    p = PARAMS
    clr = p["mid_xy_clear"]
    ix0 = p["x_min"] + p["wall_left"] + clr       # -1.85
    ix1 = p["x_max"] - p["wall_right"] - clr      # 94.25
    iy0 = p["y_min"] + p["wall_bot"] + clr        # -5.85
    iy1 = p["y_max"] - p["wall_top"] - clr        # 55.25

    z_bot = p["z_mid_bot"]  # -6.8
    z_top = p["z_mid_top"]  # -5.2
    z_pcb = p["z_seam"]     #  0.0

    # Base isolation plate (1.6 mm thick)
    plate = rounded_box(ix0, ix1, iy0, iy1, z_bot, z_top, r=1.8)

    adds = [plate]

    # 1. 4 corner M3 spacer collars (z = -5.2 .. 0.0, Ø 6.0 mm -> R=3.0, clear of CYD y in [-0.35, 50.35])
    for sx, sy in p["screw_xy"]:
        adds.append(cyl(sx, sy, z_bot, z_pcb, p["m3_upper_boss_d"], segs=36))

    # 2. 4 CYD underside PCB support pads (z = -5.2 .. 0.0) resting strictly on bare outer PCB margins
    #    Clear of WROOM antenna (y in [15.8, 33.8]), RESET/BOOT, and full CYD-2USB right zone (y in [7.0, 43.0])
    adds.append(box(0.2, 5.2, 0.8, 14.0, z_top - 0.1, z_pcb))    # Left-Bottom
    adds.append(box(0.2, 5.2, 35.5, 49.2, z_top - 0.1, z_pcb))   # Left-Top
    adds.append(box(80.8, 85.8, 0.8, 7.0, z_top - 0.1, z_pcb))   # Right-Bottom
    adds.append(box(80.8, 85.8, 43.0, 49.2, z_top - 0.1, z_pcb)) # Right-Top

    # Small guide collars around RESET & BOOT pinholes on Mid-Guard (stays <= -5.2 so clears 4.8 mm buttons!)
    solid = union_all(adds)

    cuts = []

    # 1. 4 corner M3 clearance holes (Ø 3.4 mm)
    for sx, sy in p["screw_xy"]:
        cuts.append(cyl(sx, sy, z_bot - 0.5, z_pcb + 0.5, p["m3_clear_d"], segs=32))

    # 2. Right CYD-2USB & P1 wire pass-through bay:
    #    - Upper right (y=25.0..43.0): full Z through-cut for edge-mounted P1 wires + upper USB port
    cuts.append(box(85.5, ix1 + 0.5, 25.0, 43.0, z_bot - 0.5, z_pcb + 0.5))
    #    - Inward P1 wire drop slot (x=79.5..86.0, y=22.8..27.6) directly over gap between MT3608 & TP4056
    cuts.append(box(79.5, 86.0, 22.8, 27.6, z_bot - 0.5, z_pcb + 0.5))
    # 3. Lower right Dual-USB overmold clearance step (y=7.2..25.0, z=-5.8..0.0):
    #    Keeps a 1.0 mm floor (z=-6.8..-5.8) intact underneath as a clean dust shield above MT3608!
    cuts.append(box(88.2, ix1 + 0.5, 7.2, 25.0, p["dual_usb_z0"], z_pcb + 0.5))

    # 4. Bottom TF microSD card & thumb-scoop clearance notch
    tf_x = p["tf_x"]
    cuts.append(box(tf_x - 12.5, tf_x + 12.5, iy0 - 0.5, 4.5, z_bot - 0.5, z_pcb + 0.5))

    # 5. RESET & BOOT stylus guide holes (Ø 3.2 mm, concentric with Back Shell guide tubes)
    for bx, by in (p["reset_xy"], p["boot_xy"]):
        cuts.append(cyl(bx, by, z_bot - 0.5, z_top + 0.5, 3.2, segs=28))

    # 6. Top slide switch upper clearance notch (just in case tall switch actuator/wires rise above -6.8)
    sw_x = p["sw_x"]
    cuts.append(box(sw_x - 5.2, sw_x + 5.2, 50.5, iy1 + 0.5, z_bot - 0.5, z_top + 0.5))

    # 7. Passive thermal ventilation slots over MT3608 / ESP32 area (away from LiPo)
    for i in range(4):
        vy = 10.0 + i * 4.5
        cuts.append(rounded_box(58.0, 76.0, vy, vy + 2.0, z_bot - 0.5, z_top + 0.5, r=0.8, segs=12))

    return solid - union_all(cuts)


# ==============================================================================
# PART 3: BACK POWER & BATTERY SHELL (z in [-21.8, 0.0], prints flat on z=-21.8)
# ==============================================================================
def build_back_shell() -> m.Manifold:
    p = PARAMS
    x0, x1 = p["x_min"], p["x_max"]
    y0, y1 = p["y_min"], p["y_max"]
    z_back = p["z_back"]       # -21.8
    z_flr = p["z_floor"]       # -19.6
    z_mid = p["z_mid_bot"]     # -6.8
    z_seam = p["z_seam"]       #  0.0

    # Inner cavity XY bounds
    cx0 = x0 + p["wall_left"]   # -2.1
    cx1 = x1 - p["wall_right"]  # 94.5
    cy0 = y0 + p["wall_bot"]    # -6.1
    cy1 = y1 - p["wall_top"]    # 55.5

    outer = rounded_box(x0, x1, y0, y1, z_back, z_seam, p["corner_r"])
    inner_cavity = rounded_box(cx0, cx1, cy0, cy1, z_flr, z_seam + 0.5, r=2.0)
    shell = outer - inner_cavity

    adds = [shell]

    # 1. 4 lower M3 corner boss columns (z = -21.8 .. -6.8, Ø 9.2 mm, clipped to outer envelope)
    boss_cols = []
    for sx, sy in p["screw_xy"]:
        boss_cols.append(cyl(sx, sy, z_back, z_mid, p["m3_lower_boss_d"], segs=36))
    adds.append(union_all(boss_cols) ^ outer)  # intersection with outer keeps flush exterior

    # 2. RESET & BOOT pinhole guide tubes (z = -21.8 .. -6.8, OD 5.2 mm -> twin peanut guide tower)
    for bx, by in (p["reset_xy"], p["boot_xy"]):
        adds.append(cyl(bx, by, z_back, z_mid, 5.2, segs=28))

    # 3. LiPo Battery Bay (x in [-1.0, 46.0], y in [3.0, 38.0]) + Protective Firewall Rib
    #    Continuous smooth 2.2 mm thick x 5.0 mm tall firewall separating LiPo from PCBs!
    rib_h = 5.0
    adds.append(box(p["lipo_x1"], p["lipo_x1"] + 2.2, 1.5, p["lipo_y1"] + 1.8, z_flr - 0.1, z_flr + rib_h))  # Right firewall
    adds.append(box(10.0, p["lipo_x1"] + 2.2, p["lipo_y0"] - 2.0, p["lipo_y0"], z_flr - 0.1, z_flr + 3.2))   # Bottom rail (clear BL boss)
    adds.append(box(0.0, 39.0, p["lipo_y1"], p["lipo_y1"] + 2.0, z_flr - 0.1, z_flr + 3.2))                  # Top rail (7 mm wire notch x=39..46)

    # 4. TP4056 USB-C Cradle (x in [64.0, 94.5], y in [28.0, 46.4])
    #    Solid rear backstop at x=61.8..64.0 absorbs USB-C cable insertion force!
    tp_h = 3.8
    # Backstop split around center wire notch (y=34..40.4 notched at top, solid base 1.6 mm)
    adds.append(box(p["tp4056_x0"] - 2.2, p["tp4056_x0"], p["tp4056_y0"] - 1.8, 34.0, z_flr - 0.1, z_flr + tp_h))
    adds.append(box(p["tp4056_x0"] - 2.2, p["tp4056_x0"], 40.4, p["tp4056_y1"] + 1.8, z_flr - 0.1, z_flr + tp_h))
    adds.append(box(p["tp4056_x0"] - 2.2, p["tp4056_x0"], 34.0, 40.4, z_flr - 0.1, z_flr + 1.6))
    # Bottom & Top retention rails
    adds.append(box(p["tp4056_x0"] - 2.2, cx1 + 0.1, p["tp4056_y0"] - 1.8, p["tp4056_y0"], z_flr - 0.1, z_flr + 3.2))
    adds.append(box(p["tp4056_x0"] - 2.2, cx1 + 0.1, p["tp4056_y1"], p["tp4056_y1"] + 1.8, z_flr - 0.1, z_flr + 3.2))

    # 5. MT3608 Boost Cradle (x in [52.0, 91.5], y in [4.0, 22.4])
    mt_h = 3.2
    adds.append(box(p["mt3608_x0"] - 1.8, p["mt3608_x0"], p["mt3608_y0"], 10.0, z_flr - 0.1, z_flr + mt_h))
    adds.append(box(p["mt3608_x0"] - 1.8, p["mt3608_x0"], 16.4, p["mt3608_y1"], z_flr - 0.1, z_flr + mt_h))
    adds.append(box(p["mt3608_x1"], p["mt3608_x1"] + 1.8, p["mt3608_y0"], 10.0, z_flr - 0.1, z_flr + mt_h))
    adds.append(box(p["mt3608_x1"], p["mt3608_x1"] + 1.8, 16.4, p["mt3608_y1"], z_flr - 0.1, z_flr + mt_h))
    adds.append(box(p["mt3608_x0"], 83.5, p["mt3608_y0"] - 1.8, p["mt3608_y0"], z_flr - 0.1, z_flr + mt_h))  # Clear BR boss
    adds.append(box(p["mt3608_x0"], p["mt3608_x1"], p["mt3608_y1"], p["mt3608_y1"] + 1.8, z_flr - 0.1, z_flr + mt_h))

    # 6. Top-Wall Mini Slide Switch Cradle (SS12D00/SS12F15, x=55.0, y in [50.9, 55.5])
    sw_x = p["sw_x"]
    sw_x0 = sw_x - p["sw_body_w"] / 2.0      # 50.4
    sw_x1 = sw_x + p["sw_body_w"] / 2.0      # 59.6
    sw_y0 = cy1 - p["sw_body_d"]             # 50.9
    sw_h = 6.0
    adds.append(box(sw_x0 - 1.8, sw_x0, sw_y0 - 1.8, cy1 + 0.1, z_flr - 0.1, z_flr + sw_h))
    adds.append(box(sw_x1, sw_x1 + 1.8, sw_y0 - 1.8, cy1 + 0.1, z_flr - 0.1, z_flr + sw_h))
    # Rear retainer split around center wire legs (x=51.5..58.5 open at bottom for 3 solder pins)
    adds.append(box(sw_x0 - 1.8, 51.5, sw_y0 - 1.8, sw_y0, z_flr - 0.1, z_flr + sw_h))
    adds.append(box(58.5, sw_x1 + 1.8, sw_y0 - 1.8, sw_y0, z_flr - 0.1, z_flr + sw_h))

    # 7. Interior wall reinforcement collar around CYD Micro-USB tunnel (so x=88.8..97.5 has clean pocket walls!)
    #    Wait: keep clear of MT3608 (z <= -7.8) and P1 (y >= 27.0)! The tunnel sits strictly at z in [-5.6, 0.0]
    #    on the right wall x in [94.5, 97.5] (actually x=88.8..94.5 is already open interior cavity!).
    #    Because x in [88.8, 94.5] is open cavity, any Micro-USB overmold passing through the Right Wall
    #    (x = 94.5..97.5) enters the open interior right up to USB1 (x = 88.1 mm) with ZERO blockage!

    solid = union_all(adds)

    # ---------------- CUTOUTS ----------------
    cuts = []

    # 1. 4 x M3 recessed counterbores (Ø 6.0 mm, z=-21.8..-11.0 -> 2.0 mm solid Y wall!) + Ø 3.4 mm through-bores
    #    Plus Ø 6.4 mm upper-wall keying scallops (z=-6.8..0.0 -> 1.8 mm solid Y wall, 0.2 mm clearance around Mid-Guard Ø 6.0 collars!)
    for sx, sy in p["screw_xy"]:
        cuts.append(cyl(sx, sy, z_back - 0.5, p["m3_cbore_z_top"], p["m3_cbore_d"], segs=36))
        cuts.append(cyl(sx, sy, p["m3_cbore_z_top"] - 0.2, z_mid + 0.5, p["m3_clear_d"], segs=32))
        cuts.append(cyl(sx, sy, z_mid - 0.05, z_seam + 0.5, p["m3_upper_boss_d"] + 0.4, segs=36))

    # 2. RESET & BOOT pinhole access bores (Ø 2.8 mm, z=-21.8..-6.8)
    for bx, by in (p["reset_xy"], p["boot_xy"]):
        cuts.append(cyl(bx, by, z_back - 0.5, z_mid + 0.5, 2.8, segs=28))

    # 3. TP4056 Charge-LED viewport hole on back face (Ø 2.4 mm)
    lx, ly = p["tp4056_led_xy"]
    cuts.append(cyl(lx, ly, z_back - 0.5, z_flr + 0.5, 2.4, segs=24))

    # 4. Cooling ventilation louvers on back face under MT3608 (4 slots)
    for i in range(4):
        vy = 7.2 + i * 3.4
        cuts.append(rounded_box(60.0, 82.0, vy, vy + 1.6, z_back - 0.5, z_flr + 0.5, r=0.7, segs=12))

    # 5. CYD-2USB Dual-USB Window on Right Wall (USB-C + Micro-USB, y=7.5..42.5, z=-5.8..0.0 -> 0 supports!)
    cuts.append(box(cx1 - 0.5, x1 + 1.0, p["dual_usb_y0"], p["dual_usb_y1"], p["dual_usb_z0"], z_seam + 0.5))

    # 6. TP4056 USB-C Charging Port on Right Wall (y=37.2, z=-17.2)
    #    Inner slot 10.4 x 4.6 mm + exterior overmold recess 13.6 x 7.8 mm (1.4 mm deep, 45 deg roof)
    uc_y = p["tp4056_usbc_y"]
    uc_z = p["tp4056_usbc_z"]
    cuts.append(box(cx1 - 0.5, x1 + 1.0, uc_y - 5.2, uc_y + 5.2, uc_z - 2.3, uc_z + 2.3))
    # Exterior recess with 45 deg sloped top roof for support-free printing
    rec_base = box(x1 - 1.4, x1 + 1.0, uc_y - 6.8, uc_y + 6.8, uc_z - 3.6, uc_z + 2.6)
    rec_top = box(x1 - 0.1, x1 + 1.0, uc_y - 6.8, uc_y + 6.8, uc_z + 2.6, uc_z + 4.0)
    cuts.append(m.Manifold.hull(union_all([rec_base, rec_top])))

    # 7. Bottom Wall TF microSD Card Slot & Ergonomic Thumb-Scoop (x=48.0, opens at z=0.0 -> 0 supports!)
    tf_x = p["tf_x"]
    cuts.append(box(tf_x - 8.75, tf_x + 8.75, y0 - 1.0, cy0 + 1.0, -3.5, z_seam + 0.5))
    # Wide thumb-scoop notch on outer bottom wall (x in [36, 60], y in [-8.5, -1.8], z in [-8.5, 0.0])
    # Note: bottom wall is y in [-8.5, -6.1], so cutting x in [36, 60], y in [-9.0, -5.8], z in [-8.5, 0.5]
    # opens the bottom wall right down to the open cavity so a thumb reaches straight to y=-0.6 microSD edge!
    cuts.append(box(tf_x - 12.0, tf_x + 12.0, y0 - 1.0, cy0 + 1.0, -8.5, z_seam + 0.5))

    # 8. Top Wall Mini Slide Switch Actuator Slot (x=55.0, 6.8 x 3.6 mm) + exterior finger recess
    cuts.append(
        box(
            sw_x - p["sw_slot_w"] / 2.0,
            sw_x + p["sw_slot_w"] / 2.0,
            cy1 - 0.5,
            y1 + 1.0,
            p["sw_slot_z_bot"],
            p["sw_slot_z_bot"] + p["sw_slot_h"],
        )
    )
    sw_rec_a = box(sw_x - 5.5, sw_x + 5.5, y1 - 1.2, y1 + 1.0, p["sw_slot_z_bot"] - 0.6, p["sw_slot_z_bot"] + p["sw_slot_h"] + 0.4)
    sw_rec_b = box(sw_x - 5.5, sw_x + 5.5, y1 - 0.1, y1 + 1.0, p["sw_slot_z_bot"] + p["sw_slot_h"] + 0.4, p["sw_slot_z_bot"] + p["sw_slot_h"] + 1.5)
    cuts.append(m.Manifold.hull(union_all([sw_rec_a, sw_rec_b])))

    return solid - union_all(cuts)


# ==============================================================================
# BINARY STL EXPORTER (with outward right-hand unit normals)
# ==============================================================================
def write_binary_stl(manifold_obj: m.Manifold, filepath: Path, header_note: str = "CYD-EYE-OF-RA Phase 1") -> Tuple[int, np.ndarray, np.ndarray]:
    mesh = manifold_obj.to_mesh()
    verts = np.asarray(mesh.vert_properties, dtype=np.float64)[:, :3]
    tris = np.asarray(mesh.tri_verts, dtype=np.int32)

    v0 = verts[tris[:, 0]]
    v1 = verts[tris[:, 1]]
    v2 = verts[tris[:, 2]]
    normals = np.cross(v1 - v0, v2 - v0)
    lens = np.linalg.norm(normals, axis=1, keepdims=True)
    lens = np.where(lens < 1e-12, 1.0, lens)
    normals = (normals / lens).astype(np.float32)

    filepath.parent.mkdir(parents=True, exist_ok=True)
    header = header_note.encode("ascii", errors="ignore")[:80].ljust(80, b" ")
    with open(filepath, "wb") as f:
        f.write(header)
        f.write(struct.pack("<I", len(tris)))
        buf = bytearray(len(tris) * 50)
        v0f = v0.astype(np.float32)
        v1f = v1.astype(np.float32)
        v2f = v2.astype(np.float32)
        pack_into = struct.pack_into
        for i in range(len(tris)):
            off = i * 50
            pack_into(
                "<12fH",
                buf,
                off,
                normals[i, 0], normals[i, 1], normals[i, 2],
                v0f[i, 0], v0f[i, 1], v0f[i, 2],
                v1f[i, 0], v1f[i, 1], v1f[i, 2],
                v2f[i, 0], v2f[i, 1], v2f[i, 2],
                0,
            )
        f.write(buf)

    bmin = verts.min(axis=0)
    bmax = verts.max(axis=0)
    return len(tris), bmin, bmax


def orient_for_print(part: m.Manifold, flip_x_180: bool = False) -> m.Manifold:
    """Rotate if needed and place part cleanly on Z=0 build plate, centered in XY >= 0."""
    out = part.rotate([180.0, 0.0, 0.0]) if flip_x_180 else part
    bb = out.bounding_box()  # (xmin, ymin, zmin, xmax, ymax, zmax)
    return out.translate([-bb[0], -bb[1], -bb[2]])


def main() -> None:
    out_dir = Path(__file__).resolve().parent

    print("Building 3D manifolds for CYD-EYE-OF-RA Phase 1 Enclosure...")
    front = build_front_bezel()
    mid = build_mid_guard()
    back = build_back_shell()

    parts_print = [
        ("eye_of_ra_front_bezel.stl", orient_for_print(front, flip_x_180=True), "CYD-EYE-OF-RA Front Bezel (Face Down, 0 Supports)"),
        ("eye_of_ra_mid_guard.stl", orient_for_print(mid, flip_x_180=False), "CYD-EYE-OF-RA Mid-Guard Isolation Tray (0 Supports)"),
        ("eye_of_ra_back_shell.stl", orient_for_print(back, flip_x_180=False), "CYD-EYE-OF-RA Back Power & Battery Shell (0 Supports)"),
    ]

    for fname, obj, note in parts_print:
        ntri, bmin, bmax = write_binary_stl(obj, out_dir / fname, note)
        dims = bmax - bmin
        print(
            f"  Wrote {fname:32s} | tris={ntri:6d} | vol={obj.volume():8.1f} mm^3 | "
            f"size={dims[0]:.2f} x {dims[1]:.2f} x {dims[2]:.2f} mm | minZ={bmin[2]:.4f}"
        )

    # Full assembly preview (global coordinates, for inspection only — DO NOT PRINT AS ONE PIECE)
    assembly = union_all([front, mid, back])
    ntri, bmin, bmax = write_binary_stl(
        assembly,
        out_dir / "eye_of_ra_full_assembly_preview.stl",
        "CYD-EYE-OF-RA Full Assembly Preview (INSPECTION ONLY)",
    )
    dims = bmax - bmin
    print(
        f"  Wrote {'eye_of_ra_full_assembly_preview.stl':32s} | tris={ntri:6d} | vol={assembly.volume():8.1f} mm^3 | "
        f"size={dims[0]:.2f} x {dims[1]:.2f} x {dims[2]:.2f} mm"
    )


if __name__ == "__main__":
    main()
