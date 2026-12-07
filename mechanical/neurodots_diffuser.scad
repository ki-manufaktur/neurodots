// =============================================================================
// Neurodots Rev 2.0 — 3D-Printable Snap-Fit LED Diffuser (Prusa Mini)
// =============================================================================
// Exact coordinates matched to hardware/neurodots.kicad_pcb (0.01 mm precision).
// - ALL 32 pixel cavities (inner 4x4 & outer 16 LEDs) are identical 8.10x8.10 mm squares!
// - 4 tool-free diagonal outward-bending snap-fit clips lock into H1-H4 (2.20 mm holes,
//   1.60 mm PCB) with ~1.6% max strain (PLA & PETG safe, zero supports!).
// - Print face-down on PEI sheet:
//     0.00 - 0.40 mm: White PLA/PETG (translucent diffuser skin)
//     M600 swap at Z = 0.40 mm -> Matte Black PLA/PETG (baffle + snap clips)

$fn = 40;

// --- Parametric Settings (mm) ---
total_h        = 4.20;   // Diffuser height above PCB top
diffuser_t     = 0.40;   // White top diffuser skin (2 layers @ 0.20 mm)
win_size       = 8.10;   // Identical square window for ALL 32 LEDs
outer_wall     = 1.00;   // Outer perimeter wall outside outer windows
boss_od        = 5.50;   // Corner hub OD (clears top-right round logo)
boss_cav_r     = 1.65;   // Internal flex cavity radius inside hub
clip_w         = 1.50;   // Snap beam width
clip_t         = 1.15;   // Snap beam thickness along diagonal flex axis
clip_out_face  = 0.88;   // Outer shaft face from hole center (hole wall = 1.10)
clip_barb_out  = 1.28;   // Barb peak (+0.18 mm radial catch behind 1.60 mm PCB)
clip_flex_ztop = 3.40;   // Flex cavity ceiling inside hub (~5.0 mm cantilever)
clip_lock_z    = -1.65;  // Barb catch start behind 1.60 mm PCB
clip_peak_z    = -2.05;  // Barb peak (45-deg catch ramp -> zero supports!)
clip_tip_z     = -2.85;  // Tapered lead-in tip
cap_pocket_h   = 1.00;   // Relief height over C19/C21/C22 0402 caps
print_facedown = true;   // true = ready for PrusaSlicer; false = upright on PCB

// --- Exact PCB Coordinates (mm) ---
cx = 124.420;
cy = 110.250;
col_x = [100.99, 110.36, 119.73, 129.10, 138.48, 147.85];
row_y = [86.390, 95.825, 105.428, 115.057, 124.684, 134.110];

half_out = win_size / 2 + outer_wall;
x_out_l = col_x[0] - half_out;
x_out_r = col_x[5] + half_out;
y_out_t = row_y[0] - half_out;
y_out_b = row_y[5] + half_out;
x_in_l  = col_x[1] - half_out;
x_in_r  = col_x[4] + half_out;
y_in_t  = row_y[1] - half_out;
y_in_b  = row_y[4] + half_out;

// [hx, hy, angle_deg_in_CAD_Yup_pointing_diagonally_outward]
holes = [
    [101.000,  86.390,  135],  // H1 (Top-Left:  -X, +Y in CAD)
    [147.860,  86.390,   45],  // H3 (Top-Right: +X, +Y in CAD)
    [101.000, 134.110, -135],  // H2 (Bot-Left:  -X, -Y in CAD)
    [147.860, 134.110,  -45]   // H4 (Bot-Right: +X, -Y in CAD)
];

under_caps = [
    [105.0,  91.8, 2.8, 1.8],
    [105.0, 129.8, 2.8, 1.8],
    [142.0, 130.0, 2.8, 1.8]
];

function is_corner(c, r) = (c == 0 || c == 5) && (r == 0 || r == 5);

module rect_pcb(x0, y0, x1, y1, z0, z1) {
    translate([x0 - cx, -(y1 - cy), z0])
        cube([x1 - x0, y1 - y0, z1 - z0]);
}

module diagonal_snap_clip() {
    r_in = clip_out_face - clip_t;
    rotate([90, 0, 0])
        linear_extrude(height = clip_w, center = true)
            polygon(points = [
                [r_in,          total_h - diffuser_t],
                [r_in,          clip_peak_z],
                [0.25,          clip_tip_z],
                [0.55,          clip_tip_z],
                [clip_barb_out, clip_peak_z],
                [clip_out_face, clip_lock_z],
                [clip_out_face, total_h - diffuser_t]
            ]);
}

module diffuser_upright() {
    union() {
        difference() {
            union() {
                // 32-LED Cross Body
                rect_pcb(x_in_l,  y_out_t, x_in_r,  y_out_b, 0, total_h);
                rect_pcb(x_out_l, y_in_t,  x_out_r, y_in_b,  0, total_h);

                // 4 Corner Hubs with solid inner corner gussets
                for (h = holes) {
                    hx = h[0]; hy = h[1];
                    translate([hx - cx, -(hy - cy), 0])
                        cylinder(d = boss_od, h = total_h);
                    tx = (hx < cx) ? x_in_l : x_in_r;
                    ty = (hy < cy) ? y_in_t : y_in_b;
                    rect_pcb(min(hx, tx), min(hy, ty), max(hx, tx), max(hy, ty), 0, total_h);
                }
            }

            // 32 IDENTICAL 8.10 x 8.10 mm Pixel Cavities
            for (r = [0:5], c = [0:5]) {
                if (!is_corner(c, r)) {
                    rect_pcb(col_x[c] - win_size/2, row_y[r] - win_size/2,
                             col_x[c] + win_size/2, row_y[r] + win_size/2,
                             -0.1, total_h - diffuser_t);
                }
            }

            // Internal Flex Relief Cavities inside the 4 Corner Hubs
            for (h = holes) {
                translate([h[0] - cx, -(h[1] - cy), -0.1])
                    cylinder(r = boss_cav_r, h = clip_flex_ztop + 0.1);
            }

            // Underside Relief Pockets for 0402 VBUS Caps (C19, C21, C22)
            for (cap = under_caps) {
                rect_pcb(cap[0] - cap[2]/2, cap[1] - cap[3]/2,
                         cap[0] + cap[2]/2, cap[1] + cap[3]/2,
                         -0.1, cap_pocket_h);
            }
        }

        // 4 Diagonal Outward-Bending Snap Clips anchored to hub ceiling
        for (h = holes) {
            translate([h[0] - cx, -(h[1] - cy), 0])
                rotate([0, 0, h[2]])
                    diagonal_snap_clip();
        }
    }
}

if (print_facedown) {
    translate([0, 0, total_h])
        rotate([180, 0, 0])
            diffuser_upright();
} else {
    diffuser_upright();
}
