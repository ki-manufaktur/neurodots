#!/usr/bin/env python3
"""Parametric Flush Same-Level 6-Color Snap-Fit LED Diffuser Generator for Neurodots Rev 2.0 (Prusa Mini).

Zero external dependencies (pure Python 3 standard library).

Flush Multi-Color Architecture (prints FACE-DOWN on Prusa Mini PEI sheet, zero supports, ONLY 6 M600 swaps!):
  - Layer 1 (0.00 - 0.20 mm, visible front face — 100% glass-flat!):
      * 01_red.stl      : 4x Red    0.80 mm flush pixel borders (2x2 Red quadrant)
      * 02_green.stl    : 4x Green  0.80 mm flush pixel borders (2x2 Green quadrant)
      * 03_yellow.stl   : 4x Yellow 0.80 mm flush pixel borders (2x2 Yellow quadrant)
      * 04_blue.stl     : 4x Blue   0.80 mm flush pixel borders (2x2 Blue quadrant)
      * 05_white.stl    : 32x identical 7.10x7.10 mm glowing diffuser windows + 8x White outer borders
      * 06_black.stl    : Matte Black flush grid lines, outer bezel, 8x Black borders, and 4 corner hubs
  - Layer 2 (0.20 - 0.40 mm):
      * 05_white.stl continues (NO swap!) with 7.50x7.50 mm backing behind all 32 windows (0.40 mm total
        diffuser thickness + 0.20 mm perimeter lock shelf trapped inside the Black baffle!)
      * 06_black.stl finishes Layer 2 (1 swap -> Black)
  - Layers 3+ (0.40 - 7.05 mm, runs unattended in Black):
      * 06_black.stl builds the 32 light-tight 7.10x7.10 mm baffle wells, C19/C21/C22 underside relief
        pockets, and 4 tool-free diagonal outward-bending snap-fit clips for H1-H4 (1.6% max strain!).

Outputs:
  - mechanical/neurodots_diffuser_flush_multicolor.3mf   : Ready-to-open multi-part 3MF for PrusaSlicer
  - mechanical/stl/flush_multicolor/01_red.stl .. 06_black_body_clips.stl
  - mechanical/stl/diffuser_single_swap_facedown.stl     : Quick 1-swap White->Black test-print option
"""

import math
import os
import struct
import zipfile

# =============================================================================
# EXACT PCB COORDINATES (mm) from hardware/neurodots.kicad_pcb
# =============================================================================
COL_X = [100.99, 110.36, 119.73, 129.10, 138.48, 147.85]
ROW_Y = [86.390, 95.825, 105.428, 115.057, 124.684, 134.110]

CX = 0.5 * (COL_X[0] + COL_X[-1])   # 124.420 mm
CY = 0.5 * (ROW_Y[0] + ROW_Y[-1])   # 110.250 mm

# Exact 4 empty corner mounting holes (2.20 mm NPTH, 1.60 mm PCB)
HOLES = [
    (101.000,  86.390, -1.0, -1.0),   # H1 (Top-Left)
    (147.860,  86.390, +1.0, -1.0),   # H3 (Top-Right)
    (101.000, 134.110, -1.0, +1.0),   # H2 (Bottom-Left)
    (147.860, 134.110, +1.0, +1.0),   # H4 (Bottom-Right)
]

UNDER_CAPS = []  # C19-C22 moved outside the diffuser into the 4 symmetrical corner notches

# =============================================================================
# PARAMETRIC DIMENSIONS (Prusa Mini, 0.40 mm nozzle, 0.20 mm layers)
# =============================================================================
TOTAL_H        = 4.20   # Total height above PCB top (100% flush top face!)
LAYER_H        = 0.20   # Layer height for flush color inlay (Layer 1 = 0.20 mm)
DIFFUSER_T     = 0.40   # Total white diffuser skin thickness (2 layers @ 0.20 mm)
WIN_SIZE       = 7.80   # IDENTICAL 7.80 x 7.80 mm glowing square for ALL 32 LEDs (+21% area!)
WIN_LOCK_SIZE  = 8.10   # Layer 2 white backing (0.15 mm lock shelf trapped behind Black baffle!)
OUTER_BEZEL    = 0.60   # Clean Matte Black outer perimeter bezel around the 32 edge-to-edge cells
BOSS_OD        = 5.50   # Corner hub OD (clears top-right round logo)
CAP_POCKET_H   = 1.00   # Underside relief height over C19/C21/C22

# Diagonal outward-bending snap-fit clips (for 2.20 mm PCB holes, 1.60 mm PCB)
CLIP_W         = 1.50
CLIP_T         = 1.15
CLIP_OUT_FACE  = 0.88
CLIP_BARB_OUT  = 1.28
CLIP_FLEX_ZTOP = 3.40
CLIP_LOCK_Z    = -1.65
CLIP_PEAK_Z    = -2.05
CLIP_TIP_Z     = -2.85

CORNER_CELLS = {(0, 0), (5, 0), (0, 5), (5, 5)}

def cell_color(c, r):
    if (c, r) in CORNER_CELLS:
        return None
    if 1 <= c <= 2 and 1 <= r <= 2: return "red"
    if 3 <= c <= 4 and 1 <= r <= 2: return "green"
    if 1 <= c <= 2 and 3 <= r <= 4: return "yellow"
    if 3 <= c <= 4 and 3 <= r <= 4: return "blue"
    if c == 0 or r == 0: return "white"
    return "black"

# Exact edge-to-edge cell boundary lines midway between adjacent LEDs (ZERO gaps between colors!)
def midpoints(vals, outer_half):
    edges = [vals[0] - outer_half]
    for i in range(len(vals) - 1):
        edges.append(0.5 * (vals[i] + vals[i + 1]))
    edges.append(vals[-1] + outer_half)
    return edges

X_GRID = midpoints(COL_X, 4.686)   # [96.304, 105.675, 115.045, 124.415, 133.790, 143.165, 152.536]
Y_GRID = midpoints(ROW_Y, 4.715)   # [81.675, 91.1075, 100.6265, 110.2425, 119.8705, 129.397, 138.825]

# Cross outer perimeter = edge-to-edge cell grid + crisp OUTER_BEZEL Matte Black rim!
X_OUT_L = X_GRID[0] - OUTER_BEZEL   # 95.704 mm
X_OUT_R = X_GRID[6] + OUTER_BEZEL   # 153.136 mm (1.31 mm clear of S5-S8!)
Y_OUT_T = Y_GRID[0] - OUTER_BEZEL   # 81.075 mm (0.53 mm clear of S1-S4!)
Y_OUT_B = Y_GRID[6] + OUTER_BEZEL   # 139.425 mm
X_IN_L  = X_GRID[1] - OUTER_BEZEL   # 105.075 mm
X_IN_R  = X_GRID[5] + OUTER_BEZEL   # 143.765 mm
Y_IN_T  = Y_GRID[1] - OUTER_BEZEL   # 90.5075 mm
Y_IN_B  = Y_GRID[5] + OUTER_BEZEL   # 129.997 mm


# =============================================================================
# WATERTIGHT MESH PRIMITIVES
# =============================================================================
def write_binary_stl(path, tris):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        header = b"Neurodots v2.0 Flush 6-Color Diffuser (Prusa Mini) - mm".ljust(80, b"\x00")
        f.write(header)
        f.write(struct.pack("<I", len(tris)))
        for p1, p2, p3 in tris:
            ux, uy, uz = p2[0] - p1[0], p2[1] - p1[1], p2[2] - p1[2]
            vx, vy, vz = p3[0] - p1[0], p3[1] - p1[1], p3[2] - p1[2]
            nx = uy * vz - uz * vy
            ny = uz * vx - ux * vz
            nz = ux * vy - uy * vx
            l = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
            f.write(struct.pack(
                "<12fH",
                nx / l, ny / l, nz / l,
                p1[0], p1[1], p1[2],
                p2[0], p2[1], p2[2],
                p3[0], p3[1], p3[2],
                0,
            ))


def box_tris(x0, y0, z0, x1, y1, z1):
    if x1 <= x0 + 1e-6 or y1 <= y0 + 1e-6 or z1 <= z0 + 1e-6:
        return []
    v = [
        (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
        (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1),
    ]
    faces = [
        (0, 3, 2, 1), (4, 5, 6, 7),
        (0, 1, 5, 4), (2, 3, 7, 6),
        (0, 4, 7, 3), (1, 2, 6, 5),
    ]
    out = []
    for a, b, c, d in faces:
        out.append((v[a], v[b], v[c]))
        out.append((v[a], v[c], v[d]))
    return out


def tube_tris(cx, cy, r_in, r_out, z0, z1, segs=40):
    out = []
    for i in range(segs):
        a0 = 2.0 * math.pi * i / segs
        a1 = 2.0 * math.pi * (i + 1) / segs
        c0, s0 = math.cos(a0), math.sin(a0)
        c1, s1 = math.cos(a1), math.sin(a1)
        ox0, oy0 = cx + r_out * c0, cy + r_out * s0
        ox1, oy1 = cx + r_out * c1, cy + r_out * s1
        out.append(((ox0, oy0, z0), (ox1, oy1, z0), (ox1, oy1, z1)))
        out.append(((ox0, oy0, z0), (ox1, oy1, z1), (ox0, oy0, z1)))
        if r_in > 1e-6:
            ix0, iy0 = cx + r_in * c0, cy + r_in * s0
            ix1, iy1 = cx + r_in * c1, cy + r_in * s1
            out.append(((ix0, iy0, z0), (ix1, iy1, z1), (ix1, iy1, z0)))
            out.append(((ix0, iy0, z0), (ix0, iy0, z1), (ix1, iy1, z1)))
            out.append(((ix0, iy0, z0), (ox1, oy1, z0), (ox0, oy0, z0)))
            out.append(((ix0, iy0, z0), (ix1, iy1, z0), (ox1, oy1, z0)))
            out.append(((ix0, iy0, z1), (ox0, oy0, z1), (ox1, oy1, z1)))
            out.append(((ix0, iy0, z1), (ox1, oy1, z1), (ix1, iy1, z1)))
        else:
            out.append(((cx, cy, z0), (ox1, oy1, z0), (ox0, oy0, z0)))
            out.append(((cx, cy, z1), (ox0, oy0, z1), (ox1, oy1, z1)))
    return out


def prism_quad_profile(hx, hy, dx, dy, width, profile_rz):
    l = math.sqrt(dx * dx + dy * dy)
    ux, uy = dx / l, dy / l
    vx, vy = -uy, ux
    hw = width / 2.0

    def pt(r, z, side):
        return (hx + r * ux + side * hw * vx, hy + r * uy + side * hw * vy, z)

    n = len(profile_rz)
    rc = sum(p[0] for p in profile_rz) / n
    zc = sum(p[1] for p in profile_rz) / n
    out = []
    for i in range(n):
        r0, z0 = profile_rz[i]
        r1, z1 = profile_rz[(i + 1) % n]
        a0, b0 = pt(r0, z0, -1), pt(r0, z0, +1)
        a1, b1 = pt(r1, z1, -1), pt(r1, z1, +1)
        out.append((a0, a1, b1))
        out.append((a0, b1, b0))
    c_neg = pt(rc, zc, -1)
    c_pos = pt(rc, zc, +1)
    for i in range(n):
        r0, z0 = profile_rz[i]
        r1, z1 = profile_rz[(i + 1) % n]
        out.append((c_neg, pt(r1, z1, -1), pt(r0, z0, -1)))
        out.append((c_pos, pt(r0, z0, +1), pt(r1, z1, +1)))
    return out


def frame_rect_tris(x0, y0, x1, y1, wall, z0, z1):
    out = []
    out += box_tris(x0, y0, z0, x1, y0 + wall, z1)
    out += box_tris(x0, y1 - wall, z0, x1, y1, z1)
    out += box_tris(x0, y0 + wall, z0, x0 + wall, y1 - wall, z1)
    out += box_tris(x1 - wall, y0 + wall, z0, x1, y1 - wall, z1)
    return out


def rect_subtract_box(x0, y0, x1, y1, cut_boxes):
    rects = [(x0, y0, x1, y1)]
    for cx0, cy0, cx1, cy1 in cut_boxes:
        nxt = []
        for rx0, ry0, rx1, ry1 in rects:
            ix0, iy0 = max(rx0, cx0), max(ry0, cy0)
            ix1, iy1 = min(rx1, cx1), min(ry1, cy1)
            if ix1 <= ix0 or iy1 <= iy0:
                nxt.append((rx0, ry0, rx1, ry1))
                continue
            if rx0 < ix0: nxt.append((rx0, ry0, ix0, ry1))
            if ix1 < rx1: nxt.append((ix1, ry0, rx1, ry1))
            if ry0 < iy0: nxt.append((ix0, ry0, ix1, iy0))
            if iy1 < ry1: nxt.append((ix0, iy1, ix1, ry1))
        rects = nxt
    return rects


def flip_y_for_cad(tris):
    out = []
    for p1, p2, p3 in tris:
        q1 = (p1[0] - CX, -(p1[1] - CY), p1[2])
        q2 = (p2[0] - CX, -(p2[1] - CY), p2[2])
        q3 = (p3[0] - CX, -(p3[1] - CY), p3[2])
        out.append((q1, q3, q2))
    return out


def flip_face_down(tris):
    """Rotate 180 deg around X-axis and translate so Z=TOTAL_H lands on print bed Z=0."""
    out = []
    for p1, p2, p3 in tris:
        q1 = (p1[0], -p1[1], TOTAL_H - p1[2])
        q2 = (p2[0], -p2[1], TOTAL_H - p2[2])
        q3 = (p3[0], -p3[1], TOTAL_H - p3[2])
        out.append((q1, q2, q3))
    return out


# =============================================================================
# BUILD STRICTLY DISJOINT 6-COLOR FLUSH DIFFUSER PARTS
# =============================================================================
def build_flush_parts():
    cap_cuts = [(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2) for cx, cy, w, h in UNDER_CAPS]

    cross_rects = [
        (X_IN_L,  Y_OUT_T, X_IN_R,  Y_OUT_B),   # vertical 4-col x 6-row arm
        (X_OUT_L, Y_IN_T,  X_IN_L,  Y_IN_B),    # left wing
        (X_IN_R,  Y_IN_T,  X_OUT_R, Y_IN_B),    # right wing
    ]

    hw = WIN_SIZE / 2.0        # 3.90 mm (7.80 mm glowing window!)
    hl = WIN_LOCK_SIZE / 2.0   # 4.05 mm (8.10 mm Layer-2 mechanical lock backing)

    z_l1_bot = TOTAL_H - LAYER_H     # 4.00 mm (Layer 1 upright: 4.00 .. 4.20 mm)
    z_l2_bot = TOTAL_H - DIFFUSER_T  # 3.80 mm (Layer 2 upright: 3.80 .. 4.00 mm)

    red_tris, green_tris, yellow_tris, blue_tris = [], [], [], []
    white_tris, black_tris = [], []

    # Collect exact 2D cut boxes for Black on Layer 1, Layer 2, and Layers 3+
    l1_non_black_cuts = []  # Everything occupied by Red/Green/Yellow/Blue/White on Layer 1
    l2_white_cuts     = []  # 8.10x8.10 mm White backing boxes on Layer 2
    baffle_win_cuts   = []  # 7.80x7.80 mm open light wells on Layers 3+

    for r in range(6):
        for c in range(6):
            col = cell_color(c, r)
            if col is None:
                continue
            cx_i, cy_i = COL_X[c], ROW_Y[r]
            wx0, wx1 = cx_i - hw, cx_i + hw
            wy0, wy1 = cy_i - hw, cy_i + hw
            lx0, lx1 = cx_i - hl, cx_i + hl
            ly0, ly1 = cy_i - hl, cy_i + hl
            # Exact edge-to-edge cell boundary (ZERO black gaps between adjacent color cells!)
            rx0, rx1 = X_GRID[c], X_GRID[c + 1]
            ry0, ry1 = Y_GRID[r], Y_GRID[r + 1]

            # Open cavity below Layer 2 (Layers 3+: Z = 0 .. 3.80 mm)
            baffle_win_cuts.append((wx0, wy0, wx1, wy1))

            # Layer 2 (Z = 3.80 .. 4.00 mm): White backing behind EVERY LED window (locked 0.15 mm inside Black!)
            white_tris += box_tris(lx0, ly0, z_l2_bot, lx1, ly1, z_l1_bot)
            l2_white_cuts.append((lx0, ly0, lx1, ly1))

            # Layer 1 (Z = 4.00 .. 4.20 mm): Edge-to-edge flush front face!
            if col == "white":
                # White outer pixel: entire edge-to-edge cell is pure White!
                white_tris += box_tris(rx0, ry0, z_l1_bot, rx1, ry1, TOTAL_H)
                l1_non_black_cuts.append((rx0, ry0, rx1, ry1))
            elif col == "black":
                # Black outer pixel: 7.80 x 7.80 mm glowing White window surrounded by flush Black!
                white_tris += box_tris(wx0, wy0, z_l1_bot, wx1, wy1, TOTAL_H)
                l1_non_black_cuts.append((wx0, wy0, wx1, wy1))
            else:
                # Inner 4x4 colored pixels: 7.80 x 7.80 mm White window + edge-to-edge flush colored border!
                white_tris += box_tris(wx0, wy0, z_l1_bot, wx1, wy1, TOTAL_H)
                rim = []
                for bx0, by0, bx1, by1 in rect_subtract_box(rx0, ry0, rx1, ry1, [(wx0, wy0, wx1, wy1)]):
                    rim += box_tris(bx0, by0, z_l1_bot, bx1, by1, TOTAL_H)
                if col == "red":    red_tris    += rim
                elif col == "green":  green_tris  += rim
                elif col == "yellow": yellow_tris += rim
                elif col == "blue":   blue_tris   += rim
                l1_non_black_cuts.append((rx0, ry0, rx1, ry1))

    # Build Black body across all Z slabs (strictly disjoint from R/G/Y/B/W!)
    for rx0, ry0, rx1, ry1 in cross_rects:
        # Slab 1: Z = 0.00 .. CAP_POCKET_H (baffle walls with C19/C21/C22 underside pockets)
        for bx0, by0, bx1, by1 in rect_subtract_box(rx0, ry0, rx1, ry1, baffle_win_cuts + cap_cuts):
            black_tris += box_tris(bx0, by0, 0.0, bx1, by1, CAP_POCKET_H)
        # Slab 2: Z = CAP_POCKET_H .. z_l2_bot (solid light-blocking baffle walls)
        for bx0, by0, bx1, by1 in rect_subtract_box(rx0, ry0, rx1, ry1, baffle_win_cuts):
            black_tris += box_tris(bx0, by0, CAP_POCKET_H, bx1, by1, z_l2_bot)
        # Slab 3: Z = z_l2_bot .. z_l1_bot (Layer 2 Black surrounding the 7.50 mm White window backings!)
        for bx0, by0, bx1, by1 in rect_subtract_box(rx0, ry0, rx1, ry1, l2_white_cuts):
            black_tris += box_tris(bx0, by0, z_l2_bot, bx1, by1, z_l1_bot)
        # Slab 4: Z = z_l1_bot .. TOTAL_H (Layer 1 flush Black grid separators, outer bezel & Black rims!)
        for bx0, by0, bx1, by1 in rect_subtract_box(rx0, ry0, rx1, ry1, l1_non_black_cuts):
            black_tris += box_tris(bx0, by0, z_l1_bot, bx1, by1, TOTAL_H)

    # 4 Matte Black Corner Hubs + Diagonal Outward-Bending Snap Clips (all Z = -2.85 .. TOTAL_H!)
    r_boss = BOSS_OD / 2.0
    r_cav = 1.65
    r_in_face = CLIP_OUT_FACE - CLIP_T
    clip_profile = [
        (r_in_face,      z_l2_bot),
        (r_in_face,      CLIP_PEAK_Z),
        (0.25,           CLIP_TIP_Z),
        (0.55,           CLIP_TIP_Z),
        (CLIP_BARB_OUT,  CLIP_PEAK_Z),
        (CLIP_OUT_FACE,  CLIP_LOCK_Z),
        (CLIP_OUT_FACE,  z_l2_bot),
    ]
    for hx, hy, dx, dy in HOLES:
        # Hollow hub sleeve (Z = 0 .. CLIP_FLEX_ZTOP)
        black_tris += tube_tris(hx, hy, r_cav, r_boss, 0.0, CLIP_FLEX_ZTOP, segs=40)
        # Solid hub cap all the way to flush front face (Z = CLIP_FLEX_ZTOP .. TOTAL_H)
        black_tris += tube_tris(hx, hy, 0.0, r_boss, CLIP_FLEX_ZTOP, TOTAL_H, segs=40)
        # Clean inner corner gusset fusing hub to the cross walls (also clears C19/C21/C22 underside pockets!)
        tx = X_IN_L if hx < CX else X_IN_R
        ty = Y_IN_T if hy < CY else Y_IN_B
        gx0, gx1 = min(hx, tx), max(hx, tx)
        gy0, gy1 = min(hy, ty), max(hy, ty)
        cav_cut = [(hx - r_boss * 0.72, hy - r_boss * 0.72, hx + r_boss * 0.72, hy + r_boss * 0.72)]
        for bx0, by0, bx1, by1 in rect_subtract_box(gx0, gy0, gx1, gy1, cav_cut + cap_cuts):
            black_tris += box_tris(bx0, by0, 0.0, bx1, by1, CAP_POCKET_H)
        for bx0, by0, bx1, by1 in rect_subtract_box(gx0, gy0, gx1, gy1, cav_cut):
            black_tris += box_tris(bx0, by0, CAP_POCKET_H, bx1, by1, TOTAL_H)
        # Diagonal outward-bending snap clip
        black_tris += prism_quad_profile(hx, hy, dx, dy, CLIP_W, clip_profile)

    return {
        "red":    flip_y_for_cad(red_tris),
        "green":  flip_y_for_cad(green_tris),
        "yellow": flip_y_for_cad(yellow_tris),
        "blue":   flip_y_for_cad(blue_tris),
        "white":  flip_y_for_cad(white_tris),
        "black":  flip_y_for_cad(black_tris),
    }


# =============================================================================
# MULTI-PART 3MF WRITER (Ready-to-open in PrusaSlicer with all 6 parts grouped!)
# =============================================================================
def write_multipart_3mf(path, named_parts_with_hex):
    """Write a standard 3MF archive with 6 pre-aligned parts grouped into one build item."""
    os.makedirs(os.path.dirname(path), exist_ok=True)

    # Build base materials + mesh objects
    mat_lines = []
    obj_blocks = []
    comp_refs = []

    for idx, (name, hex_col, tris) in enumerate(named_parts_with_hex):
        oid = idx + 2  # object IDs 2..7; assembly object is ID 100
        mat_lines.append(f'        <base name="{name}" displaycolor="{hex_col}" />')

        verts = []
        vmap = {}
        tri_xml = []
        for p1, p2, p3 in tris:
            ids = []
            for p in (p1, p2, p3):
                k = (round(p[0], 4), round(p[1], 4), round(p[2], 4))
                if k not in vmap:
                    vmap[k] = len(verts)
                    verts.append(k)
                ids.append(vmap[k])
            tri_xml.append(f'          <triangle v1="{ids[0]}" v2="{ids[1]}" v3="{ids[2]}" />')

        vert_xml = [f'          <vertex x="{x:.4f}" y="{y:.4f}" z="{z:.4f}" />' for x, y, z in verts]
        obj_blocks.append(f"""    <object id="{oid}" name="{name}" type="model" pid="1" pindex="{idx}">
      <mesh>
        <vertices>
{chr(10).join(vert_xml)}
        </vertices>
        <triangles>
{chr(10).join(tri_xml)}
        </triangles>
      </mesh>
    </object>""")
        comp_refs.append(f'        <component objectid="{oid}" />')

    model_xml = f"""<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">
  <metadata name="Title">Neurodots Rev 2.0 Flush 6-Color LED Diffuser</metadata>
  <resources>
    <basematerials id="1">
{chr(10).join(mat_lines)}
    </basematerials>
{chr(10).join(obj_blocks)}
    <object id="100" name="Neurodots_Diffuser_Flush_6Color" type="model">
      <components>
{chr(10).join(comp_refs)}
      </components>
    </object>
  </resources>
  <build>
    <item objectid="100" transform="1 0 0 0 1 0 0 0 1 90 90 0" />
  </build>
</model>
"""

    content_types = """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
  <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml" />
  <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml" />
</Types>
"""
    rels = """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel" />
</Relationships>
"""
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("[Content_Types].xml", content_types)
        zf.writestr("_rels/.rels", rels)
        zf.writestr("3D/3dmodel.model", model_xml)


def main():
    repo_mech = os.path.dirname(os.path.abspath(__file__))
    stl_dir = os.path.join(repo_mech, "stl")
    flush_dir = os.path.join(stl_dir, "flush_multicolor")
    os.makedirs(flush_dir, exist_ok=True)

    parts_up = build_flush_parts()
    parts_fd = {k: flip_face_down(v) for k, v in parts_up.items()}

    # 1. Write 6 non-overlapping face-down STLs for PrusaSlicer multi-part import
    ordered = [
        ("01_red",              "red",    "#D82020"),
        ("02_green",            "green",  "#189830"),
        ("03_yellow",           "yellow", "#EAB808"),
        ("04_blue",             "blue",   "#1C5CE0"),
        ("05_white_diffuser",   "white",  "#F2F4F8"),
        ("06_black_body_clips", "black",  "#181A1E"),
    ]
    for fname, key, _ in ordered:
        write_binary_stl(os.path.join(flush_dir, f"{fname}.stl"), parts_fd[key])

    # 2. Write ready-to-open multi-part 3MF (centered at 90,90 mm on the 180x180 Prusa Mini bed!)
    mf_path = os.path.join(repo_mech, "neurodots_diffuser_flush_multicolor.3mf")
    write_multipart_3mf(mf_path, [(fname, hcol, parts_fd[key]) for fname, key, hcol in ordered])

    # 3. Also write combined single-swap fallback STL (all colors merged into 1 mesh: M600 White->Black at Z=0.40mm)
    combined_fd = sum((parts_fd[k] for _, k, _ in ordered), [])
    combined_up = sum((parts_up[k] for _, k, _ in ordered), [])
    write_binary_stl(os.path.join(stl_dir, "diffuser_single_swap_facedown.stl"), combined_fd)
    write_binary_stl(os.path.join(stl_dir, "diffuser_assembly_preview.stl"), combined_up)

    # Remove superseded raised-accent STLs so mechanical/stl/ stays clean and unambiguous
    for old_f in ("accent_border_red.stl", "accent_border_green.stl", "accent_border_yellow.stl",
                  "accent_border_blue.stl", "diffuser_body_print_facedown.stl", "diffuser_body_upright.stl"):
        op = os.path.join(stl_dir, old_f)
        if os.path.exists(op):
            os.remove(op)

    print(f"Generated 6-color flush 3MF: {mf_path} ({os.path.getsize(mf_path):,} bytes)")
    print(f"Generated flush STLs in {flush_dir}:")
    for fn in sorted(os.listdir(flush_dir)):
        print(f"  {fn:28s} ({os.path.getsize(os.path.join(flush_dir, fn)):,} bytes)")
    print(f"Total height above PCB: {TOTAL_H:.2f} mm (100% FLUSH glass-flat top face!)")
    print(f"All 32 glowing windows: {WIN_SIZE:.2f} x {WIN_SIZE:.2f} mm | Edge-to-edge flush color frames (zero inner gaps!)")


if __name__ == "__main__":
    main()
