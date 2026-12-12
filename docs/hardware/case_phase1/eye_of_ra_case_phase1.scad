// ============================================================================
// CYD-EYE-OF-RA Phase 1 — Parametric 3D-Printable Handheld Enclosure
// ============================================================================
// Matches the exact verified geometry in generate_case.py (102.0 x 67.0 x 29.4 mm).
// Select which part to render/export via `part`:
//   "assembly"    -> All 3 parts assembled in global coordinates (inspection only)
//   "front_bezel" -> Front Bezel oriented face-down on Z=0 (0 supports)
//   "mid_guard"   -> Mid-Guard Isolation Tray oriented flat on Z=0 (0 supports)
//   "back_shell"  -> Back Power & Battery Shell oriented flat on Z=0 (0 supports)
// ============================================================================

part = "assembly"; // [assembly, front_bezel, mid_guard, back_shell]
$fn = 36;

// --- Outer Envelope (mm) ---
x_min = -4.5;  x_max = 97.5;   // 102.0 mm wide
y_min = -8.5;  y_max = 58.5;   //  67.0 mm tall
z_back = -21.8;
z_floor = -19.6;               // 2.2 mm back floor
z_mid_bot = -6.8;              // 12.8 mm clear rear power bay
z_mid_top = -5.2;              // 1.6 mm Mid-Guard isolation plate
z_seam = 0.0;                  // CYD PCB back & Front/Back mating plane
z_pcb_top = 1.6;
z_tft_pocket = 5.8;            // 0.4 mm air gap above 5.4 mm resistive touch glass
z_front = 7.6;                 // 1.8 mm front faceplate
corner_r = 4.0;

wall_left = 2.4;  wall_right = 3.0;
wall_bot  = 2.4;  wall_top   = 3.0;

// --- 4 Corner M3x16mm Screw Bosses (outside CYD PCB) ---
screw_xy = [[4.0, -3.5], [89.5, -3.5], [4.0, 53.5], [89.5, 53.5]];
m3_lower_boss_d = 9.2;
m3_upper_boss_d = 6.0;
m3_cbore_d      = 6.0;
m3_cbore_z_top  = -11.0;       // M3x16mm reaches z = +5.0 inside Front Bezel
m3_clear_d      = 3.4;
m3_pilot_d      = 2.60;        // Change to 4.0 if using M3 heat-set inserts
m3_pilot_z_top  = 6.0;

// --- CYD 2.8" ESP32-2432S028R Verified Landmarks ---
cyd_w = 86.0;  cyd_h = 50.0;  pcb_tol = 0.35;
win_x0 = 10.3; win_x1 = 69.3; // 59.0 mm wide (off-center toward WROOM)
win_y0 = 2.7;  win_y1 = 47.3; // 44.6 mm tall
win_chamfer = 1.8;
tft_x0 = 6.8;  tft_x1 = 78.2;
tft_y0 = -0.4; tft_y1 = 50.4;

usb1_y = 16.0;
tf_x   = 48.0;
reset_xy = [8.1, 45.5];
boot_xy  = [12.3, 45.3];

// --- Phase 1 Power Components (editable if your modules differ slightly) ---
lipo_x0 = -1.0; lipo_x1 = 46.0; lipo_y0 = 3.0;  lipo_y1 = 38.0;
tp_x0   = 64.0; tp_x1   = 94.5; tp_y0   = 28.0; tp_y1   = 46.4;
tp_usbc_y = 37.2; tp_usbc_z = -17.2;
tp_led_xy = [83.0, 37.2];
mt_x0   = 52.0; mt_x1   = 91.5; mt_y0   = 4.0;  mt_y1   = 22.4;

sw_x = 55.0;
sw_body_w = 9.2;  sw_body_d = 4.6;
sw_slot_w = 6.8;  sw_slot_h = 3.6;  sw_slot_z_bot = -18.8;
mid_xy_clear = 0.25;

// --- Helpers ---
module box(xa, xb, ya, yb, za, zb) {
    translate([xa, ya, za]) cube([xb - xa, yb - ya, zb - za], center = false);
}

module cyl_z(cx, cy, za, zb, d) {
    translate([cx, cy, za]) cylinder(h = zb - za, d = d, center = false);
}

module rounded_box(xa, xb, ya, yb, za, zb, r) {
    hull() {
        cyl_z(xa + r, ya + r, za, zb, 2 * r);
        cyl_z(xb - r, ya + r, za, zb, 2 * r);
        cyl_z(xb - r, yb - r, za, zb, 2 * r);
        cyl_z(xa + r, yb - r, za, zb, 2 * r);
    }
}

module seg_bar(ax, ay, bx, by, za, zb, d) {
    hull() {
        cyl_z(ax, ay, za, zb, d);
        cyl_z(bx, by, za, zb, d);
    }
}

module eye_of_ra_emblem(cx, cy, za, zb) {
    ew = 14.0; eh = 6.2; st = 1.15;
    seg_bar(cx - ew/2, cy, cx, cy + eh/2, za, zb, st);
    seg_bar(cx, cy + eh/2, cx + ew/2, cy, za, zb, st);
    seg_bar(cx + ew/2, cy, cx, cy - eh/2, za, zb, st);
    seg_bar(cx, cy - eh/2, cx - ew/2, cy, za, zb, st);
    cyl_z(cx, cy, za, zb, 3.0);
    seg_bar(cx, cy - 3.6, cx, cy - 8.2, za, zb, st);
    seg_bar(cx - 2.6, cy - 3.5, cx - 5.2, cy - 7.4, za, zb, st);
    seg_bar(cx - 6.2, cy + 4.8, cx + 6.2, cy + 4.8, za, zb, st);
    box(cx - 6.0, cx + 6.0, cy - 11.4, cy - 10.3, za, zb);
    box(cx - 4.0, cx + 4.0, cy - 13.4, cy - 12.4, za, zb);
}

// --- Part 1: Front Bezel ---
module front_bezel() {
    difference() {
        rounded_box(x_min, x_max, y_min, y_max, z_seam, z_front, corner_r);
        // CYD PCB pocket
        box(-pcb_tol, cyd_w + pcb_tol, -pcb_tol, cyd_h + pcb_tol, -0.2, z_pcb_top);
        // Left WROOM antenna relief
        box(-1.6, 0.2, 14.5, 35.5, -0.2, z_pcb_top);
        // Right P1/USB1 internal bay
        box(cyd_w - 0.2, x_max - wall_right, 8.0, 42.5, -0.2, z_pcb_top);
        // TFT glass pocket (0.4 mm Z air gap above 5.4 mm resistive screen)
        box(tft_x0, tft_x1, tft_y0, tft_y1, z_pcb_top - 0.05, z_tft_pocket);
        // 45 deg chamfered viewing aperture
        hull() {
            box(win_x0, win_x1, win_y0, win_y1, z_tft_pocket - 0.1, z_tft_pocket + 0.02);
            box(win_x0 - win_chamfer, win_x1 + win_chamfer, win_y0 - win_chamfer, win_y1 + win_chamfer, z_front - 0.02, z_front + 0.2);
        }
        // Upper half of Micro-USB overmold tunnel
        box(88.8, x_max + 1.0, usb1_y - 7.75, usb1_y + 7.75, -0.2, 2.2);
        // Upper half of microSD slot & thumb-scoop
        box(tf_x - 8.75, tf_x + 8.75, y_min - 1.0, 0.5, -0.2, 0.8);
        box(tf_x - 12.0, tf_x + 12.0, y_min - 1.0, -1.8, -0.2, 2.2);
        // 4 x M3 pilot bores
        for (s = screw_xy) cyl_z(s[0], s[1], -0.2, m3_pilot_z_top, m3_pilot_d);
        // Debossed Eye of Ra emblem
        eye_of_ra_emblem(83.2, 27.5, z_front - 0.55, z_front + 0.2);
    }
}

// --- Part 2: Mid-Guard Isolation Tray ---
module mid_guard() {
    ix0 = x_min + wall_left + mid_xy_clear;
    ix1 = x_max - wall_right - mid_xy_clear;
    iy0 = y_min + wall_bot + mid_xy_clear;
    iy1 = y_max - wall_top - mid_xy_clear;
    difference() {
        union() {
            rounded_box(ix0, ix1, iy0, iy1, z_mid_bot, z_mid_top, 1.8);
            for (s = screw_xy) cyl_z(s[0], s[1], z_mid_bot, z_seam, m3_upper_boss_d);
            // 4 CYD underside margin pads
            box(0.2, 5.2, 0.8, 14.0, z_mid_top - 0.1, z_seam);
            box(0.2, 5.2, 35.5, 49.2, z_mid_top - 0.1, z_seam);
            box(80.8, 85.8, 0.8, 9.5, z_mid_top - 0.1, z_seam);
            box(80.8, 85.8, 41.5, 49.2, z_mid_top - 0.1, z_seam);
        }
        for (s = screw_xy) cyl_z(s[0], s[1], z_mid_bot - 0.5, z_seam + 0.5, m3_clear_d);
        // P1 power wire pass-through
        box(85.5, ix1 + 0.5, 27.0, 42.0, z_mid_bot - 0.5, z_seam + 0.5);
        // USB1 overmold clearance notch
        box(88.2, ix1 + 0.5, usb1_y - 8.2, usb1_y + 8.2, z_mid_bot - 0.5, z_seam + 0.5);
        // TF microSD clearance notch
        box(tf_x - 12.5, tf_x + 12.5, iy0 - 0.5, 4.5, z_mid_bot - 0.5, z_seam + 0.5);
        // RESET & BOOT stylus guide holes
        cyl_z(reset_xy[0], reset_xy[1], z_mid_bot - 0.5, z_mid_top + 0.5, 3.2);
        cyl_z(boot_xy[0],  boot_xy[1],  z_mid_bot - 0.5, z_mid_top + 0.5, 3.2);
        // Top switch upper clearance
        box(sw_x - 5.2, sw_x + 5.2, 50.5, iy1 + 0.5, z_mid_bot - 0.5, z_mid_top + 0.5);
        // Thermal airflow slots
        for (i = [0:3]) rounded_box(58.0, 76.0, 10.0 + i*4.5, 12.0 + i*4.5, z_mid_bot - 0.5, z_mid_top + 0.5, 0.8);
    }
}

// --- Part 3: Back Power & Battery Shell ---
module back_shell() {
    cx0 = x_min + wall_left;  cx1 = x_max - wall_right;
    cy0 = y_min + wall_bot;   cy1 = y_max - wall_top;
    sw_x0 = sw_x - sw_body_w/2; sw_x1 = sw_x + sw_body_w/2;
    sw_y0 = cy1 - sw_body_d;

    difference() {
        union() {
            difference() {
                rounded_box(x_min, x_max, y_min, y_max, z_back, z_seam, corner_r);
                rounded_box(cx0, cx1, cy0, cy1, z_floor, z_seam + 0.5, 2.0);
            }
            intersection() {
                rounded_box(x_min, x_max, y_min, y_max, z_back, z_seam, corner_r);
                union() { for (s = screw_xy) cyl_z(s[0], s[1], z_back, z_mid_bot, m3_lower_boss_d); }
            }
            // RESET & BOOT guide towers
            cyl_z(reset_xy[0], reset_xy[1], z_back, z_mid_bot, 5.2);
            cyl_z(boot_xy[0],  boot_xy[1],  z_back, z_mid_bot, 5.2);
            // LiPo Bay + Protective Firewall
            box(lipo_x1, lipo_x1 + 2.2, 1.5, lipo_y1 + 1.8, z_floor - 0.1, z_floor + 5.0);
            box(10.0, lipo_x1 + 2.2, lipo_y0 - 2.0, lipo_y0, z_floor - 0.1, z_floor + 3.2);
            box(0.0, 39.0, lipo_y1, lipo_y1 + 2.0, z_floor - 0.1, z_floor + 3.2);
            // TP4056 Cradle + Backstop
            box(tp_x0 - 2.2, tp_x0, tp_y0 - 1.8, 34.0, z_floor - 0.1, z_floor + 3.8);
            box(tp_x0 - 2.2, tp_x0, 40.4, tp_y1 + 1.8, z_floor - 0.1, z_floor + 3.8);
            box(tp_x0 - 2.2, tp_x0, 34.0, 40.4, z_floor - 0.1, z_floor + 1.6);
            box(tp_x0 - 2.2, cx1 + 0.1, tp_y0 - 1.8, tp_y0, z_floor - 0.1, z_floor + 3.2);
            box(tp_x0 - 2.2, cx1 + 0.1, tp_y1, tp_y1 + 1.8, z_floor - 0.1, z_floor + 3.2);
            // MT3608 Cradle
            box(mt_x0 - 1.8, mt_x0, mt_y0, 10.0, z_floor - 0.1, z_floor + 3.2);
            box(mt_x0 - 1.8, mt_x0, 16.4, mt_y1, z_floor - 0.1, z_floor + 3.2);
            box(mt_x1, mt_x1 + 1.8, mt_y0, 10.0, z_floor - 0.1, z_floor + 3.2);
            box(mt_x1, mt_x1 + 1.8, 16.4, mt_y1, z_floor - 0.1, z_floor + 3.2);
            box(mt_x0, 83.5, mt_y0 - 1.8, mt_y0, z_floor - 0.1, z_floor + 3.2);
            box(mt_x0, mt_x1, mt_y1, mt_y1 + 1.8, z_floor - 0.1, z_floor + 3.2);
            // Slide Switch Cradle
            box(sw_x0 - 1.8, sw_x0, sw_y0 - 1.8, cy1 + 0.1, z_floor - 0.1, z_floor + 6.0);
            box(sw_x1, sw_x1 + 1.8, sw_y0 - 1.8, cy1 + 0.1, z_floor - 0.1, z_floor + 6.0);
            box(sw_x0 - 1.8, 51.5, sw_y0 - 1.8, sw_y0, z_floor - 0.1, z_floor + 6.0);
            box(58.5, sw_x1 + 1.8, sw_y0 - 1.8, sw_y0, z_floor - 0.1, z_floor + 6.0);
        }
        // M3 counterbores, through-bores & Mid-Guard keying scallops
        for (s = screw_xy) {
            cyl_z(s[0], s[1], z_back - 0.5, m3_cbore_z_top, m3_cbore_d);
            cyl_z(s[0], s[1], m3_cbore_z_top - 0.2, z_mid_bot + 0.5, m3_clear_d);
            cyl_z(s[0], s[1], z_mid_bot - 0.05, z_seam + 0.5, m3_upper_boss_d + 0.4);
        }
        // RESET & BOOT bores
        cyl_z(reset_xy[0], reset_xy[1], z_back - 0.5, z_mid_bot + 0.5, 2.8);
        cyl_z(boot_xy[0],  boot_xy[1],  z_back - 0.5, z_mid_bot + 0.5, 2.8);
        // TP4056 Charge-LED viewport
        cyl_z(tp_led_xy[0], tp_led_xy[1], z_back - 0.5, z_floor + 0.5, 2.4);
        // MT3608 Cooling louvers
        for (i = [0:3]) rounded_box(60.0, 82.0, 7.2 + i*3.4, 8.8 + i*3.4, z_back - 0.5, z_floor + 0.5, 0.7);
        // CYD USB1 Micro-USB window
        box(cx1 - 0.5, x_max + 1.0, usb1_y - 7.75, usb1_y + 7.75, -5.6, z_seam + 0.5);
        // TP4056 USB-C port + 45 deg roof recess
        box(cx1 - 0.5, x_max + 1.0, tp_usbc_y - 5.2, tp_usbc_y + 5.2, tp_usbc_z - 2.3, tp_usbc_z + 2.3);
        hull() {
            box(x_max - 1.4, x_max + 1.0, tp_usbc_y - 6.8, tp_usbc_y + 6.8, tp_usbc_z - 3.6, tp_usbc_z + 2.6);
            box(x_max - 0.1, x_max + 1.0, tp_usbc_y - 6.8, tp_usbc_y + 6.8, tp_usbc_z + 2.6, tp_usbc_z + 4.0);
        }
        // TF microSD card slot & thumb-scoop
        box(tf_x - 8.75, tf_x + 8.75, y_min - 1.0, cy0 + 1.0, -3.5, z_seam + 0.5);
        box(tf_x - 12.0, tf_x + 12.0, y_min - 1.0, cy0 + 1.0, -8.5, z_seam + 0.5);
        // Top Slide Switch slot & finger recess
        box(sw_x - sw_slot_w/2, sw_x + sw_slot_w/2, cy1 - 0.5, y_max + 1.0, sw_slot_z_bot, sw_slot_z_bot + sw_slot_h);
        hull() {
            box(sw_x - 5.5, sw_x + 5.5, y_max - 1.2, y_max + 1.0, sw_slot_z_bot - 0.6, sw_slot_z_bot + sw_slot_h + 0.4);
            box(sw_x - 5.5, sw_x + 5.5, y_max - 0.1, y_max + 1.0, sw_slot_z_bot + sw_slot_h + 0.4, sw_slot_z_bot + sw_slot_h + 1.5);
        }
    }
}

// --- Dispatch ---
if (part == "front_bezel") {
    translate([-x_min, y_max, z_front]) rotate([180, 0, 0]) front_bezel();
} else if (part == "mid_guard") {
    translate([-(x_min + wall_left + mid_xy_clear), -(y_min + wall_bot + mid_xy_clear), -z_mid_bot]) mid_guard();
} else if (part == "back_shell") {
    translate([-x_min, -y_min, -z_back]) back_shell();
} else {
    color("#38bdf8", 0.9) front_bezel();
    color("#eab308", 0.9) mid_guard();
    color("#475569", 0.9) back_shell();
}
