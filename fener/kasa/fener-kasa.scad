// HAS Fener kasası: Heltec WiFi LoRa 32 V3 + tekli 18650 yuvası
// HAS Fener case: Heltec WiFi LoRa 32 V3 + single 18650 holder
//
// ÖNCE KENDİ KARTINI VE PİL YUVANI KUMPASLA ÖLÇ. Aşağıdaki değerler tahmini tipik ölçülerdir,
// bu kasa henüz basılıp denenmedi. / MEASURE YOUR OWN BOARD AND HOLDER FIRST. The values below are
// assumed typical sizes; this case has never been printed or test-fitted.
//
// Baskı / print: desteksiz, PETG ya da ASA (PLA güneşte yumuşar). Gövde ağzı yukarı, kapak DIŞ yüzü
// tablada, düğme ince ucu tablada (kenarlık/brim aç), tıpa TPU. 0,2 mm katman, 4 duvar.
// No supports. Body opening up, lid OUTER face on the bed, button tip on the bed (use a brim), plug in TPU.
//
// Malzeme / hardware: 6 x M3x12 havşa başlı vida (countersunk), 2 mm O-ring kordonu (~28 cm),
// 5,5 x 1 mm O-ring (düğme), SMA pigtail (IPEX), 1 mm şeffaf levha (pencere) + silikon, çift taraflı bant.
//
// Asılınca: halka ve anten üstte, USB altta (su akıp gitsin). / Hung: loop and antenna up, USB down.
// Anten takılı değilken cihazı çalıştırma. / Never power the radio without the antenna.
// DÜĞMEYİ DENE: bırakınca hemen geri gelmeli. Takılı kalırsa fener yardım çağrısı gönderir (3 sn) ya da
// açılmaz (PRG basılıyken program yükleme kipi). Sürtünüyorsa deliği büyüt ya da daha ince O-ring kullan.
// TEST THE BUTTON: it must spring back at once. A stuck PRG sends a help call after 3 s, or keeps the
// board in download mode at power-up. If it drags, ream the bore or fit a thinner O-ring.
//
// STL: openscad -D 'part="body"' -o body.stl fener-kasa.scad   (body | lid | button | plug)

part = "print";   // print | body | lid | button | plug | assembly | exploded

/* [Kart / board — ÖLÇ / MEASURE] */
board_l   = 50.2;  // boy / length, USB ucundan diğer uca
board_w   = 25.5;  // en / width
pcb_t     = 1.6;
top_h     = 4.0;   // PCB üstünden OLED tepesine / PCB top to top of OLED
bot_h     = 4.6;   // PCB altındaki en yüksek parça / tallest part under the PCB
usb_over  = 1.0;   // USB soketinin PCB kenarından taşması / receptacle overhang
usb_z     = 1.6;   // USB merkezi, PCB üstünden / USB centre above PCB top
prg_x     = 4.0;   // PRG düğmesi: USB tarafındaki PCB kenarından / from the USB-side PCB edge
prg_y     = 8.5;   // PCB orta çizgisinden; düğmen diğer taraftaysa -8.5 / from centre line, flip sign if needed
btn_h     = 1.8;   // düğme tepesi, PCB üstünden / switch top above PCB
oled_x    = 26.0;  // görünen ekranın merkezi, USB kenarından / screen centre from USB edge
oled_y    = 0.0;   // orta çizgiden / from centre line
oled_w    = 24.0;  // pencere boyu (kart boyunca) / window along the board
oled_h    = 13.0;  // pencere eni / window across

/* [Pil yuvası / cell holder — ÖLÇ / MEASURE] */
holder_l  = 78.0;
holder_w  = 21.5;
holder_h  = 20.0;  // pil takılıyken toplam yükseklik / total height with the cell in
lead_room = 2.0;   // her uçta kablo/pabuç payı / room for leads or lugs at each end

/* [Kasa / case] */
fit        = 0.3;   // gevşeklik / clearance per side
floor_t    = 2.4;
lid_t      = 4.0;
cord_d     = 2.0;   // conta kordonu / gasket cord diameter
lip        = 1.1;   // conta yuvasının iki yanındaki duvar / wall on each side of the groove
r_in       = 1.0;   // iç köşe yarıçapı; büyürse kare pil yuvası köşeye takılır / larger fouls the square holder
divider_t  = 1.6;
screw_pilot = 2.5;  // M3 vida plastiğe diş açar / M3 cuts its own thread
screw_clear = 3.4;
screw_depth = 12;
ear_r      = 4.0;
sma_d      = 6.6;   // SMA pigtail deliği / bulkhead hole
sma_wall   = 2.6;   // somun için iç taraftan inceltilmiş duvar / wall thinned for the nut
usb_w      = 12.5;  // kablo fişinin gövdesi için cep / pocket for the cable overmould
usb_h      = 6.8;
usb_web    = 1.0;   // cebin dibinde kalan duvar / wall left at the pocket floor
loop_d     = 7.0;   // ip ya da kablo bağı / cord or zip tie
loop_t     = 6.0;
stem_d     = 6.0;   // düğme mili / button stem
tip_d      = 3.5;
oring_cs   = 1.0;
pane_t     = 1.2;   // pencere levhası yuvası / pane seat depth
pane_m     = 2.5;   // levha kenar payı / pane margin around the window

$fn = 64;

/* [Hesaplanan / derived — dokunma / do not edit] */
groove_w = cord_d * 1.2;
groove_d = cord_d * 0.75;          // ~%25 ezilme / squeeze
wall     = lip + groove_w + lip;
// USB cebi conta yuvasının altında kalmalı / the USB pocket must stay below the gasket groove
lid_to_pcb = max(usb_z + usb_h/2 + groove_d + 1.0, top_h + 0.6);
L  = max(holder_l + 2*lead_room, usb_over + board_l + 24);        // 24: pigtail ve SMA payı / room for pigtail
W  = holder_w + 2*fit + divider_t + board_w + 2*fit;
D  = max(holder_h + 1.0, bot_h + 0.4 + pcb_t + lid_to_pcb);
z_top = D - lid_to_pcb;            // PCB üst yüzü / PCB top face
z_bot = z_top - pcb_t;
x0    = -L/2;                      // USB ucundaki iç yüz / inner face at the USB end
pcb_x0 = x0 + usb_over;
pcb_x1 = pcb_x0 + board_l;
pcb_y1 = W/2 - fit;
pcb_y0 = pcb_y1 - board_w;
pcb_yc = (pcb_y0 + pcb_y1)/2;
btn_x  = pcb_x0 + prg_x;
btn_y  = pcb_yc + prg_y;
btn_below = D - (z_top + btn_h + 0.3);          // düğme ucu ile anahtar arasında 0,3 / 0.3 gap
flange_d  = tip_d + 5;
gland_d   = stem_d + 1.7*oring_cs;
gland_h   = oring_cs + 0.2;
well_h    = 1.2;
screw_off = lip + groove_w + 2.5;               // contanın dışında / outside the gasket
screws = [for (x = [-L/2 + 5, 0, L/2 - 5], y = [-1, 1]) [x, y*(W/2 + screw_off)]];
sma_z  = D/2;

echo(dis_boy = L + 2*wall, dis_en = 2*(W/2 + screw_off + ear_r), dis_yukseklik = floor_t + D + lid_t);
assert(btn_below > (flange_d - tip_d)/2, "düğme ucu çok kısa / button tip too short: check top_h, btn_h");
assert(lid_t - gland_h - well_h >= 1.0, "kapak ince / lid too thin for the button seal");

module rrect(x, y, r) { offset(r = r) square([x - 2*r, y - 2*r], center = true); }
module cavity2d(grow = 0) { offset(r = grow) rrect(L, W, r_in); }
module outline2d() {
  union() {
    cavity2d(wall);
    // vida kulakları gövdeye kaynaşık / screw ears merged into the side walls
    for (s = screws) hull() {
      translate(s) circle(ear_r);
      translate([s[0], sign(s[1])*(W/2 + 1)]) square([2*ear_r, 1], center = true);
    }
  }
}

module box(x, y, z) { translate([x[0], y[0], z[0]]) cube([x[1]-x[0], y[1]-y[0], z[1]-z[0]]); }

// kart yatağı: 4 köşe ayağı, ara duvar, uç dayamaları, USB ucunda iki tırnak
// board bed: 4 corner posts, divider, end stops, two hold-down lips at the USB end
module board_bed() {
  p = 2.8;                         // lehimli pin sırasına (kenardan ~3,5) değmez / clears header pins
  yd1 = pcb_y0 - fit;              // ara duvarın kart tarafı / divider face at the board
  yd0 = yd1 - divider_t;
  for (x = [[x0 - 0.01, pcb_x0 + p], [pcb_x1 - p, pcb_x1 + fit + 1.6]]) {
    box(x, [pcb_y1 - p, W/2 + 0.01], [-0.01, z_bot]);
    box(x, [yd0, pcb_y0 + p], [-0.01, z_bot]);
  }
  // ara duvar, ortada pil kablosu için boşluk / divider with a gap for the battery leads
  for (x = [[x0 - 0.01, pcb_x0 + 18], [pcb_x0 + 32, pcb_x1 + fit + 1.6]])
    box(x, [yd0, yd1], [-0.01, z_bot]);
  // arka dayama: kablo takarken kart kaymasın / end stops take the push of the USB plug
  for (y = [[yd0, pcb_y0 + 3], [pcb_y1 - 3, W/2 + 0.01]])
    box([pcb_x1 + fit, pcb_x1 + fit + 1.6], y, [-0.01, z_top]);
  // yan kılavuz (ara duvar tarafı) / side guides
  for (x = [[x0 - 0.01, pcb_x0 + p], [pcb_x1 - p, pcb_x1 + fit + 1.6]])
    box(x, [yd0, yd1], [z_bot - 0.01, z_top + 2.2]);
  // tırnaklar iki kenardan tutunur, desteksiz basılır / lips are held on two sides, print unsupported
  box([x0 - 0.01, pcb_x0 + 1.2], [yd1 - 0.01, pcb_y0 + 1.5], [z_top + 0.15, z_top + 2.2]);
  box([x0 - 0.01, pcb_x0 + 1.2], [pcb_y1 - 1.5, W/2 + 0.01], [z_top + 0.15, z_top + 2.2]);
}

module usb_cut() {
  zc = z_top + usb_z;
  // kablo cebi dıştan / overmould pocket from outside
  translate([x0 - usb_web, pcb_yc, zc]) rotate([0, -90, 0])
    linear_extrude(convexity = 10, height = wall) rrect(usb_h, usb_w, 2);
  // fiş metali için delik / hole for the plug shell
  translate([x0 + 1, pcb_yc, zc]) rotate([0, -90, 0])
    linear_extrude(convexity = 10, height = usb_web + 2) rrect(4.2, 10, 1.8);
}

module sma_cut() {
  translate([L/2 - 1, pcb_yc, sma_z]) rotate([0, 90, 0]) cylinder(d = sma_d, h = wall + 2);
  translate([L/2 - 1, pcb_yc, sma_z]) rotate([0, 90, 0]) cylinder(d = 11, h = wall - sma_wall + 1);
}

// asma halkası: katmanlara paralel yük alır / hanging tab, loaded along the layers
module loop_tab() {
  y = -W/2 + 9;
  translate([0, y, -floor_t]) difference() {
    hull() {
      translate([L/2 + wall - 1, -9, 0]) cube([1, 18, loop_t]);
      translate([L/2 + wall + 8, 0, 0]) cylinder(r = 7.5, h = loop_t);
    }
    translate([L/2 + wall + 7, 0, -1]) cylinder(d = loop_d, h = loop_t + 2);
  }
}

module body() {
  difference() {
    union() {
      difference() {
        translate([0, 0, -floor_t]) linear_extrude(convexity = 10, height = floor_t + D) outline2d();
        linear_extrude(convexity = 10, height = D + 1) cavity2d();
      }
      board_bed();
      loop_tab();
    }
    // conta yuvası / gasket groove
    translate([0, 0, D - groove_d]) linear_extrude(convexity = 10, height = groove_d + 1)
      difference() { cavity2d(lip + groove_w); cavity2d(lip); }
    for (s = screws) translate([s[0], s[1], D - screw_depth]) cylinder(d = screw_pilot, h = screw_depth + 1);
    usb_cut();
    sma_cut();
  }
}

module lid() {
  wx = pcb_x0 + oled_x;  wy = pcb_yc + oled_y;
  difference() {
    union() {
      translate([0, 0, D]) linear_extrude(convexity = 10, height = lid_t) outline2d();
      // kartın arka köşelerine bastıran ayaklar / posts holding the far corners of the board
      for (y = [pcb_y0, pcb_y1 - 2.5]) box([pcb_x1 - 2.8, pcb_x1], [y, y + 2.5], [z_top + 0.15, D + 0.01]);
      // pili yuvada tutan pabuçlar / pads keeping the cell seated
      for (x = [-22, 22]) box([x - 3, x + 3], [-W/2 + 6, -W/2 + 14], [holder_h + 0.3, D + 0.01]);
    }
    // vida delikleri, havşa / countersunk screw holes
    for (s = screws) translate([s[0], s[1], D]) {
      translate([0, 0, -1]) cylinder(d = screw_clear, h = lid_t + 2);
      translate([0, 0, lid_t - 1.6]) cylinder(d1 = screw_clear, d2 = screw_clear + 3.2, h = 1.601);
      translate([0, 0, lid_t]) cylinder(d = screw_clear + 3.2, h = 1);
    }
    // ekran penceresi, levha yuvası içte, dışta pah / window, pane seat inside, chamfer outside
    translate([wx - oled_w/2, wy - oled_h/2, D - 1]) cube([oled_w, oled_h, lid_t + 2]);
    translate([wx - oled_w/2 - pane_m, wy - oled_h/2 - pane_m, D - 0.01])
      cube([oled_w + 2*pane_m, oled_h + 2*pane_m, pane_t + 0.01]);
    translate([wx, wy, D + lid_t - 1.8])
      linear_extrude(convexity = 10, height = 1.81, scale = [(oled_w + 3.6)/oled_w, (oled_h + 3.6)/oled_h]) square([oled_w, oled_h], center = true);
    // düğme: delik, içte O-ring yuvası, dışta parmak çukuru / bore, O-ring gland, finger well
    translate([btn_x, btn_y, D]) {
      translate([0, 0, -1]) cylinder(d = stem_d + 0.4, h = lid_t + 2);
      translate([0, 0, -0.01]) cylinder(d = gland_d, h = gland_h);
      // çukur kazara basmayı önler / recessed so it is not pressed by accident
      translate([0, 0, lid_t - well_h]) cylinder(d1 = stem_d + 2, d2 = stem_d + 2 + 2*well_h, h = well_h + 0.01);
    }
  }
}

// basma pimi: içeriden takılır, flanşı dışarı düşmesini engeller / plunger, inserted from inside
module button() {
  cone = (flange_d - tip_d)/2;
  translate([btn_x, btn_y, D - btn_below]) {
    cylinder(d = tip_d, h = btn_below - cone + 0.01);
    translate([0, 0, btn_below - cone]) cylinder(d1 = tip_d, d2 = flange_d, h = cone);
    translate([0, 0, btn_below - 0.01]) cylinder(d = stem_d, h = lid_t - 0.2);
  }
}

// USB tıpası (TPU), cebe sıkı geçer / USB plug, snug in the pocket
module plug() {
  linear_extrude(convexity = 10, height = 1.2) hull() {
    rrect(usb_h + 2, usb_w + 2, 3);
    translate([usb_h/2 + 4, 0]) circle(2.5);   // tırnakla çekme dili / pull tab
  }
  translate([0, 0, 1.19]) linear_extrude(convexity = 10, height = wall - usb_web - 0.3) rrect(usb_h + 0.15, usb_w + 0.15, 2);
}

// yalnız yerleşim kontrolü için, basılmaz / fit dummies, never printed
module dummy_board() {
  color("green") box([pcb_x0, pcb_x1], [pcb_y0, pcb_y1], [z_bot, z_top]);
  color("black") box([pcb_x0 + oled_x - 13, pcb_x0 + oled_x + 13],
                     [pcb_yc + oled_y - 9.5, pcb_yc + oled_y + 9.5], [z_top, z_top + top_h]);
  color("silver") box([x0 + 0.01, pcb_x0 + 6.5], [pcb_yc - 4.5, pcb_yc + 4.5], [z_top, z_top + 3.2]);
  color("white") box([btn_x - 1.5, btn_x + 1.5], [btn_y - 2, btn_y + 2], [z_top, z_top + btn_h]);
  color("dimgray") box([pcb_x0 + 4, pcb_x1 - 5], [pcb_y0 + 4, pcb_y1 - 4], [z_bot - bot_h, z_bot]);
}
module dummy_holder() {
  y0 = -W/2 + fit;
  color("#333") box([-holder_l/2, holder_l/2], [y0, y0 + holder_w], [0.01, 14]);
  color("steelblue") translate([-32.5, y0 + holder_w/2, max(holder_h - 9.3, 9.35)]) rotate([0, 90, 0]) cylinder(d = 18.6, h = 65);
}

module lid_print() { translate([0, 0, D + lid_t]) rotate([180, 0, 0]) lid(); }
module body_print() { translate([0, 0, floor_t]) body(); }
module button_print() { translate([-btn_x, -btn_y, -(D - btn_below)]) button(); }

if (part == "body") body_print();
else if (part == "lid") lid_print();
else if (part == "button") button_print();
else if (part == "plug") plug();
else if (part == "print") {
  body_print();
  translate([0, W + 2*screw_off + 2*ear_r + 8, 0]) lid_print();
  translate([-L/2 - wall - 12, 0, 0]) button_print();
  translate([-L/2 - wall - 14, 20, 0]) plug();
}
else if (part == "assembly" || part == "exploded") {
  g = part == "exploded" ? 30 : 0;
  color("orange") body();
  dummy_board();
  dummy_holder();
  color("red") translate([0, 0, g*0.7]) button();
  color("gold", part == "exploded" ? 1 : 0.55) translate([0, 0, g*1.4]) lid();
}
