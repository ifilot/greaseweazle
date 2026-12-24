// Greaseweazle-EZ | enclosure revision 3 | mm
// X to the right (USB), Y to the back (flat cable), Z up from the inside floor.
// X and Y are KiCad X-70 and 50-Y.
//
// The board sits on pegs in the base. The lid only touches the base: four
// spigots around the screws align the halves, so the screws merely clamp.
layout = "assembled"; // [assembled,exploded,print,bottom,top,test]
fastener = "nut";     // [nut:M3 nuts slid into the lid, selftap:screws cut into the lid]
vents = true;

/* [Fit] */
spigot_gap = 0.20;    // around each spigot, on the radius
board_gap = 0.40;     // between the board edge and the case
peg_d = 2.9;          // pegs in the 3.2 mm holes of the board
hold_gap = 0.15;      // between the lid posts and the board
nut_w = 5.8;          // M3 nut, 5.5 across the flats
nut_h = 2.6;          // M3 nut, 2.4 high
pilot_d = 2.7;        // selftap only
clearance_d = 3.4;
head_d = 6.6;

/* [Mouse ears] */
mouse_ears = true;
first_layer = 0.20;   // match this to the slicer
ear_diameter = 16;
ear_gap = 0.4;
tab_width = 1.5;

/* [Hidden] */
$fn = 64;
eps = 0.01;
layer = 0.2;
wall = 2;
floor_t = 2;
seam = 8;
roof = 14;
ceiling = 11;
corner = 4;
chamfer = 0.8;
groove = 0.4;

// board
bx0 = -45.87; bx1 = 49.38; by0 = -23.787; by1 = 25.87;
under = 3;                      // underside of the board: room for solder tails
top_z = under + 1.6;
holes = [[-42.06,14.44],[-42.06,-19.85],[45.57,14.44],[45.57,-19.85]];

// screws, outside the board
spigot_r = 3.1;
socket_r = spigot_r + spigot_gap;
boss_r = socket_r + 1.2;
seat = 4;                       // head of the M3 x 8 screw
socket_z = 6;
nut_z = 8.4;
tip = seat + 8;
off = board_gap + boss_r;       // board edge to screw
x0 = bx0 - off - socket_r - wall;
x1 = bx1 + off + socket_r + wall;
y0 = by0 - board_gap - wall;
y1 = by1 + board_gap + wall;
cx = (x0+x1)/2; cy = (y0+y1)/2;
w = x1-x0; d = y1-y0;
sx = [bx0-off, bx1+off];
sy = [y0+wall+socket_r, y1-wall-socket_r];

// connectors
ux = 35.41; uz = top_z + 1.6;
ix = -5.23; idc_w = 52.4;
power_x = 37.3;

assert(nut_z + nut_h <= ceiling + eps);
assert(tip > nut_z + 2.4 && tip < roof - 1);

module box(a,b) { translate(a) cube(b-a); }
module rr(w,d,r) { offset(r=r) square([w-2*r,d-2*r],center=true); }
module screws() { for(i=[0,1],j=[0,1]) translate([sx[i],sy[j]]) children(); }

module skin(z0,z1,lower,upper) {
    translate([cx,cy]) hull()
        for(p=[[z0,lower],[z0+lower,0],[z1-upper,0],[z1-eps,upper]])
            translate([0,0,p[0]]) linear_extrude(eps)
                rr(w-2*p[1],d-2*p[1],corner-p[1]);
}

// Round hole d in the roof of a wider pocket, printable without support: first
// two straight bridges, then a square, then the circle. Pocket roof at z = 0.
module bridged_hole(d,pocket,h) {
    intersection() {
        translate([-pocket/2,-d/2,-eps]) cube([pocket,d,layer+eps]);
        translate([0,0,-1]) cylinder(d=pocket,h=3);
    }
    translate([-d/2,-d/2,0]) cube([d,d,2*layer]);
    cylinder(d=d,h=h);
}

// Column in each corner, joined to both outer walls.
module columns(z0,z1) {
    for(i=[0,1],j=[0,1]) translate([0,0,z0]) linear_extrude(z1-z0) hull() {
        translate([sx[i],sy[j]]) circle(r=boss_r);
        translate([i==0?x0+wall-.5:x1-wall-.5+eps, sy[j]-boss_r]) square([.5,2*boss_r]);
        translate([sx[i]-boss_r, j==0?y0+wall-.5:y1-wall-.5+eps]) square([2*boss_r,.5]);
    }
}

// Shared by both halves, so that the seam cannot cause a step.
module usb_cut() {
    box([ux-5,y0-eps,uz-2.1],[ux+5,by0,uz+2.2]);
    // room for the moulded grip of the plug
    translate([ux,y0-eps,uz]) rotate([-90,0,0]) linear_extrude(1.2+eps)
        offset(r=2) square([13.6-4,8.4-4],center=true);
}

module base() {
    difference() {
        union() {
            difference() {
                skin(-floor_t,seam,chamfer,groove);
                box([x0+wall,y0+wall,0],[x1-wall,y1-wall,seam+1]);
            }
            intersection() { skin(-floor_t,seam,chamfer,groove); columns(-floor_t,seam); }
            for(p=holes) translate([p.x,p.y,-eps]) {
                cylinder(r1=4.6,r2=3.2,h=under+eps);
                cylinder(d=peg_d,h=top_z-.5);
                translate([0,0,top_z-.5]) cylinder(d1=peg_d,d2=peg_d-.8,h=.4);
            }
            // under the pin header, which is pressed when a jumper is fitted
            for(x=[-1,11.6]) translate([x,-4,-eps]) cylinder(r1=3,r2=1.8,h=under-.1);
        }
        screws() {
            translate([0,0,-floor_t-eps]) cylinder(d=head_d,h=seat+floor_t+eps);
            translate([0,0,-floor_t-eps]) cylinder(d1=head_d+1,d2=head_d,h=.5);
            translate([0,0,seat]) bridged_hole(clearance_d,head_d,socket_z-seat+eps);
        }
        // Sockets: round at the left, stretched along X at the right.
        for(i=[0,1],j=[0,1]) translate([sx[i],sy[j],0]) {
            hull() for(s=[-1,1]) translate([s*.25*i,0,socket_z]) cylinder(r=socket_r,h=seam);
            hull() for(s=[-1,1]) translate([s*.25*i,0,seam-.5]) cylinder(r1=socket_r,r2=socket_r+.6,h=.6);
        }
        box([ix-idc_w/2,y1-wall-eps,top_z-.4],[power_x,y1+eps,seam+1]);
        usb_cut();
    }
}

module nut_pocket(j) {
    side = j==0 ? 1 : -1;       // slides in from the middle of the end wall
    hexr = nut_w/2/cos(30);
    translate([0,0,nut_z]) linear_extrude(nut_h+eps) difference() {
        hull() for(y=[0,side*12]) translate([0,y]) rotate(90) circle(r=hexr,$fn=6);
        // a light click keeps the nut in place
        for(s=[-1,1]) translate([s*(nut_w/2+.35),side*(hexr+.5)]) circle(r=.6,$fn=24);
    }
    // the bearing face is a bridge when the lid is printed upside down
    translate([0,0,nut_z]) mirror([0,0,1]) bridged_hole(clearance_d,nut_w,nut_z-socket_z+1);
    translate([0,0,nut_z]) cylinder(d=clearance_d,h=tip+.6-nut_z);
}

module lid() {
    difference() {
        union() {
            difference() {
                skin(seam,roof,groove,chamfer);
                box([x0+wall,y0+wall,seam-1],[x1-wall,y1-wall,ceiling]);
            }
            intersection() { skin(seam,roof,groove,chamfer); columns(seam,roof); }
            screws() {
                translate([0,0,socket_z+.7]) cylinder(r=spigot_r,h=seam-socket_z-.7+eps);
                translate([0,0,socket_z+.3]) cylinder(r1=spigot_r-.4,r2=spigot_r,h=.4+eps);
            }
            for(p=holes) translate([p.x,p.y,top_z+hold_gap]) {
                cylinder(r=3.4,h=ceiling-top_z);
                translate([0,0,ceiling-top_z-hold_gap-1.5]) cylinder(r1=3.4,r2=4.9,h=1.5+eps);
            }
            // loose lip along the front: stiffens the seam and blocks light
            for(x=[[-38,24]]) hull() {
                box([x[0],y0+wall+.4,seam-1.1],[x[1],y0+wall+1.8,ceiling+eps]);
                box([x[0]+.4,y0+wall+.8,seam-1.5],[x[1]-.4,y0+wall+1.6,ceiling]);
            }
            box([-38,y0+wall-eps,ceiling-1.5],[24,y0+wall+.5,ceiling+eps]);
        }
        if(fastener=="nut")
            for(i=[0,1],j=[0,1]) translate([sx[i],sy[j]]) nut_pocket(j);
        else screws() {
            translate([0,0,socket_z]) cylinder(d=clearance_d,h=1.2);
            translate([0,0,socket_z+1.2-eps]) cylinder(d1=clearance_d,d2=pilot_d,h=.5);
            cylinder(d=pilot_d,h=tip+.6);
        }
        // flat cable, power, pins with WRITE ENABLE, JP1
        box([ix-idc_w/2,16.75,seam-1],[ix+idc_w/2,y1+eps,roof+eps]);
        box([ix,y1-wall-eps,seam-1],[power_x,y1+eps,ceiling+1.35]);
        box([22,13,seam],[power_x,y1+eps,ceiling+1.35]);
        window([2.45,-12.4],[8.95,4.2]);
        window([26.8,3.6],[30.8,10.1]);
        usb_cut();
        for(y=[-16.04,-18.58]) translate([-1.395,y,ceiling-eps]) {
            cylinder(d=2,h=roof);
            translate([0,0,roof-ceiling-.4]) scale([1,.72,1]) cylinder(r1=1,r2=1.45,h=.42);
        }
        // pin 1 of the flat cable
        translate([0,0,roof-.5]) linear_extrude(1)
            polygon([[-33.9,17],[-33.9,20],[-32.4,18.5]]);
        if(vents) for(row=[0:2],i=[0:2-row])
            translate([-20.04+(i+row/2)*2.25*sqrt(3),-8.34-row*3.375,ceiling-eps])
                rotate(30) cylinder(r=1.5,h=roof,$fn=6);
    }
}

module window(a,b) {
    box([a.x,a.y,ceiling-eps],[b.x,b.y,roof+eps]);
    hull() {
        box([a.x,a.y,roof-.8],[b.x,b.y,roof-.8+eps]);
        box([a.x-.8,a.y-.8,roof],[b.x+.8,b.y+.8,roof+eps]);
    }
}

// Discs beside the corners, on a tab of one layer.
ear_distance = corner + ear_gap + ear_diameter/2;
module ears() {
    if(mouse_ears) for(s=[-1,1],t=[-1,1])
        translate([s*(w/2-corner),t*(d/2-corner)]) rotate(atan2(t,s))
            linear_extrude(first_layer) {
                translate([ear_distance,0]) circle(d=ear_diameter);
                translate([0,-tab_width/2]) square([ear_distance,tab_width]);
            }
}
module print_bottom() { translate([-cx,-cy,floor_t]) base(); }
module print_top() { translate([-cx,cy,roof]) rotate([180,0,0]) lid(); }

if(layout=="assembled" || layout=="exploded") {
    base();
    color("SlateGray") translate([0,0,layout=="exploded"?30:0]) lid();
}
else if(layout=="test") {
    // The left end of both halves: spigots, screws and nuts, in one small print.
    translate([w/2,-d/2-2]) intersection() { print_bottom(); box([-w/2-1,-d/2-1,-1],[-w/2+14,d/2+1,30]); }
    translate([w/2,d/2+2]) intersection() { print_top(); box([-w/2-1,-d/2-1,-1],[-w/2+14,d/2+1,30]); }
}
else {
    if(layout!="top") { print_bottom(); ears(); }
    if(layout!="bottom") translate([0,layout=="print"?d+28:0]) { print_top(); ears(); }
}
echo(size=[w,d,roof+floor_t]);
