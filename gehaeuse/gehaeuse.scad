// Enclosure for the 16x32 LED hourglass: diffuser grid + frame (two halves each), plywood back.
// Coordinates: x across (0..PW), y along (0..PL) = plywood edges, z from the front face backwards.
// Every part is modelled in its assembled position. The frame prints in that pose (front down);
// both halves are the same part, the lower one turned by 180 deg.
//
// openscad -D 'teil="rahmen"' -o rahmen.stl gehaeuse.scad
// teil: rahmen | diffusor | rueckwand (2D, for the drilling template) | alles

teil = "alles";

// ---------- dimensions (mm) ----------
PW = 160;          // plywood / LED area width
PL = 320;          // plywood / LED area length (two 16x16 panels)
SEAM = PL / 2;     // panel border = split line of frame and diffuser
CLR = 1.0;         // clearance plywood edge -> frame inner wall, each side
WALL = 3;          // frame side wall
LIP = 1.6;         // front lip thickness
CELL = 10;         // LED pitch
WEB = 1.2;         // grid wall thickness
SCREEN = 0.8;      // diffuser screen thickness (4 layers at 0.2)
GRID_H = 8;        // grid height = distance screen -> PCB
PCB = 1.0;         // LED panel + adhesive
PLY = 8;           // front plywood
FIT_Z = 0.4;       // play in the front channel (use foam if it rattles)
LEDGE1 = 2.5;      // ledge behind the plywood, inward
LEDGE1_T = 2;
ZONE = 14;         // depth from plywood back to back plate front (electronics ~10)
BACK = 3;          // back plate (plywood)
LEDGE2 = 3;        // back plate rests on this ledge, inward
LEDGE2_T = 1.6;
R_OUT = 4;         // outer corner radius
RND = 1.5;         // radius of all outer edges at the front and back face
BOSS_C = 12;       // corner boss size
BOSS_S = 9.5;      // seam boss: inward depth (from inner wall)
BOSS_SL = 12;      // seam boss: length along y
SCREW_PILOT = 2.5; // pilot hole for 3x12 screws
SCREW_DEPTH = 11;
SCREW_HOLE = 3.4;  // hole in the back plate
JACK_D = 8;        // DC jack panel hole in the back plate (DC-099, M8)
JACK = [PW / 2, 40];  // jack position in the back plate (plywood coordinates)
ORN = 1.2;         // ornament: crossed, flattened strands on the outside, this far out
ORN_P = 20;        // ornament period along the wall (divides PW and SEAM)

// derived z levels
Z_DIFF = LIP;                      // diffuser screen front
Z_PCB = Z_DIFF + SCREEN + GRID_H;  // PCB front (grid rests here)
Z_PLY = Z_PCB + PCB;               // plywood front
Z_A = Z_PLY + PLY + FIT_Z;         // end of front channel = ledge1 front face
Z_BP = Z_PLY + PLY + ZONE;         // back plate front face
DEPTH = Z_BP + BACK;               // total depth, back plate flush

// inner frame rectangle
IX0 = -CLR; IX1 = PW + CLR;
IY0 = -CLR; IY1 = PL + CLR;
// visible opening: lip covers the outer grid wall
OPEN = WEB / 2;

// screw positions in the back plate (x, y), plywood coordinates
SCREWS = [
  [5.5, 6], [PW - 5.5, 6], [5.5, PL - 6], [PW - 5.5, PL - 6],
  [4.5, SEAM - 7], [PW - 4.5, SEAM - 7], [4.5, SEAM + 7], [PW - 4.5, SEAM + 7],
];

// vent holes in the back plate: fields at both ends and in the middle (it stands on every side)
VENT_D = 6;
VENT_PITCH = 12;
VENT_COLS = 6;
VENT_ROWS = 2;
VENT_FIELDS_Y = [14, SEAM - VENT_PITCH / 2, PL - 14 - VENT_PITCH];  // top field clears the jack  // first row of each field
VENTS = [for (fy = VENT_FIELDS_Y, r = [0 : VENT_ROWS - 1], c = [0 : VENT_COLS - 1])
  [PW / 2 + (c - (VENT_COLS - 1) / 2) * VENT_PITCH, fy + r * VENT_PITCH]];
// touch copper pads (~20x20) glued inside the back plate: centre x, y (plywood coordinates, seen from the front)
TOUCH_SIZE = 20;
TOUCH = [["A", PW - 40, 95], ["B", 40, 95]];

$fn = 48;

// Rounded front/back edges: slices (z, inset) along a quarter circle of radius RND at both faces.
// Every outer shape is the hull of its sections, each shrunk by `inset`.
ROUND_STEPS = [0, 22.5, 45, 67.5, 90];
ROUND = concat(
  [for (a = ROUND_STEPS) [RND * (1 - cos(a)), RND * (1 - sin(a))]],
  [for (a = ROUND_STEPS) [DEPTH - RND * (1 - cos(a)), RND * (1 - sin(a))]]);

module rrect(x0, y0, x1, y1, r) {
  translate([x0 + r, y0 + r]) offset(r = r) square([x1 - x0 - 2 * r, y1 - y0 - 2 * r]);
}

module slab(z0, z1) { translate([0, 0, z0]) linear_extrude(z1 - z0) children(); }
// a 0.01 thick section at z (kept inside [0, DEPTH])
module thin(z) { slab(min(max(z - 0.005, 0), DEPTH - 0.01), min(max(z - 0.005, 0), DEPTH - 0.01) + 0.01) children(); }

// ---------- frame ----------
module frame_full_outer() {
  ox0 = IX0 - WALL; ox1 = IX1 + WALL; oy0 = IY0 - WALL; oy1 = IY1 + WALL;
  hull() for (s = ROUND) thin(s[0]) rrect(ox0 + s[1], oy0 + s[1], ox1 - s[1], oy1 - s[1], R_OUT - s[1]);
}

// ring between the inner rectangle and an inset of it, over [z0, z1]
module ledge_ring(inset, z0, z1) {
  slab(z0, z1) difference() {
    rrect(IX0 - 1, IY0 - 1, IX1 + 1, IY1 + 1, 0.01);
    rrect(IX0 + inset, IY0 + inset, IX1 - inset, IY1 - inset, 0.01);
  }
}

// ledge whose underside is chamfered at 45 deg (prints without support, front down)
module ledge_chamfered(inset, z_top, t) {
  difference() {
    slab(z_top - t - inset, z_top) rrect(IX0 - 1, IY0 - 1, IX1 + 1, IY1 + 1, 0.01);
    hull() {
      slab(z_top - t - inset - 0.01, z_top - t - inset) rrect(IX0, IY0, IX1, IY1, 0.01);
      slab(z_top - t, z_top + 0.01) rrect(IX0 + inset, IY0 + inset, IX1 - inset, IY1 - inset, 0.01);
    }
  }
}

// boss region in the x-z plane at the left wall: from the wall to `depth`, underside 45 deg from ledge1
module boss_profile_x(depth) {
  polygon([
    [IX0 - 1, Z_A], [IX0 + LEDGE1, Z_A], [IX0 + depth, Z_A + depth - LEDGE1],
    [IX0 + depth, Z_BP], [IX0 - 1, Z_BP],
  ]);
}

// boss along the left wall, y range [y0, y1]
module boss_left(depth, y0, y1) {
  translate([0, y1, 0]) rotate([90, 0, 0]) linear_extrude(y1 - y0) boss_profile_x(depth);
}

// corner boss at the left/front-end corner (x and y small): both wall profiles intersected
module boss_corner() {
  intersection() {
    boss_left(BOSS_C, IY0 - 1, IY0 + BOSS_C);
    rotate([0, 0, 90]) boss_left(BOSS_C, -IX0 - BOSS_C, -IX0 + 1);  // same profile along the end wall (IX0 == IY0)
  }
}

module bosses_half() {
  boss_corner();
  translate([PW, 0, 0]) mirror([1, 0, 0]) boss_corner();
  boss_left(BOSS_S, SEAM - BOSS_SL - 1, SEAM - 1);
  translate([PW, 0, 0]) mirror([1, 0, 0]) boss_left(BOSS_S, SEAM - BOSS_SL - 1, SEAM - 1);
}

module screw_pilots() {
  for (s = SCREWS) translate([s[0], s[1], Z_BP - SCREW_DEPTH]) cylinder(d = SCREW_PILOT, h = SCREW_DEPTH + 1);
}

// ---------- ornament ----------
// One X per period: two flattened round strands run diagonally from the front to the back edge and
// cross halfway back; at the edges they merge with the neighbouring X. Each strand is sheared so every
// horizontal section is the same half ellipse: no overhang beyond the lean (~21 deg), prints front
// down without support.
ORN_W = ORN_P / 2;           // strand width along the wall
ORN_S = ORN_P * 0.69;        // sideways run from front to back edge
module strand(u0, dir) {
  hull() for (s = ROUND) thin(s[0])
    translate([u0 + dir * ORN_S * s[0] / DEPTH, 0]) scale([ORN_W / 2 - s[1], max(ORN - s[1], 0.01)]) circle(r = 1, $fn = 32);
}
// lattice on a wall lying along u in [u0, u1], outward = -y here; symmetric about u = k * ORN_P
module lattice(u0, u1) {
  intersection() {
    translate([u0, -ORN - 1, 0]) cube([u1 - u0, ORN + 1, DEPTH]);
    union() for (k = [floor(u0 / ORN_P) - 2 : ceil(u1 / ORN_P) + 2]) {
      strand(k * ORN_P - ORN_S / 2, 1);
      strand(k * ORN_P + ORN_S / 2, -1);
    }
  }
}
module ornament_full() {
  ox0 = IX0 - WALL; ox1 = IX1 + WALL; oy0 = IY0 - WALL; oy1 = IY1 + WALL;
  // walls, lattice coordinate u = plywood coordinate so the pattern is symmetric about the seam
  translate([0, oy0, 0]) lattice(ox0 + R_OUT, ox1 - R_OUT);                                       // front end
  translate([0, oy1, 0]) mirror([0, 1, 0]) lattice(ox0 + R_OUT, ox1 - R_OUT);                     // back end
  translate([ox0, 0, 0]) rotate([0, 0, -90]) mirror([1, 0, 0]) lattice(oy0 + R_OUT, oy1 - R_OUT); // left
  translate([ox1, 0, 0]) rotate([0, 0, 90]) lattice(oy0 + R_OUT, oy1 - R_OUT);                    // right
  // corner posts, flush with the strands
  for (x = [ox0 + R_OUT, ox1 - R_OUT], y = [oy0 + R_OUT, oy1 - R_OUT])
    hull() for (s = ROUND) thin(s[0]) translate([x, y]) circle(r = R_OUT + ORN - s[1], $fn = 48);
}

// upper half (y < SEAM) in assembled position; the lower half is the same part turned by 180 deg
module frame_half() {
  difference() {
    union() {
      difference() {
        union() { frame_full_outer(); ornament_full(); }
        slab(LIP, DEPTH + 1) rrect(IX0, IY0, IX1, IY1, 0.01);
        slab(-1, LIP + 1) rrect(OPEN, OPEN, PW - OPEN, PL - OPEN, 0.01);
      }
      intersection() {
        union() {
          ledge_ring(LEDGE1, Z_A, Z_A + LEDGE1_T);
          ledge_chamfered(LEDGE2, Z_BP, LEDGE2_T);
          bosses_half();
        }
        slab(0, DEPTH) rrect(IX0 - 1, IY0 - 1, IX1 + 1, IY1 + 1, 0.01);
      }
    }
    screw_pilots();
    translate([-50, SEAM, -1]) cube([PW + 100, PL, DEPTH + 2]);
  }
}

// ---------- diffuser ----------
// upper half in assembled position: screen + grid, outer walls on three sides, half wall at the seam
module diffuser_half() {
  x0 = IX0; x1 = IX1; y0 = IY0; y1 = SEAM;
  slab(Z_DIFF, Z_DIFF + SCREEN) rrect(x0, y0, x1, y1, 0.01);
  slab(Z_DIFF + SCREEN - 0.01, Z_PCB) intersection() {
    rrect(x0, y0, x1, y1, 0.01);
    union() {
      for (i = [0 : PW / CELL]) translate([i * CELL - WEB / 2, y0 - 1]) square([WEB, y1 - y0 + 2]);
      for (j = [0 : SEAM / CELL]) translate([x0 - 1, j * CELL - WEB / 2]) square([x1 - x0 + 2, WEB]);
      // outer walls reach the frame
      translate([x0, y0]) square([WEB / 2 + CLR, y1 - y0]);
      translate([x1 - WEB / 2 - CLR, y0]) square([WEB / 2 + CLR, y1 - y0]);
      translate([x0, y0]) square([x1 - x0, WEB / 2 + CLR]);
    }
  }
}

// ---------- back plate (2D) ----------
module back_plate_2d() {
  difference() {
    square([PW, PL]);
    for (s = SCREWS) translate(s) circle(d = SCREW_HOLE);
    for (v = VENTS) translate(v) circle(d = VENT_D);
    translate(JACK) circle(d = JACK_D);
  }
}

// ---------- output ----------
// The frame prints front face down, which is its assembled pose; the diffuser screen goes on the bed.
if (teil == "rahmen") frame_half();
else if (teil == "diffusor") translate([0, 0, -Z_DIFF]) diffuser_half();
else if (teil == "rueckwand") back_plate_2d();
else if (teil == "alles") {
  color("darkgreen") frame_half();
  color("darkgreen") translate([PW, PL, 0]) rotate([0, 0, 180]) frame_half();
  color("white") diffuser_half();
  color("white") translate([PW, PL, 0]) rotate([0, 0, 180]) diffuser_half();
  color("tan") slab(Z_PLY, Z_PLY + PLY) square([PW, PL]);
  color("tan") slab(Z_BP, DEPTH) back_plate_2d();
}

// echo the numbers other tools need (export.sh reads them)
echo(str("MASSE ", "{\"PW\":", PW, ",\"PL\":", PL, ",\"SEAM\":", SEAM, ",\"CLR\":", CLR, ",\"WALL\":", WALL,
  ",\"DEPTH\":", DEPTH, ",\"Z_DIFF\":", Z_DIFF, ",\"Z_PCB\":", Z_PCB, ",\"Z_PLY\":", Z_PLY, ",\"PLY\":", PLY,
  ",\"Z_BP\":", Z_BP, ",\"BACK\":", BACK, ",\"PCB\":", PCB, ",\"JACK\":", JACK, ",\"ORN\":", ORN,
  ",\"JACK_D\":", JACK_D, ",\"SCREW_HOLE\":", SCREW_HOLE, ",\"LEDGE1\":", LEDGE1, ",\"BOSS_S\":", BOSS_S,
  ",\"SCREWS\":", SCREWS, ",\"VENTS\":", VENTS, ",\"VENT_D\":", VENT_D, ",\"TOUCH_SIZE\":", TOUCH_SIZE,
  ",\"TOUCH\":", [for (t = TOUCH) [t[1], t[2]]], ",\"TOUCH_NAMES\":\"", TOUCH[0][0], TOUCH[1][0], "\"}"));
