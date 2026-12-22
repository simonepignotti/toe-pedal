// The fit test pieces as they go together: base end with its battery stand-in, spacer, board, lid end.
include <../../lib/BOSL2/std.scad>
use <../toe_pedal.scad>
$fn = 48;
color("#e8a33c") fittest_base();
color("#c9a227") spacer_in_place();
board();
color("#7fb2d9", 0.85) translate([0, 0, 14.02 + 12]) fittest_lid();
