// Lid off and walls cut down: battery at the switch end, support under the board at the USB-C end.
include <../../lib/BOSL2/std.scad>
use <../toe_pedal.scad>
$fn = 48;
difference() { color("#e8a33c") base(); translate([-60, -60, 2.5]) cube([120, 120, 60]); }
board(); battery(); slide_switch(); jst_pair(); jst_pair_b(); color("#c9a227") support_in_place();
