// iDropper enclosure: two-piece shell (lid + bottom) and a separate diffuser dome.
// Units: mm. x runs from the nose (x = 0) to the tail, y across, z up.
// The axis (y = 0, z = 0) runs through the sensor window and the Jewel's
// center LED. The halves split at z = 0. Each half carries half of the
// shroud and half of the slot that clamps the dome's lip.
//
// Order, nose to tail (held like a TV remote, thumb on the button):
//   sensor | bay A: rocker (ON toward the nose), button | XIAO |
//   bay B: screen (lid) over the battery (bottom) | Jewel | dome
// The screen's pin row, the XIAO's USB-C side and the battery's leads all
// face the nose, so every wire runs forward to the XIAO.
//
// Printing: lid on its flat top, bottom on its underside, seam faces up.
// The barrel nose overhangs the bed, so it needs supports underneath.
// The dome prints standing on its lip.
//
// part = "assembly" | "cutaway" | "lid" | "bottom" | "dome"
//        | "lid_print" | "bottom_print" | "dome_print"
// Export an STL from the command line, for example:
//   openscad -o stl/lid.stl -D 'part="lid_print"' idropper.scad

include <params.scad>

part = "assembly";
ghosts = true;  // show the electronics as simple blocks (assembly and cutaway only)

// ---------- Body cross-section: a "D" with a flat lid ----------
body_w      = 42.6;  // outside width. The screen (37.1 wide) sets this.
body_top    = 15.4;  // axis to the top of the lid
body_bot    = 15.6;  // axis to the bottom
bottom_flat = 0.6;   // shaved off the bottom so it sits flat (about 26 mm wide)
corner_r    = 3;     // rounding along the lid's top edges
wall        = 2.0;   // side and bottom walls. The lid is lid_t thick.
squareness  = 4;     // 2 = true half-ellipse; higher is boxier. 2 clips the XIAO.
top_in      = body_top - lid_t;  // inside of the lid

// ---------- Sensor: Adafruit AS7343 (6477) ----------
sen      = [25.4, 17.78, 1.6];  // width, height, thickness
sen_win  = [12.70, 9.18];       // window center from the board's lower-left corner
sen_led  = 6.70;                // white LED, this far above the window
nose_len = 10;    // shroud bore: tip to the sensor's component space
pocket_d = 3.2;   // room for the sensor's front-side parts (connectors are 2.9 tall)
                  // tip to sensor = nose_len + pocket_d. Keep it ~13: signal drops fast with distance.
post     = 4.0;   // corner posts and lips that hold the board
tab_t    = 1.5;   // thickness of the lips behind each board

// ---------- Barrel nose ----------
tip_id     = 17;  // bore, centered on the window. Must clear the LED (top 8.05 above the window).
tip_wall   = 1.6;
barrel_len = 2;   // straight part before the taper
taper_len  = 16;  // body to barrel
tip_od     = tip_id + 2*tip_wall;

// ---------- Bay A: rocker, then button ----------
rocker_cut  = [19.8 + 0.2, 12.9 + 0.2];  // ZF cutout for a 2-3 mm panel, +0.1 per side. Fit-tested: good.
rocker_len  = 20.8;  // bezel length along the axis (3D model)
rocker_body = 18.6;  // body length below the panel
btn_hole    = 16.4;  // M16 thread + clearance. Fit-tested: good.
btn_nut     = 25;    // hex nut across corners

// ---------- XIAO ESP32-S3 (USB-C down, parts facing the nose) ----------
// Its flat back, with the BAT pads, faces the battery.
xiao       = [17.8, 21.0];  // width, length
xiao_pcb_t = 1.2;           // from the 3D model. Check with calipers.
xiao_parts = 3.36;          // USB-C height above the PCB (3D model)
xiao_usb_w = 9.02;          // USB-C shell width (3D model)
xiao_usb_c = 0.15;          // clearance per side in the floor's connector-shaped hole
xiao_cradle_h = 1.5;        // floor cradle grips the board's bottom corners up to here; the lowest pins start ~1.9 up
xiao_cradle_y = 7.6;        // cradle jaws start here (|y|); the BOOT/RESET buttons sit at |y| 5-7 beside the USB-C
xiao_usb_out = 1.5;         // USB-C overhang past the board edge
xiao_drop  = 13.3;          // axis to the board's USB end
xiao_grip_front_y = [-3.4, 6.0]; // front jaw span (y): bare PCB between the antenna connector (y -6.2..-3.6) and the pin holes (centers ±7.62, rings from ~6.8)
xiao_grip_front   = 3.2;          // front jaw depth below the top edge: bare PCB down to the shield can (starts 3.4 down)
xiao_grip_back_y  = 6.0;          // back jaw span |y|: ~0.8 clear of the pin-hole rings and their solder joints
xiao_grip_back    = 6.0;          // back jaw depth: the BAT pads start ~9.7 below the top edge
xiao_back_gap = 3.0;        // room to solder wires to the BAT pads on the XIAO's back

// ---------- Screen: GMT020-02-8P (pin row toward the nose) ----------
scr_pcb    = [62.0, 37.1];  // along the axis, across
scr_holes  = [58.0, 28.0];
scr_glass  = [51.2, 35.7];
scr_aa     = [40.8, 30.6];  // lit area
scr_glass_off = 5.88;       // pin-row edge of the PCB to the glass (3D model; drawing says 5.4)
scr_aa_off = scr_glass_off + 2.44;  // pin-row edge of the PCB to the lit area
scr_glass_h = 2.98;         // PCB front face to glass front face (3D model)
scr_boss_d = 4.6;           // the glass is 2.41 from the front holes, so the bosses stay thin
scr_screw_hole = self_tap_d;
scr_screw_depth = 4.0;
win_margin = 0.5;           // window overlap past the lit area, per side

// ---------- Battery: 503040, snaps into a pocket from above ----------
bat      = [42, 30, 5];
bat_z    = -12.0;   // underside of the battery
bat_lip  = 1.3;     // snap lips overhang the long edges by this much (1.0 went in too easily)
bat_wall = 1.2;     // side walls; thin so they flex when the battery is pressed in

// ---------- Stripboard: snaps into a pocket on the bay-A floor, under the button ----------
sb      = [26.3, 13.9, 1.6];  // length (x) x width (y) x thickness: the cut board, measured with calipers; thickness assumed 1.6
sb_x1   = 60.0;               // its end toward the XIAO (clear of the USB-C hole and the middle posts)
sb_rib  = 1.5;                // ribs under the empty edge strips: the solder joints hang clear of the floor
sb_lip  = 0.55;               // snap lips on all four sides, 45-degree lead-in on top
sb_wall = 0.9;                // four separate walls (open corners, clear of the ribs) so each one flexes.
                              // A closed ring of walls is too stiff for the board to snap in.
sb_gap  = 1.0;                // open corner between a side wall and an end wall

// ---------- Jewel ----------
jewel_r     = 11.5;
jewel_t     = 1.6;
jewel_led_h = 1.63;
jewel_front_lip = 10.0;  // the front lip leaves this radius open for the wires
jewel_rear_lip  = 11.1;  // the LEDs reach radius 11.0, so the rear lip starts just outside

// ---------- Diffuser dome (separate, translucent) ----------
dome_r    = 12.5;   // outside radius
dome_wall = 1.0;
lip_r     = 14.0;   // the lip around the dome's base
lip_t     = 1.5;
dome_fit  = 0.1;    // per side in the lip's slot. Fit-tested: snug.
end_wall  = 1.5;    // shell wall behind the lip

// ---------- Seam lip: a rim on the bottom half that sits just inside the lid's walls ----------
seam_lip_w = 1.0;
seam_lip_h = 2.0;

// ---------- Closing screws: 6x M2.5 x 10 self-tapping, from below into the lid's posts ----------
tower_d    = 7.0;
lid_boss_h = 7.0;   // post in the lid; the screw bites ~6 mm of it
head_d     = 5.4;   // counterbore for the screw head
clamp      = 4.0;   // plastic under the screw head

// ---------- Positions along the axis (computed) ----------
x_sen_front = nose_len + pocket_d;
x_sen_back  = x_sen_front + sen[2];
x_bayA      = x_sen_back + fit + tab_t;          // bay A starts behind the sensor's lip
x_body      = barrel_len + taper_len;            // the flat lid starts here
x_rock      = max(x_bayA, x_body) + 1 + rocker_len/2;
x_btn       = x_rock + rocker_body/2 + 0.5 + btn_nut/2;   // the nut clears the rocker's body
x_parts0    = x_btn + btn_nut/2;                 // front of the XIAO's USB-C
x_xf        = x_parts0 + xiao_parts;             // XIAO PCB, parts face (front)
x_xb        = x_xf + xiao_pcb_t;                 // XIAO PCB, flat back with the BAT pads
x_grip1     = x_xb + fit + 1.5;                  // back of the lid's XIAO grip
x_scr       = x_grip1 + 1.0;                     // screen PCB front (pin-row) edge
x_bat_stop  = x_xb + xiao_back_gap;              // battery's front stops; the leads pass between them
x_bat       = x_bat_stop + 1.2 + fit;            // battery's front (wire end)
x_bat1      = x_bat + bat[0];
sb_x0       = sb_x1 - sb[0];
z_sb0       = -(body_bot - wall) + sb_rib;   // stripboard underside
z_sb1       = z_sb0 + sb[2];
x_jewel     = x_scr + scr_pcb[0] + 0.5;          // the screen sets bay B's length
x_jewel_pcb = x_jewel + 1.2 + fit;
x_led_top   = x_jewel_pcb + jewel_t + jewel_led_h;
x_dome      = x_led_top + 0.3;                   // front face of the dome's lip
x_end       = x_dome + lip_t + dome_fit + end_wall;

x_scr_mid  = x_scr + scr_pcb[0]/2;
x_aa       = x_scr + scr_aa_off + scr_aa[0]/2;   // lit area sits toward the pin end
z_scr_pcb  = top_in - scr_glass_h;               // screen PCB front face

z_xiao_bot = -xiao_drop;
z_xiao_top = z_xiao_bot + xiao[1];

// One pair of screws beside each board: sensor, XIAO, Jewel. The rear pair
// sits just ahead of the screen's rear screws so a driver and the screw heads
// clear the posts (at x_jewel - 6 the posts blocked them).
// The middle pair sits between the button nut and the XIAO grip's front jaw.
// Lined up with the XIAO they would block the screen from going in.
scr_head_d = 4.5;   // M2.5 pan head on the screen screws
mid_post_gap = 1.0; // post to the front face of the XIAO grip's front jaw
screw_x = [x_bayA + 6, x_xf - fit - 1.5 - mid_post_gap - tower_d/2,
           x_scr_mid + scr_holes[0]/2 - scr_head_d/2 - 1.75 - tower_d/2];
screw_y = body_w/2 - wall - 3.5;

// ---------- Profiles ----------
function se_pts(a, b, n, steps=60) =
  [for (i = [0:steps]) let(t = 180 + 180*i/steps, c = cos(t), s = sin(t))
     [a*sign(c)*pow(abs(c), 2/n), -b*pow(abs(s), 2/n)]];
function corner_pts(cx, cz, r, t0) = [for (i = [0:10]) [cx + r*cos(t0 + 9*i), cz + r*sin(t0 + 9*i)]];
function d_profile(a, b, top, r) = concat(se_pts(a, b, squareness),
  corner_pts(a - r, top - r, r, 0), corner_pts(-a + r, top - r, r, 90));

module outer_2d() intersection() {
  polygon(d_profile(body_w/2, body_bot, body_top, corner_r));
  translate([-50, -body_bot + bottom_flat]) square(100);
}
module inner_2d() polygon(d_profile(body_w/2 - wall, body_bot - wall, top_in, max(corner_r - wall, 0.5)));

// 2D shape in (y, z), extruded along x from x0
module along_x(x0, len) translate([x0, 0, 0]) rotate([90, 0, 90]) linear_extrude(len) children();
module disk_x(x0, len, r) translate([x0, 0, 0]) rotate([0, 90, 0]) cylinder(r=r, h=len);
module box(lo, hi) translate(lo) cube(hi - lo);
module envelope() {
  disk_x(0, barrel_len + 0.01, tip_od/2);
  hull() {
    disk_x(barrel_len, 0.01, tip_od/2);
    along_x(barrel_len + taper_len, 0.01) outer_2d();
  }
  along_x(barrel_len + taper_len, x_end - barrel_len - taper_len) outer_2d();
}

// ---------- The shell before it's split ----------
module sensor_cuts() {
  sy = -sen_win[0];  sz = -sen_win[1];  // board lower-left corner, from the axis
  module board(g=0) translate([sy - g, sz - g]) square([sen[0] + 2*g, sen[1] + 2*g]);
  // corner posts and tabs reach 1 mm past the board so they stay joined to the walls
  module corners() for (i = [0, 1], j = [0, 1])
    translate([sy + i*(sen[0] - post) - (1 - i), sz + j*(sen[1] - post) - (1 - j)]) square(post + 1);
  disk_x(-1, nose_len + 1.01, tip_id/2);  // shroud bore
  along_x(nose_len, pocket_d + 0.01) difference() { board(fit); corners(); }
  along_x(x_sen_front, sen[2] + fit + 0.01) board(fit);
  along_x(x_sen_back + fit, tab_t + 0.02) difference() { board(fit); corners(); }
}

module tail_cuts() {
  x1 = x_jewel + 1.2;              // Jewel slot
  x2 = x1 + jewel_t + 2*fit;       // rear lip
  disk_x(x_jewel - 0.01, 1.22, jewel_front_lip);
  disk_x(x1, jewel_t + 2*fit, jewel_r + fit);
  disk_x(x2 - 0.01, 1.02, jewel_rear_lip);
  disk_x(x2 + 1.0, x_dome - x2 - 1.0, 11.6);                          // room for the LEDs
  disk_x(x_dome - dome_fit, lip_t + 2*dome_fit, lip_r + dome_fit);    // the dome's lip slot
  disk_x(x_dome + lip_t + dome_fit - 0.01, end_wall + 0.02, dome_r + dome_fit);  // dome exits here
}

module body() {
  difference() {
    envelope();
    along_x(x_bayA, x_jewel - x_bayA) inner_2d();  // bays A and B (connected around the XIAO)
    sensor_cuts();
    tail_cuts();
  }
}

// Seam lip: a rim along both side walls of the bottom half, standing just
// inside the lid's walls, so the halves line up. It stops around the screw towers.
module seam_lip() {
  y_in = body_w/2 - wall - fit;  // the lid's inner wall face, less the fit gap
  difference() {
    for (s = [-1, 1]) {
      box([x_body + 1, s > 0 ? y_in - seam_lip_w : -y_in, -0.5],
          [x_jewel - 1, s > 0 ? y_in : -y_in + seam_lip_w, seam_lip_h]);
      // ledge below the seam joining the rim to the wall
      box([x_body + 1, s > 0 ? y_in - seam_lip_w : -body_w/2 + wall/2, -1.5],
          [x_jewel - 1, s > 0 ? body_w/2 - wall/2 : -y_in + seam_lip_w, 0]);
    }
    for (x = screw_x, s = [-1, 1]) translate([x, s*screw_y, -1]) cylinder(d=tower_d + 1.5, h=seam_lip_h + 2);
  }
}

// ---------- Lid ----------
module screen_bosses() for (i = [-1, 1], j = [-1, 1])
  translate([x_scr_mid + i*scr_holes[0]/2, j*scr_holes[1]/2, z_scr_pcb]) cylinder(d=scr_boss_d, h=scr_glass_h + 0.5);
module screen_holes() for (i = [-1, 1], j = [-1, 1])
  translate([x_scr_mid + i*scr_holes[0]/2, j*scr_holes[1]/2, z_scr_pcb - 0.01])
    cylinder(d=scr_screw_hole, h=scr_screw_depth);

module screen_window() {
  w = [scr_aa[0] + 2*win_margin, scr_aa[1] + 2*win_margin];
  hull() {  // 45-degree chamfer, wider on the outside
    translate([x_aa, 0, top_in - 0.01]) cube([w[0], w[1], 0.02], center=true);
    translate([x_aa, 0, body_top + 0.01]) cube([w[0] + 2*lid_t, w[1] + 2*lid_t, 0.02], center=true);
  }
}

// Lid grip: clamps the bare PCB near the XIAO's top edge, so the lid alone holds
// the board upright (assemble with the lid upside down on the table). A bridge
// sits on the top edge, a back jaw runs down the flat back, and a front jaw
// presses on the bare parts face between the antenna connector and the edge
// pads, above the shield can. Nothing touches the antenna connector or the
// castellated pins.
module xiao_grip() {
  fy = xiao_grip_front_y;
  box([x_xf - fit - 1.5, fy[0], z_xiao_top - xiao_grip_front], [x_xf - fit, fy[1], top_in + 0.5]);              // front jaw
  box([x_xb + fit, -xiao_grip_back_y, z_xiao_top - xiao_grip_back], [x_grip1, xiao_grip_back_y, top_in + 0.5]);   // back jaw
  box([x_xf - fit - 1.5, fy[0], z_xiao_top + fit], [x_grip1, fy[1], top_in + 0.5]);                                 // bridge
}

module tower(x, s, z0, z1) translate([x, s*screw_y, z0]) cylinder(d=tower_d, h=z1 - z0);

module lid() {
  difference() {
    union() {
      intersection() { body(); box([-1, -50, 0], [x_end + 1, 50, 50]); }
      intersection() {
        envelope();
        union() {
          screen_bosses();
          xiao_grip();
          for (x = screw_x, s = [-1, 1]) tower(x, s, 0, lid_boss_h);
        }
      }
    }
    screen_window();
    screen_holes();
    // keep the bosses 0.25 mm off the glass (the pin-end two would touch it otherwise)
    translate([x_scr + scr_glass_off - 0.25, -scr_glass[1]/2 - 0.25, z_scr_pcb - 0.01])
      cube([scr_glass[0] + 0.7 + 0.5, scr_glass[1] + 0.5, scr_glass_h + 0.02]);
    translate([x_btn, 0, top_in - 1]) cylinder(d=btn_hole, h=lid_t + 2);
    translate([x_rock, 0, body_top]) cube([rocker_cut[0], rocker_cut[1], 2*lid_t + 2], center=true);
    for (x = screw_x, s = [-1, 1]) translate([x, s*screw_y, -0.01])
      cylinder(d=self_tap_d, h=lid_boss_h + 0.02);   // pilot for the self-tapping screw
    tail_cuts();
  }
}

// ---------- Bottom ----------
// Snap-in pocket: press the battery straight down. The side lips have a
// 45-degree lead-in on top and a flat underside. End stops (no lips) keep it
// from sliding; the leads exit forward between the front stops.
module battery_holder() {
  b = bat[1]/2 + fit;           // inner face of the side walls
  u = bat_z + bat[2] + 0.3;     // underside of the lips
  for (s = [-1, 1]) box([x_bat + 2, s*8 - 0.75, -15], [x_bat1 - 2, s*8 + 0.75, bat_z]);   // rails under it
  for (s = [-1, 1])
    box([x_bat_stop, s > 0 ? 6 : -11, -15], [x_bat_stop + 1.2, s > 0 ? 11 : -6, bat_z + 3]);
  box([x_bat1 + fit, -11, -15], [x_bat1 + fit + 1.2, 11, bat_z + 3]);
  for (m = [0, 1]) mirror([0, m, 0]) {
    box([x_bat, b, -15], [x_bat1, b + bat_wall, u + bat_lip + 0.2]);
    along_x(x_bat, bat[0])
      polygon([[b - bat_lip, u], [b + 0.01, u], [b + 0.01, u + bat_lip + 0.2], [b - bat_lip, u + 0.2]]);
  }
}

// Stripboard pocket: ribs under the two empty edge strips, four separate thin walls
// (open corners, like the battery holder) with snap lips (sb_lip). The lips only overhang the empty margins.
module stripboard_holder() {
  hw = sb[1]/2 + fit;  x0 = sb_x0 - fit;  x1 = sb_x1 + fit;
  u = z_sb1 + 0.1;                      // underside of the lips
  top = u + sb_lip + 0.2;
  for (m = [0, 1]) mirror([0, m, 0]) {
    box([x0 + 0.6, sb[1]/2 - 2.0, -16], [x1 - 0.6, hw - 0.5, z_sb0]);              // rib, kept off the walls
    box([x0, hw, -16], [x1, hw + sb_wall, top]);                                     // side wall
    along_x(x0, x1 - x0) polygon([[hw - sb_lip, u], [hw + 0.01, u], [hw + 0.01, top], [hw - sb_lip, u + 0.2]]);
  }
  ew = hw - sb_gap;                     // end walls stop short of the side walls: open corners
  for (e = [[x0 - sb_wall, x0, 1], [x1, x1 + sb_wall, -1]]) {                         // end walls + lips
    box([e[0], -ew, -16], [e[1], ew, top]);
    xi = e[2] > 0 ? x0 : x1;  d = e[2];
    translate([0, ew, 0]) rotate([90, 0, 0]) linear_extrude(2*ew)
      polygon([[xi + d*sb_lip, u], [xi - d*0.01, u], [xi - d*0.01, top], [xi + d*sb_lip, u + 0.2]]);
  }
}

// Connector-shaped hole: only the USB-C receptacle shows. Its face sits ~0.2 mm
// inside the outer surface, so the cable's plug body just butts against the shell.
module usb_cuts() {
  usb_x = (x_parts0 + x_xf)/2;
  hx = (x_xf - x_parts0)/2 + xiao_usb_c;   // half the hole's thickness (along x), also the end radius
  hy = xiao_usb_w/2 + xiao_usb_c;
  translate([usb_x, 0, -30]) hull() for (s = [-1, 1])
    translate([0, s*(hy - hx), 0]) cylinder(r=hx, h=30 + z_xiao_bot + 0.5);
}

// Floor cradle: two U-channels grab the XIAO's bottom corners (front jaw, back
// jaw, side stop) and the board sits on their floor, so it stands upright with
// the lid off. Corners only: the USB-C and BOOT/RESET buttons are in the middle
// of the parts side, and the BAT pads are on the back.
module xiao_cradle() for (m = [0, 1]) mirror([0, m, 0])
  difference() {
    box([x_xf - fit - 1.2, xiao_cradle_y, -16], [x_xb + fit + 1.2, xiao[0]/2 + fit + 1.2, z_xiao_bot + xiao_cradle_h]);
    box([x_xf - fit, 0, z_xiao_bot], [x_xb + fit, xiao[0]/2 + fit, 0]);
  }

module bottom() {
  difference() {
    union() {
      intersection() { body(); box([-1, -50, -50], [x_end + 1, 50, 0]); }
      intersection() {
        envelope();
        union() {
          battery_holder();
          stripboard_holder();
          xiao_cradle();
          for (x = screw_x, s = [-1, 1]) tower(x, s, -body_bot - 1, 0);
        }
      }
      seam_lip();
    }
    usb_cuts();
    for (x = screw_x, s = [-1, 1]) translate([x, s*screw_y, 0]) {
      translate([0, 0, -30]) cylinder(d=screw_clear_d, h=30.01);
      translate([0, 0, -30]) cylinder(d=head_d, h=30 - clamp);
    }
    tail_cuts();
  }
}

// ---------- Diffuser dome (z = 0 is the lip's front face) ----------
module dome() {
  difference() {
    union() {
      cylinder(r=lip_r, h=lip_t);
      intersection() { sphere(r=dome_r, $fn=96); translate([-50, -50, 0]) cube(100); }
    }
    intersection() { sphere(r=dome_r - dome_wall, $fn=96); translate([-50, -50, -0.01]) cube(100); }
  }
}

// ---------- Electronics, for checking fit ----------
module electronics() {
  color("green") translate([x_sen_front, -sen_win[0], -sen_win[1]]) cube([sen[2], sen[0], sen[1]]);
  color("white") translate([x_sen_front - 0.8, -1.5, sen_led - 1.4]) cube([0.8, 3, 2.8]);
  color("royalblue") {
    translate([x_xf, -xiao[0]/2, z_xiao_bot]) cube([xiao_pcb_t, xiao[0], xiao[1]]);
    translate([x_parts0, -xiao_usb_w/2, z_xiao_bot - xiao_usb_out]) cube([xiao_parts, xiao_usb_w, 7.5]);
  }
  color("darkblue") translate([x_scr, -scr_pcb[1]/2, z_scr_pcb - 1.6]) cube([scr_pcb[0], scr_pcb[1], 1.6]);
    color("black") translate([x_scr + scr_glass_off, -scr_glass[1]/2, z_scr_pcb]) cube([scr_glass[0], scr_glass[1], scr_glass_h]);
  // screen screws: pan heads under the PCB, threads up into the bosses
  color("gold") for (i = [-1, 1], j = [-1, 1])
    translate([x_scr_mid + i*scr_holes[0]/2, j*scr_holes[1]/2, z_scr_pcb - 1.6]) {
      translate([0, 0, -1.8]) cylinder(d=scr_head_d, h=1.8);
      cylinder(d=2.5, h=1.6 + scr_screw_depth - 0.5);
    }
  color("silver") translate([x_bat, -bat[1]/2, bat_z]) cube(bat);
  color("#c8a26b") translate([sb_x0, -sb[1]/2, z_sb0]) cube(sb);   // stripboard
  color("silver") translate([x_btn, 0, 0]) {
    translate([0, 0, body_top]) cylinder(d=17.8, h=2);
    translate([0, 0, body_top + 2]) cylinder(d=12.4, h=1.5);
    translate([0, 0, top_in - 3]) cylinder(d=btn_nut, h=3, $fn=6);
    translate([0, 0, body_top - 21.1]) cylinder(d=13, h=21.1);
  }
  color("red") translate([x_rock, 0, 0]) {
    translate([0, 0, body_top + 1.6]) cube([rocker_len, 15, 3.3], center=true);
    translate([0, 0, body_top - 20.8/2]) cube([rocker_body, 12.9, 20.8], center=true);
  }
  color("dimgray") translate([x_jewel_pcb, 0, 0]) rotate([0, 90, 0]) cylinder(r=jewel_r, h=jewel_t);   // Jewel
}

module dome_placed() translate([x_dome, 0, 0]) rotate([0, 90, 0]) dome();

// ---------- Output ----------
if (part == "lid") lid();
if (part == "bottom") bottom();
if (part == "dome") dome();
if (part == "lid_print") translate([0, 0, body_top]) rotate([180, 0, 0]) lid();       // flat top on the bed
if (part == "bottom_print") translate([0, 0, body_bot - bottom_flat]) bottom();      // flat underside on the bed
if (part == "dome_print") dome();                                                    // standing on its lip
if (part == "assembly") {
  color("#333") lid();
  color("#555") bottom();
  color("white", 0.7) dome_placed();
  if (ghosts) electronics();
}
if (part == "cutaway") {
  difference() {
    union() { color("#333") lid(); color("#555") bottom(); color("white") dome_placed(); }
    box([-5, 0, -50], [x_end + 20, 50, 50]);
  }
  if (ghosts) electronics();
}

echo(str("Body: ", x_dome + dome_r, " long incl. dome, ", body_w, " wide, ", body_top + body_bot - bottom_flat, " tall"));
echo(str("Nose tip to button center: ", x_btn, ", button center to dome tip: ", x_dome + dome_r - x_btn));
echo(str("Rocker x ", x_rock, ", button x ", x_btn, ", XIAO back ", x_xb, ", screen ", x_scr, "-", x_scr + scr_pcb[0],
         ", battery ", x_bat, "-", x_bat1, ", Jewel ", x_jewel));
echo(str("Stripboard pocket: x ", sb_x0, "-", sb_x1, ", board top at z ", z_sb1, ", room for parts up to z -5.7 (button): ", -5.7 - z_sb1, " mm"));
echo(str("Screws x: ", screw_x, ", M2.5 x ", clamp + lid_boss_h - 1, " self-tapping"));
echo(str("Screen screw holes: ", scr_glass_h + lid_t - scr_screw_depth, " mm of plastic left under the lid face"));
echo(str("Gap, center LED to dome: ", x_dome + dome_r - dome_wall - x_led_top));
// The button's hex nut must turn past the middle posts (25 across corners)
echo(str("Middle posts: ", norm([screw_x[1] - x_btn, screw_y]) - tower_d/2 - btn_nut/2, " mm clear of the button nut's corners, ",
         x_scr - (screw_x[1] + tower_d/2), " mm ahead of the screen"));
// Screen screw heads must clear the case screw posts
for (sx = screw_x, i = [-1, 1], j = [-1, 1])
  let(hx = x_scr_mid + i*scr_holes[0]/2, hy = j*scr_holes[1]/2,
      gap = norm([hx - sx, hy - sign(hy)*screw_y]) - tower_d/2 - scr_head_d/2)
  if (gap < 1.0) echo(str("WARNING: screen screw at x=", hx, " is ", gap, " mm from the case post at x=", sx));
// Snap-wall bending strain (cantilever from the floor): 3 t d / (2 L^2). PLA is fine to ~3%.
let(fl = -(body_bot - wall),
    Ls = z_sb1 + 0.1 + sb_lip + 0.2 - fl,  ds = sb_lip - fit,
    Lb = bat_z + bat[2] + 0.3 + bat_lip + 0.2 - fl, db = bat_lip - fit)
  echo(str("Snap walls: stripboard ", Ls, " mm tall, ", ds, " mm flex, strain ", 100*1.5*sb_wall*ds/(Ls*Ls),
           "%; battery (works) ", Lb, " mm tall, ", db, " mm flex, strain ", 100*1.5*bat_wall*db/(Lb*Lb), "%"));
