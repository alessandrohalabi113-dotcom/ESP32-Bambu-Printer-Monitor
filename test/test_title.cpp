// Short job titles (job_title.cpp) and the landscape <-> panel mapping (screen_rot.h).
#include "check.h"
#include "rig.h"
#include "../printer_monitor/job_title.h"
#include "../printer_monitor/screen_rot.h"

using namespace pm;

static std::string T(const char *in) { char b[32]; shortJobTitle(in, b, sizeof b); return b; }

void testJobTitle() {
  SECTION("title: long slicer names become a short title made only of words from the name");
  CHECK_STR(T("0.4mm_PLA_Bambu_Lab_A1_Cute_Dragon_v2_plate_1_1h23m.gcode.3mf"), "Cute Dragon");
  CHECK_STR(T("Cable_Clip_x4_PETG_0.2mm_layer"), "Cable Clip x4");
  CHECK_STR(T("Phone Stand_PLA_45m"), "Phone Stand");
  CHECK_STR(T("/data/Metadata/plate_1.gcode"), "Plate 1");                   // only a plate: say which plate
  CHECK_STR(T("Metadata/plate_12.gcode"), "Plate 12");
  CHECK_STR(T("CuteDragon"), "Cute Dragon");                                // CamelCase
  CHECK_STR(T("3DBenchy"), "3D Benchy");
  CHECK_STR(T("my-print-final-final2"), "My Print");
  CHECK_STR(T("Benchy Benchy (1)"), "Benchy");
  CHECK_STR(T("DEMO bracket"), "DEMO Bracket");                             // capitals kept, lower-case words capitalised
  CHECK_STR(T("Untitled"), "Untitled");
  CHECK_STR(T(""), "Print job");
  CHECK_STR(T("0.2mm_PLA_A1_2h05m"), "Print job");                          // nothing meaningful left
  CHECK_STR(T("Mini Planter"), "Mini Planter");                             // "mini" is noise only after "A1"
  CHECK_STR(T("A1_mini_Mini_Planter"), "Mini Planter");
  CHECK_STR(T("PC_Stand_Silk_PLA"), "PC Stand");                            // "PC" is a word here; "Silk" next to a material is not
  CHECK_STR(T("Silk Flower"), "Silk Flower");
  CHECK_STR(T("Gear_v1.2_rev3_copy"), "Gear");
  CHECK_STR(T("Articulated_Slug_Large_Version_With_Extra_Segments"), "Articulated Slug");   // at most 20 characters, whole words
  CHECK_STR(T("Supercalifragilisticexpialidocious"), "Supercalifragilistic");               // one very long word is cut
  CHECK_STR(T("Dragon\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9"), "Dragon\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9");   // UTF-8 kept whole
  {
    char small[8]; shortJobTitle("Cute_Dragon", small, sizeof small);     // tiny buffer: no overflow, still terminated
    CHECK(strlen(small) < sizeof small);
    std::string longName(500, 'a'); char b[32]; shortJobTitle(longName.c_str(), b, sizeof b);
    CHECK(strlen(b) <= 20);
    shortJobTitle(nullptr, b, sizeof b); CHECK_STR(b, "Print job");
  }
  SECTION("title: the view carries the short title, the full name stays for Details");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"RUNNING\",\"mc_percent\":5,\"subtask_name\":\"0.4mm_PLA_Bambu_Lab_A1_Cute_Dragon_v2_plate_1\"", true));
    PrinterView v = r.view();
    CHECK_STR(v.title, "Cute Dragon");
    CHECK_STR(v.job, "0.4mm_PLA_Bambu_Lab_A1_Cute_Dragon_v2_plate_1");
    r.feed(P("\"gcode_state\":\"IDLE\""));
    CHECK(r.view().title[0] == 0);                                          // idle: no job, no title
  }
}

void testScreenRot() {
  SECTION("screen: landscape <-> panel mapping is a bijection and the picture and touch use the same one");
  for (int flip = 0; flip < 2; flip++) {
    bool ok = true;
    for (int X = 0; X < SCR_W; X++) for (int Y = 0; Y < SCR_H; Y++) {
      int x, y, X2, Y2;
      scrToNat(X, Y, x, y, flip);
      if (x < 0 || x >= NAT_W || y < 0 || y >= NAT_H) ok = false;
      natToScr(x, y, X2, Y2, flip);
      if (X2 != X || Y2 != Y) ok = false;
    }
    CHECK(ok);
  }
  int x, y;
  scrToNat(SCR_W - 1, 0, x, y, false); CHECK(y == NAT_H - 1);              // flip 0: the right edge is the panel's bottom (wide bezel) edge
  scrToNat(0, 0, x, y, false);         CHECK(y == 0);
  scrToNat(0, 0, x, y, true);          CHECK(y == NAT_H - 1);              // flip 1: the opposite
  {
    int X, Y;                                                              // the top of the landscape picture is the panel's right edge (flip 0)
    natToScr(NAT_W - 1, 100, X, Y, false); CHECK(Y == 0);
  }
  SECTION("screen: a rotated block lands exactly where scrToNat says, for any area and both orientations");
  srand(11);
  for (int flip = 0; flip < 2; flip++) {
    for (int rep = 0; rep < 60; rep++) {
      const int X1 = rand() % SCR_W, Y1 = rand() % SCR_H;
      const int X2 = X1 + rand() % (SCR_W - X1), Y2 = Y1 + rand() % (SCR_H - Y1);
      const int w = X2 - X1 + 1, h = Y2 - Y1 + 1;
      std::vector<uint32_t> src((size_t)w * h), dst((size_t)w * h);
      for (int r = 0; r < h; r++) for (int c = 0; c < w; c++) src[(size_t)r * w + c] = (uint32_t)((Y1 + r) * 1000 + (X1 + c));   // pixel = its own screen position
      rotateToNative(src.data(), w, h, dst.data(), flip);
      int nx1, ny1, nx2, ny2;
      natWindow(X1, Y1, X2, Y2, flip, nx1, ny1, nx2, ny2);
      bool ok = (nx2 - nx1 + 1) == h && (ny2 - ny1 + 1) == w;
      for (int j = 0; j < w && ok; j++) for (int i = 0; i < h && ok; i++) {
        int X, Y; natToScr(nx1 + i, ny1 + j, X, Y, flip);
        if (dst[(size_t)j * h + i] != (uint32_t)(Y * 1000 + X)) ok = false;
      }
      CHECK(ok);
    }
  }
}
