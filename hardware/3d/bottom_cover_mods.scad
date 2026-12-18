// OpenChess plastic-PCB build: modifications to the BottomCover
// - enlarged PCB recess for a 7 x 9 cm perfboard (original: 50 x 70 mm)
// - frame for a 5360105 LiPo (5.3 x 60 x 105 mm)
// - engraved "USB" marker: this edge goes to the wall with the USB-C cutout
//
// The original BottomCover mesh is NOT part of this repo (MakerWorld model 1953392).
// Export it from the 3MF in its original coordinates and pass the path:
//   openscad -D 'cover="BottomCover.stl"' -o BottomCover_mod.stl bottom_cover_mods.scad
//
// Cover coordinates: plate from z=2.8 (inside face, clips point to -z) to z=4.2 (outside).

cover = "BottomCover.stl";

inner_face = 2.8;     // inside face of the plate
plate_top  = 4.2;     // outside face of the plate
recess_floor = 3.6;   // original recess depth: 0.6 mm plate left

// --- PCB recess -----------------------------------------------------------
recess = [75, 95];    // fits a 70 x 90 mm perfboard with 2.5 mm margin

// --- battery frame --------------------------------------------------------
bat      = [60, 105, 5.3];
clear    = 1.0;       // per side, LiPos may swell slightly
wall     = 1.5;
frame_h  = 4.0;
bat_center = [80, 33]; // along the +x wall, below the charger module corner (+x,+y)
notch_w  = 22;        // cable exit on the +y end (towards the charger module)

eps = 0.01;

module recess_cut() {
  translate([-recess[0]/2, -recess[1]/2, inner_face - 1])
    cube([recess[0], recess[1], (recess_floor - inner_face) + 1]);
}

module battery_frame() {
  in  = [bat[0] + 2*clear, bat[1] + 2*clear];
  out = [in[0] + 2*wall, in[1] + 2*wall];
  translate([bat_center[0], bat_center[1], inner_face - frame_h])
    difference() {
      translate([-out[0]/2, -out[1]/2, 0]) cube([out[0], out[1], frame_h + 0.2]);
      translate([-in[0]/2, -in[1]/2, -1]) cube([in[0], in[1], frame_h + 2]);
      // cable notch on the +y end
      translate([-notch_w/2, in[1]/2 - 1, -1]) cube([notch_w, wall + 2, frame_h + 2]);
    }
}

module usb_marker() {
  // engraved 0.4 mm into the inside face, mirrored so it reads from the inside
  translate([90, 106, inner_face - eps])
    mirror([1, 0, 0])
      linear_extrude(0.4 + eps) {
        translate([0, -4]) text("USB", size = 5, halign = "center", valign = "center",
                                font = "Liberation Sans:style=Bold");
        polygon([[-3, 1], [3, 1], [0, 5]]);   // arrow towards the USB wall (+y)
      }
}

difference() {
  union() {
    import(cover, convexity = 6);
    battery_frame();
  }
  recess_cut();
  usb_marker();
}
