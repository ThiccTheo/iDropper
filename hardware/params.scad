// Shared numbers for every part. Units: mm.
// Change a value here, then re-export the STLs (see the export line at the top of idropper.scad).

$fn = 64;

// --- Printer fit (tune these for your printer) ---
fit = 0.25;  // gap per side where one part slides into another

// --- Screws: M2.5 thread-forming (self-tapping) into printed pilot holes ---
self_tap_d = 2.2;         // pilot hole. Go 2.1 if screws feel loose, 2.3 if posts crack.
screw_clear_d = 2.9;      // an M2.5 screw passes through freely

// --- Shell ---
lid_t = 2.4;  // lid wall. The rocker's clips need a 2.0-3.0 panel (ZF datasheet).
