// Toe pedal enclosure
// XIAO nRF54LM20A Sense on a printed support at the USB-C end, a 502030 LiPo flat on the floor at the
// switch end, under a slide power switch, strap slots on the two sides, and a snap-fit
// lid carrying the 2.4 GHz FPC antenna in a slot inside it. Printed in PLA.
//
// Coordinates: case centred on X/Y, Z = 0 at the underside. +Y is the USB-C end, -Y the switch end,
// the strap runs along X.
//
// Render a part from the command line, for example:
//   openscad -D 'part="base"' -o base.stl toe_pedal.scad

include <BOSL2/std.scad> // https://github.com/BelfrySCAD/BOSL2, in OpenSCAD's library folder

/* [Output] */
part = "assembly"; // [assembly, base, lid, support, fittest_base, fittest_lid, plate, section]
explode = 14;      // lid lift in the assembly view
show_parts = true; // show board, battery, switch and cables in assembly and section views

/* [Fit (PLA)] */
fit = 0.2;       // general clearance per side
lid_fit = 0.15;  // lid lip to wall, per side
snap = 0.35;     // how far the snap catches overlap the wall: PLA is stiffer and more brittle than
                 // PETG, so less than the 0.5 PETG would take; with four catches near the stiff
                 // corners it still holds harder than the first print's 0.3 at mid-wall

/* [Shell] */
wall = 1.6;
floor_t = 1.6;
corner_r = 3;
top_edge_r = 0.5; // 45-degree chamfer on the lid's top edge, which prints on the bed

/* [Battery] */
batt = [20, 32, 5];          // X, Y, Z: Y with the protection board under the yellow tape. MEASURE yours
batt_lead_d = 2.4;           // its two wires side by side: they run along the end face to one corner
batt_room = [0.8, 1.5, 0.2]; // extra room around it

/* [Board support] */
// A printed U that stands on the floor under the board, open toward the battery: the solder joints and the
// lead of the BAT pads hang free between its legs.
support_h = 7.6;             // 0.1 under the board's nominal height, so the lid always closes
support_leg = 3.8;           // leg width (X)
support_back = 3;            // wall joining the legs at the USB-C end
support_batt = 34.5;         // starts this far from the switch wall: room for the battery, board end and wires

/* [Battery connections] */
// Two JST-PH plugged pairs, lying on the battery. The wires are not modelled.
jst = [14, 6.5, 4.6];        // plugged pair: length, width, height
cav_y = 53.1;                // inside length, as printed
ridge = [4.9, 1.2, 3];       // small ridge on the floor against the -X wall: length, thickness, height
ridge_at = 19.8;             // its centre, from the switch wall

/* [Board: XIAO nRF54LM20A Sense, from its STEP] */
pcb = [17.78, 21.14, 1.21];  // X, Y, thickness
usb_w = 8.94;                // USB-C receptacle width
usb_proud = 2.13;            // how far it sticks out past the PCB edge
usb_z = [0.22, 4.42];        // its bottom and top, measured from the PCB underside
board_h = 4.42;              // tallest part, from the PCB underside
usb_fit = 0.5;               // per side: the first print needed drilling at 0.25
usb_fit_x = 1.0;             // the same, sideways: 0.5 still needed drilling
usb_chamfer = 0.6;           // 45-degree chamfer round the opening, outside

/* [Lid openings, in board coordinates] */
// Board coordinates: origin at the PCB centre, +Y toward the USB-C edge, +X to the right, seen from
// above. From the board's STEP.
button_xy = [6.75, 9.12];          // user button "B", right of the USB-C connector
reset_xy = [-6.59, 9.12];          // reset button "R", left of the USB-C connector
led_xy = [6.0, 7.45];              // RGB LED, just inside the user button
led_d = 1.8;                       // LED window (it falls inside the press tab)
reset_d = 1.5;                     // pinhole for a paperclip
button_top = 1.94;                 // button top, from the PCB underside
button_gap = 0.6;                  // nub to button at rest, so it never holds the button down
press_tab = [5.0, 7.0];            // flexible lid tab: width, length
tab_dx = -0.5;                     // tab shifted toward the board centre, away from the side wall
tab_over = 0.6;                    // tab end past the button centre
tab_t = 1.0;                       // tab thickness (thinner than the lid so it flexes)
nub_d = 1.2;
peg_xy = [[-8.5, -4.0], [8.5, -4.0]]; // lid pegs on the edge pads, clear of the mic and IMU; fused to the lid lip
peg_d = 1.4;
ufl_xy = [-0.44, -9.08];           // the antenna connector (U.FL), at the board's far end

/* [Antenna: 2.4 GHz FPC antenna in a slot inside the lid] */
// It slides in from an opening in the lid's underside at the switch end, where its cable leaves it,
// and the cable runs along under the lid to the board's U.FL connector.
antenna = [9, 37, 0.25];     // width (X), length (Y), thickness
ant_slot_fit = [0.6, 1.0];   // slot clearance: width, length
ant_slot_h = 0.8;            // slot height: its roof prints as a bridge, which droops a little
lid_skin = [1.0, 0.8];       // lid plastic below and above the slot
ant_entry = 5;               // length of the opening into the slot
coax_d = 1.2;

/* [Slide switch (SS12D00-style)] */
sw_flange = [19.5, 0.5, 5.0]; // length (X), thickness (Y), height (Z)
sw_body = [10.5, 5.0, 4.4];   // behind the flange: length, depth, height
sw_pins = 3.0;                // pins behind the body
sw_lever = [2.9, 2.9, 3.0];   // width (X), thickness (Z), length out of the flange (Y)
sw_travel = 2.5;              // how far the lever slides
sw_wall = 1.0;                // wall thickness around the lever (thinned from outside)

/* [Snap fit] */
lip_t = 1.2;
lip_h = 3.6;                  // long enough for the catches' lead-in
bump_len = 6;                 // two catches per long side, near the corners where the walls are stiff
bump_z = -1.75;               // catch height, from the lid underside
snap_lead = 1.73;             // lead-in slope: run per unit of depth (30 degrees off the wall); the
                              // holding side is 45 degrees, the steepest that prints without support

/* [Strap] */
strap_w = 25;
strap_t = 2;
wing_t = 2.5;
wing_bar = 2.5; // material outside the slot
wing_gap = 1.5; // case wall to slot

/* [Fit test] */
fittest_len = 16.5;          // how much of the USB-C end the fit test pieces keep

/* [Hidden] */
$fn = 48;
eps = 0.01;

lid_t = lid_skin[0] + ant_slot_h + lid_skin[1];
sw_depth = sw_flange.y + sw_body.y + sw_pins + 1.5; // incl. solder and wire bend
cav = [
    max(batt.x + batt_room.x, sw_flange.x + 0.8, pcb.x + 1),
    cav_y
];
outer = [cav.x + 2 * wall, cav.y + 2 * wall];
inner_r = corner_r - wall;

batt_top = floor_t + batt.z + batt_room.z;
board_z = 9.3;                                     // PCB underside
inner_top = max(board_z + board_h + 0.3, batt_top + sw_flange.z + 0.3);
base_h = inner_top;                                // the lid sits on top of the walls
total_h = base_h + lid_t;

// PCB placed so its USB-C edge is 0.1 from the +Y wall: the receptacle then reaches through the wall.
board_dy = cav.y / 2 - 0.1 - pcb.y / 2;
batt_cy = -cav.y / 2 + 0.2 + batt.y / 2;           // battery against the switch wall
sw_z = batt_top + 0.2;                             // flange underside
sw_cz = sw_z + sw_flange.z / 2;                    // lever centre height

slot = [strap_t + 1, strap_w + 1];
wing_len = wing_gap + slot.x + wing_bar;

function bxy(p) = [p.x, p.y + board_dy]; // board coordinates to case coordinates

btn = bxy(button_xy);
tab_c = [btn.x + tab_dx, btn.y + tab_over - press_tab.y / 2];
tab_hinge_y = tab_c.y - press_tab.y / 2;
nub_bot = (board_z + button_top + button_gap) - inner_top; // in lid coordinates

// lip stops short of the press tab, the switch tabs and the corners
lip_y = [-cav.y / 2 + 3, min(cav.y / 2 - inner_r - 0.4, tab_hinge_y - 1.0)];
bump_ys = [lip_y[0] + bump_len / 2 + 1.5, lip_y[1] - bump_len / 2 - 1.5];

ant_slot = [antenna.x + ant_slot_fit.x, antenna.y + ant_slot_fit.y];
ant_x = bxy(ufl_xy).x;
ant_y0 = -cav.y / 2 + 1.0;                         // the slot's switch end

echo(str("Outside: ", outer.x + 2 * wing_len, " x ", outer.y, " x ", total_h,
         " mm (body ", outer.x, " x ", outer.y, ")"));
echo(str("Lever sticks out ", sw_lever.z - sw_wall, " mm past the thinned wall"));

// ---------- base ----------

function footprint() = rect(outer, rounding = corner_r);

module wings() {
    difference() {
        linear_extrude(wing_t)
            rect([outer.x + 2 * wing_len, outer.y], rounding = corner_r);
        for (s = [-1, 1])
            translate([s * (outer.x / 2 + wing_gap + slot.x / 2), 0, -eps])
                linear_extrude(wing_t + 2 * eps) rect(slot, rounding = 0.8);
    }
}

module usb_hole() {
    w = usb_w + 2 * usb_fit_x;
    h = usb_z[1] - usb_z[0] + 2 * usb_fit;
    z0 = board_z + usb_z[0] - usb_fit;
    // with under 1.2 mm of wall above it, the opening runs up to the top and the lid closes it
    notch = base_h - (z0 + h) < 1.2;
    module profile(grow)
        offset(delta = grow) {
            translate([0, z0 + h / 2]) rect([w, h], rounding = 1.2);
            if (notch) translate([0, z0 + h / 2]) rect([w, base_h + 1 - (z0 + h / 2)], anchor = FRONT);
        }
    translate([0, cav.y / 2 + wall / 2, 0]) rotate([90, 0, 0])
        linear_extrude(wall + 1, center = true) profile(0);
    // chamfer on the outside, so a plug's overmould finds the opening
    translate([0, outer.y / 2 + eps, 0]) rotate([90, 0, 0])
        hull() {
            linear_extrude(eps) profile(usb_chamfer);
            translate([0, 0, usb_chamfer]) linear_extrude(eps) profile(0);
        }
}

module switch_cuts() {
    slot_h = sw_lever.y + 0.5;
    // stadium slot, long enough that the lever's corners clear its round ends at both ends of travel
    slot_len = sw_lever.x + sw_travel + 0.6 + 2 * (slot_h / 2 - sqrt((slot_h / 2) ^ 2 - (sw_lever.y / 2) ^ 2));
    pocket_h = min(slot_h + 2, 2 * (base_h - 1.0 - sw_cz)); // keeps 1 mm of wall above it
    // lever slot
    translate([0, -cav.y / 2 - wall / 2, sw_cz])
        rotate([90, 0, 0])
            linear_extrude(wall + 1, center = true) rect([slot_len, slot_h], rounding = slot_h / 2 - 0.01);
    // outside pocket that thins the wall so more lever sticks out
    translate([0, -outer.y / 2 - 1 + (wall - sw_wall), sw_cz])
        rotate([90, 0, 0])
            linear_extrude(2, center = true) rect([slot_len + 6, pocket_h], rounding = min(1.5, pocket_h / 2 - 0.01));
    // room for the flange's ends in the cavity's rounded inside corners, so it sits flat on the wall
    translate([0, -cav.y / 2 - eps, sw_z - 0.2])
        cuboid([sw_flange.x + 0.4, sw_flange.y + 0.3, base_h], anchor = BOT + FRONT);
}

// Snap catch: a ridge with its apex toward +X and its base on the x = 0 plane. Its lower side (as
// assembled) is the long lead-in, its upper side the 45-degree face that holds.
module catch_ridge(depth, len, embed) {
    rotate([90, 0, 0]) linear_extrude(len, center = true)
        polygon([[-embed, -(depth + embed) * snap_lead], [depth, 0], [-embed, depth + embed]]);
}

module snap_grooves() {
    for (s = [-1, 1], y = bump_ys)
        translate([s * cav.x / 2, y, inner_top + bump_z])
            mirror([s < 0 ? 1 : 0, 0, 0]) catch_ridge(snap + 0.1, bump_len + 1, 0.5);
}

module base() {
    difference() {
        union() {
            offset_sweep(footprint(), height = base_h, bottom = os_chamfer(width = 0.6));
            wings();
        }
        translate([0, 0, floor_t])
            linear_extrude(base_h) rect(cav, rounding = inner_r);
        usb_hole();
        switch_cuts();
        snap_grooves();
    }
    translate([-cav.x / 2 - eps, -cav.y / 2 + ridge_at, floor_t - eps])
        cuboid(ridge + [eps, 0, 0], anchor = BOT + LEFT);
}

// ---------- board support (Z = 0 at its underside, which stands on the floor) ----------

module support() {
    w = cav.x - 0.5;
    y0 = -cav.y / 2 + support_batt;
    y1 = cav.y / 2 - 0.25;
    difference() {
        translate([0, (y0 + y1) / 2, 0]) linear_extrude(support_h)
            rect([w, y1 - y0], rounding = [1.6, 1.6, 0, 0]);
        translate([0, y0 - 1, -1]) cuboid([w - 2 * support_leg, y1 - support_back - y0 + 1, support_h + 2], anchor = BOT + FRONT);
        // room for the arms of the lid's corner posts, which reach below the board's edges
        for (s = [-1, 1]) translate([s * (pcb.x / 2 + 0.06), y0 - 1, support_h - 1.5])
            cuboid([5, bxy([0, -pcb.y / 2]).y + 4.5 - y0 + 1, 3], anchor = BOT + FRONT + (s > 0 ? LEFT : RIGHT));
    }
}

// ---------- lid (built with Z = 0 at its underside) ----------

module tab_slot2d() {
    s = 0.8; // slot width (wide enough not to fuse shut)
    // U-shaped slot: the tab hinges on its -Y end, its free end is just past the button
    translate(tab_c)
        difference() {
            translate([0, s / 2]) rect([press_tab.x + 2 * s, press_tab.y + s]);
            rect(press_tab);
            translate([0, -press_tab.y / 2 - s]) rect([press_tab.x + 2 * s + eps, 2 * s]);
        }
}

// L-shaped posts from the lid around the board's far corners, down past the PCB: with the
// USB-C receptacle in its wall opening they stop the board sliding or turning.
module board_fence() {
    e = 0.15; // clearance to the PCB edge
    t = 1.0;  // post thickness
    arm = 4.5;
    yb = -pcb.y / 2 - e;
    xs = pcb.x / 2 + e;
    h = inner_top - (board_z - 0.6);
    for (s = [-1, 1]) {
        c1 = bxy([s * (4.9 + xs + t) / 2, yb - t / 2]);
        translate([c1.x, c1.y, -h + eps]) cuboid([xs + t - 4.9, t, h], anchor = BOT, chamfer = 0.3, edges = BOT);
        c2 = bxy([s * (xs + t / 2), yb - t + arm / 2]);
        translate([c2.x, c2.y, -h + eps]) cuboid([t, arm, h], anchor = BOT, chamfer = 0.3, edges = BOT);
    }
}

module lid() {
    difference() {
        union() {
            offset_sweep(footprint(), height = lid_t, top = os_chamfer(width = top_edge_r));
            // lip on the two long walls, with two snap catches each
            for (s = [-1, 1]) {
                translate([s * (cav.x / 2 - lid_fit - lip_t / 2), mean(lip_y), -lip_h / 2 + eps])
                    cuboid([lip_t, lip_y[1] - lip_y[0], lip_h], chamfer = 0.3, edges = [BOT + (s > 0 ? RIGHT : LEFT)]);
                for (y = bump_ys)
                    translate([s * (cav.x / 2 - lid_fit), y, bump_z])
                        mirror([s < 0 ? 1 : 0, 0, 0]) catch_ridge(lid_fit + snap, bump_len, 0.2);
            }
            // tabs trapping the switch flange against the wall
            for (s = [-1, 1]) {
                x0 = sw_body.x / 2 + 0.6;
                x1 = sw_flange.x / 2 - 0.2;
                y0 = -cav.y / 2 + sw_flange.y + 0.15;
                h = inner_top - (sw_z + 1);
                translate([s * (x0 + x1) / 2, y0 + 0.6, -h / 2 + eps])
                    cuboid([x1 - x0, 1.2, h], chamfer = 0.3, edges = BOT);
            }
            board_fence();
            // pegs holding the PCB down
            for (p = peg_xy) {
                q = bxy(p);
                h = inner_top - (board_z + pcb.z);
                translate([q.x, q.y, -h + eps]) cyl(h = h, d = peg_d, anchor = BOT, chamfer1 = 0.3);
            }
        }
        // press tab: U-slot through the lid, and thinned from underneath
        translate([0, 0, -1]) linear_extrude(lid_t + 2) tab_slot2d();
        translate([tab_c.x, tab_c.y, -eps])
            cuboid([press_tab.x + 0.1, press_tab.y, (lid_t - tab_t) + eps], anchor = BOT);
        // LED window (through the tab) and reset pinhole
        translate([bxy(led_xy).x, bxy(led_xy).y, -1]) cyl(h = lid_t + 2, d = led_d, anchor = BOT);
        translate([bxy(reset_xy).x, bxy(reset_xy).y, -1]) cyl(h = lid_t + 2, d = reset_d, anchor = BOT);
        // antenna slot inside the lid, and the opening into it from below at the switch end
        translate([ant_x, ant_y0, lid_skin[0]]) cuboid([ant_slot.x, ant_slot.y, ant_slot_h], anchor = BOT + FRONT);
        translate([ant_x, ant_y0, -1]) cuboid([ant_slot.x, ant_entry, lid_skin[0] + 1 + eps], anchor = BOT + FRONT);
    }
    // nub under the press tab, from the tab's underside down to just above the button
    translate([btn.x, btn.y, nub_bot])
        cyl(h = (lid_t - tab_t) - nub_bot + eps, d = nub_d, anchor = BOT, chamfer1 = 0.3);
}

// ---------- fit test: the USB-C end of the base and lid ----------

ft_y = cav.y / 2 - fittest_len;
module fittest_base() {
    intersection() {
        base();
        translate([-50, ft_y, -1]) cube([100, 50, 50]);
    }
}
module fittest_lid() intersection() {
    lid();
    translate([-50, ft_y, -10]) cube([100, 50, 50]);
}

// ---------- reference parts ----------

module board() color("#2f6db5")
    translate([0, board_dy, board_z]) import("ref/xiao_nrf54lm20a.stl"); // from the board's STEP

module battery() {
    color("silver") translate([0, batt_cy, floor_t + 0.1])
        cuboid(batt, rounding = 1, edges = "Z", anchor = BOT);
}

module slide_switch() {
    y0 = -cav.y / 2;
    color("#222") {
        translate([0, y0 + sw_flange.y / 2, sw_cz]) cuboid([sw_flange.x, sw_flange.y, sw_flange.z]);
        translate([0, y0 + sw_flange.y + sw_body.y / 2, sw_cz]) cuboid(sw_body);
        translate([-sw_travel / 2, y0 - sw_lever.z / 2, sw_cz]) cuboid([sw_lever.x, sw_lever.z, sw_lever.y]);
    }
    color("gold") for (x = [-2.5, 0, 2.5])
        translate([x, y0 + sw_flange.y + sw_body.y + sw_pins / 2, sw_cz]) cuboid([0.6, sw_pins, 1.5]);
}

// the antenna in its slot, in lid coordinates
module antenna_fpc() color("#111")
    translate([ant_x, ant_y0 + ant_slot_fit.y / 2, lid_skin[0] + 0.1]) cuboid(antenna, anchor = BOT + FRONT);

module cable(pts, d = cable_d) for (i = [0 : len(pts) - 2])
    hull() for (p = [pts[i], pts[i + 1]]) translate(p) sphere(d = d, $fn = 12);

// the antenna's cable: out of the slot's opening, along under the lid, down onto the U.FL connector
module coax() color("#444") let (u = bxy(ufl_xy), z = inner_top - coax_d / 2 - 0.15)
    cable([[ant_x, ant_y0 + 1, inner_top + lid_skin[0] - 0.3], [ant_x, ant_y0 + ant_entry - 1, z], [u.x, u.y - 2, z],
           [u.x, u.y, board_z + pcb.z + 2.5]], coax_d);

// the two plugged pairs, lying along the battery behind the switch
module jst_at(x) color("ivory") translate([x, -cav.y / 2 + 11 + jst.x / 2, batt_top + 0.1])
    cuboid([jst.y, jst.x, jst.z], anchor = BOT);
module jst_pair() jst_at(-5);
module jst_pair_b() jst_at(5);

module support_in_place() translate([0, 0, floor_t]) support();
module antenna_in_place() translate([0, 0, inner_top]) antenna_fpc();

module contents() {
    if (show_parts) { board(); battery(); slide_switch(); jst_pair(); jst_pair_b();
        coax(); color("#c9a227") support_in_place(); }
}

// ---------- output ----------

echo(str("inner_top=", inner_top, " total_h=", total_h));

if (part == "none") {} // values only, for checks/interference.py
else if (part == "base") base();
else if (part == "lid") rotate([180, 0, 0]) translate([0, 0, -lid_t]) lid();
else if (part == "support") support();
else if (part == "fittest_base") fittest_base();
else if (part == "fittest_lid") rotate([180, 0, 0]) translate([0, 0, -lid_t]) fittest_lid();
else if (part == "plate") {
    translate([-(outer.x / 2 + wing_len + 3), 0, 0]) base();
    translate([outer.x / 2 + 5, 0, 0]) rotate([180, 0, 0]) translate([0, 0, -lid_t]) lid();
    translate([outer.x + wing_len + 12, 0, 0]) support();
}
else if (part == "section") {
    difference() {
        union() { color("#e8a33c") base(); color("#7fb2d9") translate([0, 0, inner_top]) { lid(); antenna_fpc(); } }
        translate([-50, -50, -1]) cube([50, 100, 50]);
    }
    difference() { contents(); translate([-50, -50, -1]) cube([50, 100, 50]); }
}
else {
    color("#e8a33c") base();
    translate([0, 0, inner_top + explode]) { color("#7fb2d9", explode > 0 ? 0.85 : 1) lid(); antenna_fpc(); }
    contents();
}
