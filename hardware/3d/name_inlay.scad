// Name on the board border (outer wall of a player side), engraved or as a two-colour inlay (OrcaSlicer).
//
// The board ("Board" object of the plastic-PCB 3MF) is printed upside down. This script builds the text
// upright, on the outer face of a player wall, then flips it into the print orientation. Load the STL into the
// Board object as one of:
//   - negative part (recommended): the text is engraved 1 mm deep, single colour, no extra tool changes;
//   - modifier with the black filament (RingMask, extruder 3): a flush two-colour inlay, but two extra tool
//     changes on every layer of the text height.
//
//   openscad -o name_inlay.stl -D 'name="YOUR NAME"' name_inlay.scad
//
// Coordinates are object-local (origin = centre of the Board object, as in the 3MF). In Orca, set the
// part's position (object coordinates) to x = -(HALF - 0.4), y = 0, z = 0 if it is not placed there already
// (x = -121.1 for the full board, -31.1 for the 2x2 test board).
//
// Which wall: the checker pattern allows only the two walls perpendicular to the USB-C wall as player sides
// (light square in each player's right-hand corner). side = -1 puts the name on the wall where the USB-C side
// is to the player's right, side = +1 on the opposite player wall.
//
// Preview with the original parts (meshes exported locally from the 3MF, not part of this repository):
//   openscad -o preview.png -D 'name="..."' -D preview=true -D 'border="border.stl"' -D 'usbc="usbc.stl"' name_inlay.scad

name    = "YOUR NAME";
font    = "Avenir Next:style=Demi Bold";
caps    = true;       // set the name in capitals
size    = 7.0;        // cap height in mm (wall is 20.8 mm tall)
spacing = 1.25;       // letter spacing factor
depth   = 1.0;        // depth into the 3 mm wall (engraving or inlay)
side    = -1;         // -1: USB-C wall to the player's right, +1: other player wall
z_off   = 0;          // vertical offset of the text centre on the wall (upright, + = towards the top)

preview = false;
border  = "";
usbc    = "";
dark    = "";       // optional: dark squares mesh, to check the checker orientation

HALF = 121.5;         // half the outer board size: 121.5 for the full board (243 mm), 31.5 for the 2x2 test board

function upper(s) = chr([for (c = s) let(o = ord(c)) (o >= 97 && o <= 122) ? o - 32 : o]);

// text on the outer face of the left player wall (X = -HALF), upright frame:
// reading direction -Y (viewer outside, facing +X), letters up +Z, visible face towards -X
module text_upright() {
    translate([-(HALF - depth), 0, z_off])
        multmatrix([[0, 0, -1, 0], [-1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 0, 1]])
            linear_extrude(depth + 0.2)
                text(caps ? upper(name) : name, size = size, font = font, spacing = spacing,
                     halign = "center", valign = "center");
}

// upright -> print orientation: the board is flipped about the X axis
module to_print() { rotate([180, 0, 0]) children(); }

module modifier() {
    to_print() rotate([0, 0, side < 0 ? 0 : 180]) text_upright();
}

if (!preview) {
    modifier();
} else {
    // show everything upright, as the player sees the board
    rotate([180, 0, 0]) {
        color("white", 0.9) import(border);
        color("red") import(usbc);
        if (dark != "") color([0.3, 0.3, 0.35]) import(dark);
        color([0.15, 0.15, 0.17]) modifier();
    }
}
