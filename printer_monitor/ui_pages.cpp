// ui_pages.cpp - see ui_pages.h.  Landscape 320 x 240, comic / sticker style: warm paper background, bold ink outlines,
// flat bright colours and hard offset shadows. Every touch target is >= 40 px high.
#include "ui_pages.h"
#include "pm_format.h"
#include "pm_tunables.h"
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace pm {

// ------------------------------------------------------------------ palette (RGB) ----
#define COL_PAPER   0xFFF4DE   // warm comic paper
#define COL_PAPER2  0xF4E1BA   // darker paper: empty ring track, unlit dots
#define COL_INK     0x1F1A2E   // outlines and main text
#define COL_INK2    0x5E5873   // secondary text
#define COL_INK3    0xA49CAF   // unknown / old values
#define COL_CARD    0xFFFFFF
#define COL_OK      0x5ED37A   // green
#define COL_WARN    0xFFC93C   // sunny yellow
#define COL_HEAT    0xFF9442   // orange
#define COL_BAD     0xFF5C6C   // coral red
#define COL_OFF     0xB9BDCB   // switched off / not current
#define COL_P2S     0x37B9F5   // sky blue
#define COL_A1      0xFF7AB6   // bubblegum pink

static const uint32_t kAccent[SLOTS] = {COL_P2S, COL_A1};

#define F12 (&lv_font_montserrat_12)
#define F14 (&lv_font_montserrat_14)
#define F16 (&lv_font_montserrat_16)
#define F20 (&lv_font_montserrat_20)
#define F28 (&lv_font_montserrat_28)
#define F40 (&lv_font_montserrat_40)

// ------------------------------------------------------------------ layout (px) ----
namespace L {
constexpr int W = 320, H = 240, M = 8;
constexpr int OUT = 2, SH = 3;                               // ink outline width, hard shadow offset
constexpr int PILL_Y = 6, PILL_H = 32;                       // printer name pill (left) and state sticker (right)
constexpr int LINK_Y = 43, LINK_W = 300, LINK_W_BADGE = 188; // link line under the name pill; shorter when a badge shares the line
constexpr int DISC_X = 12, DISC_Y = 62, DISC_D = 118;        // big disc: progress ring or state icon
constexpr int ARC_D = 110, ARC_W = 10;                       // leaves 90 px inside: room for the widest two-digit percentage
constexpr int PX = 144, PW = 168;                            // right panel
constexpr int TITLE_Y = 58, SUB_Y = 86, BIG_Y = 102, CAP_Y = 133, MSG_Y = 94;
constexpr int MSG_H = 98, MSG_H_TEMPS = 56;                  // explanation: six lines, or three above the temperatures
constexpr int TEMP_Y = 152, TEMP_H = 40;                     // one sticker, two rows: nozzle and bed
constexpr int FOOT_Y = 196, FOOT_H = 40;
constexpr int NAV_W = 112, DET_W = 96;
constexpr int DOTS_Y = 211;
constexpr int BAN_Y = 4, BAN_H = 36, BAN_CLOSE_W = 46;
constexpr int BACK_W = 96, BACK_H = 40, DET_BODY_Y = 54;
}  // namespace L

// LV_LABEL_LONG_DOT overwrites the end of the label's own text buffer with "...", so lv_label_get_text() no longer equals what
// was set and a plain compare would re-set (and repaint) the label on every refresh. Labels in that mode keep their own copy.
template <size_t N> struct DotText {
  char last[N] = {0};
  bool set(lv_obj_t *l, const char *t) {
    if (strlen(t) < N && strcmp(last, t) == 0) return false;
    snprintf(last, N, "%s", t);
    lv_label_set_text(l, t);
    return true;
  }
};

// ------------------------------------------------------------------ state ----
struct Page {
  Slot slot = SLOT_P2S;
  lv_obj_t *root = nullptr;
  // header
  lv_obj_t *pill = nullptr, *pillShadow = nullptr, *pillDot = nullptr, *pillTxt = nullptr;
  lv_obj_t *chip = nullptr, *chipShadow = nullptr, *chipTxt = nullptr;
  lv_obj_t *linkTxt = nullptr;
  lv_obj_t *badge = nullptr;                     // persistent "DEMO DATA" / "TLS NOT CHECKED" marker
  // left: the disc with the progress ring, or a big state icon
  lv_obj_t *disc = nullptr, *arc = nullptr, *pct = nullptr, *icon = nullptr;
  // right panel
  lv_obj_t *title = nullptr, *sub = nullptr, *big = nullptr, *cap = nullptr, *msg = nullptr;
  lv_obj_t *tc = nullptr, *tcShadow = nullptr, *tcTitle[2] = {nullptr, nullptr}, *tcVal[2] = {nullptr, nullptr};
  // footer
  lv_obj_t *nav = nullptr, *navTxt = nullptr, *navBadge = nullptr, *det = nullptr, *detTxt = nullptr;
  lv_obj_t *dots[2] = {nullptr, nullptr};
  DotText<80> linkC; DotText<40> titleC; DotText<48> subC; DotText<64> capC; DotText<208> msgC;
};
static DotText<56> g_banC;

static UiCallbacks g_cb;
static lv_obj_t *g_pager = nullptr;
static Page g_pg[SLOTS];
static int g_cur = 0;
static bool g_anim = false;
static PrinterView g_views[SLOTS];
static SysInfo g_sys;
static bool g_haveViews = false;

// banner
static lv_obj_t *g_ban = nullptr, *g_banShadow = nullptr, *g_banTxt = nullptr, *g_banX = nullptr;
static bool g_banVisible = false;
static Slot g_banSlot = SLOT_P2S;
static Banner g_banLast;

// persistent mode marker on every page and on Details
static lv_obj_t *g_detBadge = nullptr;
static bool g_badgeOn = false;

// details
constexpr int DET_ROWS = 44;
struct DetRow { lv_obj_t *cont, *key, *val; };
static lv_obj_t *g_det = nullptr, *g_detTitlePill = nullptr, *g_detTitleShadow = nullptr, *g_detTitle = nullptr, *g_detBack = nullptr, *g_detList = nullptr;
static DetRow g_rows[DET_ROWS];
static bool g_detOpen = false;
static Slot g_detSlot = SLOT_P2S;

static lv_obj_t *g_pressed = nullptr;

// ------------------------------------------------------------------ small helpers ----
static lv_color_t col(uint32_t hex) { return lv_color_hex(hex); }

// Only touch LVGL when something really changed: every needless set_* call invalidates (and later redraws) its area.
static bool setTxt(lv_obj_t *l, const char *t) {
  if (strcmp(lv_label_get_text(l), t) == 0) return false;
  lv_label_set_text(l, t);
  return true;
}
static void setTxtCol(lv_obj_t *l, uint32_t hex) {
  lv_color_t c = col(hex);
  if (lv_obj_get_style_text_color(l, 0).full != c.full) lv_obj_set_style_text_color(l, c, 0);
}
static void setBg(lv_obj_t *o, uint32_t hex, lv_opa_t opa = LV_OPA_COVER) {
  lv_color_t c = col(hex);
  if (lv_obj_get_style_bg_color(o, 0).full != c.full) lv_obj_set_style_bg_color(o, c, 0);
  if (lv_obj_get_style_bg_opa(o, 0) != opa) lv_obj_set_style_bg_opa(o, opa, 0);
}
static void setArcCol(lv_obj_t *a, uint32_t hex) {
  lv_color_t c = col(hex);
  if (lv_obj_get_style_arc_color(a, LV_PART_INDICATOR).full != c.full) lv_obj_set_style_arc_color(a, c, LV_PART_INDICATOR);
}
static void showObj(lv_obj_t *o, bool on) {
  bool hidden = lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN);
  if (on && hidden) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
  else if (!on && !hidden) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
static bool setFont(lv_obj_t *l, const lv_font_t *f) {
  if (lv_obj_get_style_text_font(l, 0) == f) return false;
  lv_obj_set_style_text_font(l, f, 0);
  return true;
}
// A content-sized sticker changed size: keep its hard shadow under it. alignRight: keep the right edge at the screen margin.
static void fitShadow(lv_obj_t *o, lv_obj_t *sh, bool alignRight) {
  lv_obj_update_layout(o);
  const int w = lv_obj_get_width(o);
  int x = lv_obj_get_x(o);
  if (alignRight) { x = 320 - 8 - 3 - w; lv_obj_set_x(o, x); }     // (get_x would still report the old place until the next layout pass)
  lv_obj_set_pos(sh, x + 3, lv_obj_get_y(o) + 3);
  lv_obj_set_width(sh, w);
}

static void noInput(lv_obj_t *o) { lv_obj_clear_flag(o, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE)); }   // taps are hit-tested here

static lv_obj_t *mkBox(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg, int radius, lv_opa_t opa = LV_OPA_COVER) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, col(bg), 0);
  lv_obj_set_style_bg_opa(o, opa, 0);
  lv_obj_set_style_radius(o, radius, 0);
  noInput(o);
  return o;
}

// A comic "sticker": flat colour, ink outline, and a hard ink shadow offset to the lower right.
// Buttons get a "pressed" look: the sticker slides onto its shadow.
static lv_obj_t *mkSticker(lv_obj_t *parent, int x, int y, int w, int h, uint32_t fill, int radius, bool button = false, lv_obj_t **shadowOut = nullptr) {
  lv_obj_t *sh = mkBox(parent, x + L::SH, y + L::SH, w, h, COL_INK, radius);
  if (shadowOut) *shadowOut = sh;
  lv_obj_t *o = mkBox(parent, x, y, w, h, fill, radius);
  lv_obj_set_style_border_color(o, col(COL_INK), 0);
  lv_obj_set_style_border_width(o, L::OUT, 0);
  lv_obj_set_style_border_opa(o, LV_OPA_COVER, 0);
  if (button) {
    lv_obj_set_style_translate_x(o, L::SH - 1, LV_STATE_PRESSED);
    lv_obj_set_style_translate_y(o, L::SH - 1, LV_STATE_PRESSED);
  }
  return o;
}

static lv_obj_t *mkLabel(lv_obj_t *parent, const char *txt, const lv_font_t *f, uint32_t color, int x, int y, int w = 0) {
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_remove_style_all(l);
  lv_label_set_text(l, txt);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, col(color), 0);
  lv_obj_set_pos(l, x, y);
  if (w > 0) lv_obj_set_width(l, w);
  noInput(l);
  return l;
}

static lv_obj_t *mkBadge(lv_obj_t *parent, bool demo, int xRight, int y) {
  const char *t = demo ? "DEMO DATA" : "TLS NOT CHECKED";
  const int w = demo ? 76 : 110;
  lv_obj_t *b = mkBox(parent, xRight - w, y, w, 16, demo ? COL_WARN : COL_BAD, 8);
  lv_obj_set_style_border_color(b, col(COL_INK), 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_t *l = mkLabel(b, t, F12, COL_INK, 0, 0);
  lv_obj_center(l);
  return b;
}

// Halftone dots peeking out from behind the lower left of the disc: the comic-print shading (bigger dots towards the corner).
static void mkHalftone(lv_obj_t *parent, uint32_t accent) {
  for (int r = 0; r < 6; r++) for (int c = 0; c < 8; c++) {
    const int d = 2 + (r + (7 - c)) / 2;                    // r = 5 is the bottom row, c = 0 the left column
    if (d > 8) continue;
    const int x = 4 + c * 9 + (r % 2) * 4, y = 142 + r * 9;
    mkBox(parent, x - d / 2, y - d / 2, d, d, accent, LV_RADIUS_CIRCLE, LV_OPA_70);
  }
}

// ------------------------------------------------------------------ build ----
static void buildPage(Page &p, Slot s, lv_obj_t *parent) {
  p.slot = s;
  const uint32_t acc = kAccent[s];
  p.root = mkBox(parent, s * L::W, 0, L::W, L::H, COL_PAPER, 0);

  // header: [● P2S] pill, state sticker on the right, link line under the pill
  p.pill = mkSticker(p.root, L::M, L::PILL_Y, 80, L::PILL_H, acc, 16, false, &p.pillShadow);
  lv_obj_set_width(p.pill, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_left(p.pill, 30, 0);
  lv_obj_set_style_pad_right(p.pill, 14, 0);
  p.pillTxt = mkLabel(p.pill, "", F20, COL_INK, 0, 0);
  lv_obj_align(p.pillTxt, LV_ALIGN_LEFT_MID, 0, 0);
  p.pillDot = mkBox(p.pill, 0, 0, 12, 12, COL_OFF, 6);
  lv_obj_set_style_border_color(p.pillDot, col(COL_INK), 0);
  lv_obj_set_style_border_width(p.pillDot, 2, 0);
  lv_obj_add_flag(p.pillDot, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_align(p.pillDot, LV_ALIGN_LEFT_MID, -20, 0);
  p.chip = mkSticker(p.root, 200, L::PILL_Y, 110, L::PILL_H, COL_OFF, 9, false, &p.chipShadow);
  lv_obj_set_width(p.chip, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_hor(p.chip, 12, 0);
  p.chipTxt = mkLabel(p.chip, "", F16, COL_INK, 0, 0);
  lv_obj_align(p.chipTxt, LV_ALIGN_LEFT_MID, 0, 0);
  p.linkTxt = mkLabel(p.root, "", F12, COL_INK2, L::M + 2, L::LINK_Y, g_badgeOn ? L::LINK_W_BADGE : L::LINK_W);
  lv_label_set_long_mode(p.linkTxt, LV_LABEL_LONG_DOT);
  lv_obj_set_height(p.linkTxt, 16);
  if (g_badgeOn) p.badge = mkBadge(p.root, g_sys.demo, L::W - L::M, L::LINK_Y);

  // the disc: halftone shading behind it, a hard shadow, the white disc, the ring and the big number / icon on top
  mkHalftone(p.root, acc);
  mkBox(p.root, L::DISC_X + 4, L::DISC_Y + 4, L::DISC_D, L::DISC_D, COL_INK, LV_RADIUS_CIRCLE);
  p.disc = mkBox(p.root, L::DISC_X, L::DISC_Y, L::DISC_D, L::DISC_D, COL_CARD, LV_RADIUS_CIRCLE);
  lv_obj_set_style_border_color(p.disc, col(COL_INK), 0);
  lv_obj_set_style_border_width(p.disc, 3, 0);
  p.arc = lv_arc_create(p.disc);
  lv_obj_remove_style_all(p.arc);
  lv_obj_set_size(p.arc, L::ARC_D, L::ARC_D);
  lv_obj_center(p.arc);
  lv_arc_set_rotation(p.arc, 270);
  lv_arc_set_bg_angles(p.arc, 0, 360);
  lv_arc_set_range(p.arc, 0, 100);
  lv_arc_set_value(p.arc, 0);
  lv_obj_set_style_arc_width(p.arc, L::ARC_W, LV_PART_MAIN);
  lv_obj_set_style_arc_color(p.arc, col(COL_PAPER2), LV_PART_MAIN);
  lv_obj_set_style_arc_opa(p.arc, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_arc_width(p.arc, L::ARC_W, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(p.arc, col(acc), LV_PART_INDICATOR);
  lv_obj_set_style_arc_opa(p.arc, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(p.arc, true, LV_PART_INDICATOR);
  noInput(p.arc);
  p.pct = mkLabel(p.disc, "", F40, COL_INK, 0, 0);
  lv_obj_center(p.pct);
  p.icon = mkLabel(p.disc, "", F40, COL_INK, 0, 0);
  lv_obj_center(p.icon);

  // right panel
  p.title = mkLabel(p.root, "", F20, COL_INK, L::PX, L::TITLE_Y, L::PW);
  lv_label_set_long_mode(p.title, LV_LABEL_LONG_DOT);
  lv_obj_set_height(p.title, 34);
  p.sub = mkLabel(p.root, "", F14, COL_INK2, L::PX, L::SUB_Y, L::PW);
  lv_label_set_long_mode(p.sub, LV_LABEL_LONG_DOT);
  lv_obj_set_height(p.sub, 17);
  p.big = mkLabel(p.root, "", F28, COL_INK, L::PX, L::BIG_Y);
  p.cap = mkLabel(p.root, "", F14, COL_INK2, L::PX, L::CAP_Y, L::PW);
  lv_label_set_long_mode(p.cap, LV_LABEL_LONG_DOT);
  lv_obj_set_height(p.cap, 17);
  p.msg = mkLabel(p.root, "", F14, COL_INK2, L::PX, L::MSG_Y, L::PW);
  lv_label_set_long_mode(p.msg, LV_LABEL_LONG_DOT);
  lv_obj_set_height(p.msg, L::MSG_H_TEMPS);

  // temperatures: one white sticker, two rows ("Nozzle  220° / 220°")
  p.tc = mkSticker(p.root, L::PX, L::TEMP_Y, L::PW - L::SH, L::TEMP_H, COL_CARD, 10, false, &p.tcShadow);
  const char *names[2] = {"Nozzle", "Bed"};
  for (int i = 0; i < 2; i++) {
    p.tcTitle[i] = mkLabel(p.tc, names[i], F14, COL_INK2, 8, 2 + i * 17);
    p.tcVal[i] = mkLabel(p.tc, "--", F14, COL_INK, 58, 2 + i * 17, L::PW - L::SH - 58 - 12);
    lv_obj_set_style_text_align(p.tcVal[i], LV_TEXT_ALIGN_RIGHT, 0);
  }

  // footer. P2S: [Details ... • • ... A1 >]   A1: [< P2S ... • • ... Details]
  const int navX = (s == SLOT_P2S) ? (L::W - L::M - L::NAV_W - L::SH) : L::M;
  const int detX = (s == SLOT_P2S) ? L::M : (L::W - L::M - L::DET_W - L::SH);
  const Slot other = (s == SLOT_P2S) ? SLOT_A1 : SLOT_P2S;
  p.nav = mkSticker(p.root, navX, L::FOOT_Y, L::NAV_W, L::FOOT_H, kAccent[other], 12, true);
  char nav[24];
  if (s == SLOT_P2S) snprintf(nav, sizeof nav, "A1  " LV_SYMBOL_RIGHT); else snprintf(nav, sizeof nav, LV_SYMBOL_LEFT "  P2S");
  p.navTxt = mkLabel(p.nav, nav, F20, COL_INK, 0, 0);
  lv_obj_center(p.navTxt);
  p.navBadge = mkBox(p.nav, L::NAV_W - 20, 4, 13, 13, COL_BAD, 7);
  lv_obj_set_style_border_color(p.navBadge, col(COL_INK), 0);
  lv_obj_set_style_border_width(p.navBadge, 2, 0);
  lv_obj_add_flag(p.navBadge, LV_OBJ_FLAG_HIDDEN);
  p.det = mkSticker(p.root, detX, L::FOOT_Y, L::DET_W, L::FOOT_H, COL_CARD, 12, true);
  p.detTxt = mkLabel(p.det, "Details", F16, COL_INK, 0, 0);
  lv_obj_center(p.detTxt);

  // page indicator
  for (int i = 0; i < 2; i++) {
    p.dots[i] = mkBox(p.root, L::W / 2 - 13 + i * 16, L::DOTS_Y, 10, 10, i == (int)s ? acc : COL_PAPER2, 5);
    lv_obj_set_style_border_color(p.dots[i], col(COL_INK), 0);
    lv_obj_set_style_border_width(p.dots[i], 2, 0);
  }
}

static void buildBanner(lv_obj_t *parent) {
  g_ban = mkSticker(parent, L::M, L::BAN_Y, L::W - 2 * L::M - L::SH, L::BAN_H, COL_A1, 12, true, &g_banShadow);
  g_banTxt = mkLabel(g_ban, "", F16, COL_INK, 12, 0, L::W - 2 * L::M - L::BAN_CLOSE_W - 24);
  lv_label_set_long_mode(g_banTxt, LV_LABEL_LONG_DOT);
  lv_obj_set_height(g_banTxt, 20);
  lv_obj_align(g_banTxt, LV_ALIGN_LEFT_MID, 10, 0);
  lv_obj_t *xb = mkBox(g_ban, 0, 0, 26, 26, COL_CARD, 13);
  lv_obj_set_style_border_color(xb, col(COL_INK), 0);
  lv_obj_set_style_border_width(xb, 2, 0);
  lv_obj_align(xb, LV_ALIGN_RIGHT_MID, -6, 0);
  g_banX = mkLabel(xb, LV_SYMBOL_CLOSE, F14, COL_INK, 0, 0);
  lv_obj_center(g_banX);
  lv_obj_add_flag(g_ban, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(g_banShadow, LV_OBJ_FLAG_HIDDEN);
}

static DetRow mkRow(lv_obj_t *parent) {
  DetRow r;
  r.cont = lv_obj_create(parent);
  lv_obj_remove_style_all(r.cont);
  lv_obj_set_width(r.cont, L::W - 2 * L::M);
  lv_obj_set_height(r.cont, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r.cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_ver(r.cont, 4, 0);
  lv_obj_set_style_border_side(r.cont, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_color(r.cont, col(COL_PAPER2), 0);
  lv_obj_set_style_border_width(r.cont, 1, 0);
  noInput(r.cont);
  r.key = lv_label_create(r.cont);
  lv_obj_set_style_text_font(r.key, F12, 0);
  lv_obj_set_style_text_color(r.key, col(COL_INK2), 0);
  r.val = lv_label_create(r.cont);                                   // colour markup stays off: refreshDetails() turns it on per row
  lv_obj_set_style_text_font(r.val, F14, 0);
  lv_obj_set_style_text_color(r.val, col(COL_INK), 0);
  lv_obj_set_width(r.val, L::W - 2 * L::M);
  lv_label_set_long_mode(r.val, LV_LABEL_LONG_WRAP);
  lv_obj_add_flag(r.cont, LV_OBJ_FLAG_HIDDEN);
  return r;
}

static void buildDetails(lv_obj_t *parent) {
  g_det = mkBox(parent, 0, 0, L::W, L::H, COL_PAPER, 0);
  g_detBack = mkSticker(g_det, L::M, 6, L::BACK_W, L::BACK_H, COL_CARD, 12, true);
  lv_obj_t *bt = mkLabel(g_detBack, LV_SYMBOL_LEFT "  Back", F16, COL_INK, 0, 0);
  lv_obj_center(bt);
  g_detTitlePill = mkSticker(g_det, 200, 10, 100, 32, COL_P2S, 16, false, &g_detTitleShadow);
  lv_obj_set_width(g_detTitlePill, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_hor(g_detTitlePill, 14, 0);
  g_detTitle = mkLabel(g_detTitlePill, "", F16, COL_INK, 0, 0);
  lv_obj_align(g_detTitle, LV_ALIGN_LEFT_MID, 0, 0);
  // the one scrollable, LVGL-handled object: it must be clickable so the input device can drag it
  g_detList = lv_obj_create(g_det);
  lv_obj_remove_style_all(g_detList);
  lv_obj_set_pos(g_detList, 0, L::DET_BODY_Y);
  lv_obj_set_size(g_detList, L::W, L::H - L::DET_BODY_Y);
  lv_obj_set_flex_flow(g_detList, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_hor(g_detList, L::M, 0);
  lv_obj_set_style_pad_bottom(g_detList, 16, 0);
  lv_obj_set_scroll_dir(g_detList, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(g_detList, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_flag(g_detList, LV_OBJ_FLAG_CLICKABLE);
  for (int i = 0; i < DET_ROWS; i++) g_rows[i] = mkRow(g_detList);
  if (g_badgeOn) g_detBadge = mkBadge(g_det, g_sys.demo, L::W - L::M, L::H - 20);   // bottom right, above the list
  lv_obj_add_flag(g_det, LV_OBJ_FLAG_HIDDEN);
}

void uiPagesInit(lv_obj_t *parent, const UiCallbacks &cb, bool demo, bool tlsInsecure) {
  g_cb = cb;
  g_sys.demo = demo; g_sys.tlsInsecure = tlsInsecure;
  g_badgeOn = demo || tlsInsecure;
  lv_obj_set_style_bg_color(parent, col(COL_PAPER), 0);
  lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
  noInput(parent);
  g_pager = mkBox(parent, 0, 0, 2 * L::W, L::H, COL_PAPER, 0);
  for (int s = 0; s < SLOTS; s++) buildPage(g_pg[s], (Slot)s, g_pager);
  buildBanner(parent);
  buildDetails(parent);
  g_cur = 0;
}

// ------------------------------------------------------------------ what to show ----
// Explanations for connection states where this page knows more than linkExplain().
static const char kMsgOff[] = "The printer is switched off. It will show up here by itself when you turn it on.";
static const char kMsgHeard[] = "The printer is on (it announces itself on the network) but did not accept the connection. Retrying...";
static const char kMsgOtherNet[] = "This address is not in the Wi-Fi network the monitor is on. Check the printer's IP.";
static const char kMsgNoWifiSet[] = "No Wi-Fi name/password in monitor_config.h.";

static uint32_t phaseColor(Phase p, uint32_t accent) {
  switch (p) {
    case Phase::Idle: case Phase::Finished: return COL_OK;
    case Phase::Preparing: return accent;
    case Phase::Heating: return COL_HEAT;
    case Phase::Printing: return accent;
    case Phase::Paused: return COL_WARN;
    case Phase::Cancelled: return COL_OFF;
    case Phase::Failed: case Phase::Attention: return COL_BAD;
    default: return COL_OFF;
  }
}

static uint32_t linkColor(Link l) {
  switch (l) {
    case Link::Live: return COL_OK;
    case Link::Waiting: case Link::Connecting: case Link::Reconnecting: case Link::WifiDown: case Link::ClockWait:
    case Link::Syncing: case Link::Stale: return COL_WARN;
    case Link::PoweredOff: return COL_OFF;                                // switched off is a state, not an error
    default: return COL_BAD;
  }
}

// Short, punchy sticker text (upper case reads like a comic caption).
static const char *phaseSticker(Phase p) {
  switch (p) {
    case Phase::Idle: return "READY"; case Phase::Preparing: return "PREPARING"; case Phase::Heating: return "HEATING";
    case Phase::Printing: return "PRINTING"; case Phase::Paused: return "PAUSED"; case Phase::Finished: return "DONE!";
    case Phase::Cancelled: return "CANCELLED"; case Phase::Failed: return "FAILED"; case Phase::Attention: return "HELP!";
    case Phase::Waiting: return "WAITING"; default: return "UNKNOWN";
  }
}
static const char *linkSticker(Link l) {
  switch (l) {
    case Link::Waiting: return "WAITING"; case Link::Connecting: return "CONNECTING"; case Link::Reconnecting: return "RECONNECTING";
    case Link::WifiDown: return "NO WI-FI"; case Link::ClockWait: case Link::ClockNotSynced: return "CLOCK";
    case Link::Unreachable: return "UNREACHABLE"; case Link::PortClosed: case Link::BrokerRefused: return "REFUSED";
    case Link::TlsError: return "TLS ERROR"; case Link::AuthError: return "ACCESS CODE"; case Link::Syncing: return "SYNCING";
    case Link::NoData: return "NO DATA"; case Link::Live: return "LIVE"; case Link::Stale: return "STALE"; case Link::Offline: return "OFFLINE";
    case Link::BadConfig: return "NOT SET UP"; case Link::LowMemory: return "LOW MEMORY"; case Link::PoweredOff: return "OFF";
    default: return "UNSUPPORTED";
  }
}

// Big icon in the disc for pages without a running job.
static const char *linkIcon(Link l) {
  switch (l) {
    case Link::PoweredOff: case Link::Offline: return LV_SYMBOL_POWER;
    case Link::WifiDown: case Link::Unreachable: return LV_SYMBOL_WIFI;
    case Link::Waiting: case Link::Connecting: case Link::Reconnecting: case Link::Syncing: case Link::ClockWait: return LV_SYMBOL_REFRESH;
    case Link::BadConfig: return LV_SYMBOL_SETTINGS;
    default: return LV_SYMBOL_WARNING;
  }
}
static const char *phaseIcon(Phase p) {
  switch (p) {
    case Phase::Idle: case Phase::Finished: return LV_SYMBOL_OK;
    case Phase::Cancelled: return LV_SYMBOL_CLOSE;
    case Phase::Failed: case Phase::Attention: return LV_SYMBOL_WARNING;
    case Phase::Paused: return LV_SYMBOL_PAUSE;
    default: return "?";
  }
}
static uint32_t iconColor(Link l, uint32_t accent) {
  switch (l) {
    case Link::PoweredOff: case Link::Offline: return COL_OFF;
    case Link::Waiting: case Link::Connecting: case Link::Reconnecting: case Link::Syncing: case Link::ClockWait: return accent;
    case Link::BadConfig: case Link::WifiDown: return COL_WARN;
    case Link::Unreachable: return COL_HEAT;
    default: return COL_BAD;
  }
}

static void linkLine(const PrinterView &v, char *out, size_t n) {
  char age[16];
  fmtAge(v.dataAgeMs, age, sizeof age);
  switch (v.link) {
    case Link::Live: if (v.dataAgeMs >= 10000) snprintf(out, n, "Live - %s ago", age); else snprintf(out, n, "Live"); break;
    case Link::Stale: snprintf(out, n, "Stale - last report %s ago", age); break;
    case Link::Syncing: if (v.hasData) snprintf(out, n, "Syncing - data is %s old", age); else snprintf(out, n, "Syncing"); break;
    case Link::PoweredOff: {                                              // the title already says "Turned off"
      char s[16]; fmtAge(v.silentMs, s, sizeof s);
      snprintf(out, n, "No sign of it for %s", s);
      break;
    }
    default:
      if (v.hasData) snprintf(out, n, "%s - data is %s old", linkChip(v.link), age);
      else snprintf(out, n, "%s", linkChip(v.link));
  }
}

// "220° / 220°" = now / target ("off" when the heater is off); "old" when it should be moving but was not re-reported.
static void tempRow(Page &p, int i, const TempView &t, bool dim) {
  char b[32];
  if (!t.known) { setTxt(p.tcVal[i], "--"); setTxtCol(p.tcVal[i], COL_INK3); setTxt(p.tcTitle[i], i == 0 ? "Nozzle" : "Bed"); return; }
  const int cur = (int)(t.cur + (t.cur >= 0 ? 0.5f : -0.5f));
  if (t.tgtKnown && t.tgt >= 0.5f) snprintf(b, sizeof b, "%d\xC2\xB0 / %d\xC2\xB0", cur, (int)(t.tgt + 0.5f));
  else if (t.tgtKnown) snprintf(b, sizeof b, "%d\xC2\xB0 / off", cur);
  else snprintf(b, sizeof b, "%d\xC2\xB0", cur);
  setTxt(p.tcVal[i], b);
  setTxtCol(p.tcVal[i], (dim || t.old) ? COL_INK3 : COL_INK);
  setTxt(p.tcTitle[i], t.old ? (i == 0 ? "Nozzle (old)" : "Bed (old)") : (i == 0 ? "Nozzle" : "Bed"));
}

static const lv_font_t *percentFont(int percent) { return percent >= 100 ? F28 : F40; }      // three digits need the smaller font

// ------------------------------------------------------------------ per-page update ----
static void updatePage(Page &p, const PrinterView &v, bool dotOnNav) {
  const uint32_t acc = kAccent[p.slot];
  const bool dim = v.dim;

  // ---- header ----
  if (setTxt(p.pillTxt, v.name)) fitShadow(p.pill, p.pillShadow, false);
  setBg(p.pillDot, linkColor(v.link));
  const char *stTxt = v.hasData ? phaseSticker(v.phase) : linkSticker(v.link);
  uint32_t stCol = v.hasData ? phaseColor(v.phase, acc) : iconColor(v.link, acc);   // same colour as the disc below it
  if (dim) stCol = COL_OFF;
  if (setTxt(p.chipTxt, stTxt)) fitShadow(p.chip, p.chipShadow, true);
  setBg(p.chip, stCol);
  char line[64];
  linkLine(v, line, sizeof line);
  p.linkC.set(p.linkTxt, line);

  // ---- disc + right panel ----
  const bool jobMode = v.hasData && (v.phase == Phase::Preparing || v.phase == Phase::Heating || v.phase == Phase::Printing ||
                                     v.phase == Phase::Paused || v.phase == Phase::Attention);
  const uint32_t main = dim ? COL_INK3 : COL_INK;
  showObj(p.arc, jobMode); showObj(p.pct, jobMode);
  showObj(p.icon, !jobMode);
  showObj(p.sub, jobMode); showObj(p.big, jobMode); showObj(p.cap, jobMode);
  showObj(p.msg, !jobMode);
  const bool temps = v.hasData;
  showObj(p.tc, temps); showObj(p.tcShadow, temps);
  if (jobMode) setBg(p.disc, COL_CARD);

  char b[64];
  if (jobMode) {
    // the ring: progress in the printer's colour (heating orange, paused yellow, problem red, grey when not current)
    if (v.percentKnown) snprintf(b, sizeof b, "%u%%", (unsigned)v.percent); else snprintf(b, sizeof b, "--");
    const bool fc = setFont(p.pct, percentFont(v.percentKnown ? v.percent : 0));
    if (setTxt(p.pct, b) || fc) lv_obj_center(p.pct);
    setTxtCol(p.pct, v.percentKnown ? main : COL_INK3);
    const int pv = v.percentKnown ? v.percent : 0;
    if (lv_arc_get_value(p.arc) != pv) lv_arc_set_value(p.arc, pv);
    setArcCol(p.arc, dim ? COL_OFF : phaseColor(v.phase, acc));

    // title: the short job title (job_title.h); the long file name is only on the Details page
    const char *tt = v.title[0] ? v.title : "Print job";
    const bool fits = lv_txt_get_width(tt, (uint32_t)strlen(tt), F20, 0, LV_TEXT_FLAG_NONE) <= L::PW;
    setFont(p.title, fits ? F20 : F16);                              // a longer title steps down a size instead of being cut
    p.titleC.set(p.title, tt);
    setTxtCol(p.title, main);
    // sub line: what the printer is doing right now, or the layer
    if (v.subText[0]) snprintf(b, sizeof b, "%s", v.subText);
    else if (v.layerKnown) snprintf(b, sizeof b, "Layer %lu of %lu", (unsigned long)v.layer, (unsigned long)v.totalLayers);
    else snprintf(b, sizeof b, "%s", phaseLabel(v.phase));
    p.subC.set(p.sub, b);
    setTxtCol(p.sub, dim ? COL_INK3 : (v.phase == Phase::Attention ? COL_BAD : COL_INK2));
    // big: remaining time (the printer's estimate, never counted down here)
    if (v.remainKnown) { fmtRemaining(v.remainMin, b, sizeof b); setTxt(p.big, b); setTxtCol(p.big, main); }
    else { setTxt(p.big, "--"); setTxtCol(p.big, COL_INK3); }
    if (v.remainKnown && v.etaKnown) snprintf(b, sizeof b, "left  \xE2\x80\xA2  done ~%s", v.etaText);
    else if (v.remainKnown) snprintf(b, sizeof b, "left (estimate)");
    else if (v.estimating) snprintf(b, sizeof b, "estimating time...");
    else b[0] = 0;
    p.capC.set(p.cap, b);
  } else {
    // a big icon on a coloured disc, a title and one or two sentences
    char t[40], m[200];
    uint32_t dc = COL_OFF;
    const char *ic = "?";
    m[0] = 0;
    if (!v.hasData) {
      snprintf(t, sizeof t, "%s", linkChip(v.link));
      ic = linkIcon(v.link);
      dc = iconColor(v.link, acc);
      const char *why = linkExplain(v.link);
      if (v.link == Link::PoweredOff) why = kMsgOff;
      else if (v.link == Link::Unreachable && v.heardRecently) why = kMsgHeard;
      else if ((v.link == Link::Unreachable || v.link == Link::Connecting || v.link == Link::Reconnecting) && g_sys.inNet[p.slot] < 0) why = kMsgOtherNet;
      snprintf(m, sizeof m, "%s", why);
    } else {
      ic = phaseIcon(v.phase);
      dc = phaseColor(v.phase, acc);
      switch (v.phase) {
        case Phase::Idle: snprintf(t, sizeof t, "Ready"); snprintf(m, sizeof m, "Idle and waiting for the next print."); break;
        case Phase::Finished:
          snprintf(t, sizeof t, "Done!");
          if (v.title[0]) snprintf(m, sizeof m, "%s is finished.", v.title); else snprintf(m, sizeof m, "Print complete.");
          break;
        case Phase::Cancelled: snprintf(t, sizeof t, "Cancelled"); snprintf(m, sizeof m, "The print was cancelled."); break;
        case Phase::Failed: snprintf(t, sizeof t, "Print failed");
          snprintf(m, sizeof m, "%s", v.subText[0] ? v.subText : "The printer reported a failure."); break;
        case Phase::Unknown:
          snprintf(t, sizeof t, "Unknown state");
          if (v.stateOther) snprintf(m, sizeof m, "New to this firmware: \"%s\"", v.stateRaw);
          else snprintf(m, sizeof m, "The printer has not reported a job state yet.");
          break;
        default: snprintf(t, sizeof t, "%s", phaseLabel(v.phase)); break;
      }
    }
    if (dim) dc = COL_OFF;
    setBg(p.disc, dc);
    if (setTxt(p.icon, ic)) lv_obj_center(p.icon);
    setFont(p.title, strlen(t) <= 10 ? F28 : F20);
    p.titleC.set(p.title, t);
    setTxtCol(p.title, dim ? COL_INK2 : COL_INK);
    if (v.link == Link::BadConfig && g_sys.problem[p.slot][0]) {
      size_t l = strlen(m);
      snprintf(m + l, sizeof m - l, "\n%s", g_sys.problem[p.slot]);
    }
    if (v.link == Link::WifiDown && !g_sys.wifiConfigured) snprintf(m, sizeof m, "%s", kMsgNoWifiSet);
    p.msgC.set(p.msg, m);
    const int mh = temps ? L::MSG_H_TEMPS : L::MSG_H;                 // more room for the explanation when there are no temperatures
    if (lv_obj_get_height(p.msg) != mh) lv_obj_set_height(p.msg, mh);
  }

  // ---- temperatures ----
  tempRow(p, 0, v.nozzle, dim);
  tempRow(p, 1, v.bed, dim);

  // ---- footer ----
  showObj(p.navBadge, dotOnNav);
}

// ------------------------------------------------------------------ banner ----
static void updateBanner(const Banner *b) {
  if (!b || g_detOpen) {
    if (g_banVisible) { showObj(g_ban, false); showObj(g_banShadow, false); g_banVisible = false; }
    return;
  }
  g_banLast = *b; g_banSlot = b->slot;
  char name[16], txt[48];
  snprintf(name, sizeof name, "%s", g_views[b->slot].name[0] ? g_views[b->slot].name : (b->slot == SLOT_P2S ? "P2S" : "A1"));
  NotifCenter::bannerText(*b, name, txt, sizeof txt);
  g_banC.set(g_banTxt, txt);
  setBg(g_ban, kAccent[b->slot]);
  if (!g_banVisible) { showObj(g_banShadow, true); showObj(g_ban, true); g_banVisible = true; }
}

// ------------------------------------------------------------------ details ----
struct DRow { char key[28]; char val[160]; bool recolor; };        // recolor: val contains LVGL colour markup ("#RRGGBB text#")
static_assert(kAdviceCap <= sizeof(DRow::val), "an advice text must fit into a Details row");
static int g_nrows = 0;
static DRow g_drows[DET_ROWS];

// Returns the new row, or nullptr when the table is full.
static DRow *addRow(const char *k, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static DRow *addRow(const char *k, const char *fmt, ...) {
  if (g_nrows >= DET_ROWS) return nullptr;
  DRow &r = g_drows[g_nrows++];
  r.recolor = false;                                                 // names and texts from the printer may contain '#': plain text by default
  snprintf(r.key, sizeof r.key, "%s", k);
  va_list ap; va_start(ap, fmt);
  vsnprintf(r.val, sizeof r.val, fmt, ap);
  va_end(ap);
  return &r;
}

static void buildDetailRows(Slot s) {
  const PrinterView &v = g_views[s];
  const SysInfo &y = g_sys;
  g_nrows = 0;
  char a[32], b[32];

  fmtAge(v.dataAgeMs, a, sizeof a);
  if (v.hadData) addRow("Connection", "%s, last report %s ago", linkChip(v.link), a);
  else addRow("Connection", "%s, no report yet", linkChip(v.link));
  if (v.link != Link::Live && v.link != Link::Syncing) addRow("What it means", "%s", linkExplain(v.link));
  if (v.heardRecently) addRow("Power", "on - it announces itself on the network");
  else if (v.link == Link::PoweredOff) { fmtAge(v.silentMs, b, sizeof b); addRow("Power", "off - no announcement for %s", b); }
  if (y.advice[s][0]) addRow("What to check", "%s", y.advice[s]);
  if (v.jobKnown && v.title[0]) addRow("Print", "%s", v.title);
  if (v.jobKnown && v.file[0] && strcmp(v.file, v.job) != 0) addRow("Job name", "%s", v.job);
  if (v.jobKnown) addRow(v.file[0] ? "File" : "Job name", "%s", v.file[0] ? v.file : v.job);
  if (v.link != Link::PoweredOff) addRow("State", "%s%s%s", phaseLabel(v.phase), v.stateOther ? " - reported as " : "", v.stateOther ? v.stateRaw : "");
  if (v.stageKnown) {
    const char *st = stageText(v.stage);
    if (stageIsIdleLike(v.stage)) addRow("Stage", "none");
    else if (st) addRow("Stage", "%s (%d)", st, (int)v.stage);
    else addRow("Stage", "unknown (%d)", (int)v.stage);
  }
  if (v.layerKnown) addRow("Layer", "%lu of %lu", (unsigned long)v.layer, (unsigned long)v.totalLayers);
  if (v.speedKnown) addRow("Speed mode", "%s", speedName(v.speedLvl));
  if (v.chamberSupported) {
    if (v.chamber.known) addRow("Chamber", "%d\xC2\xB0%s", (int)(v.chamber.cur + 0.5f), v.chamber.tgtKnown && v.chamber.tgt > 0 ? " (heating)" : "");
    else addRow("Chamber", "not reported yet");
  }
  if (v.nozzle.known) {
    if (v.nozzle.tgtKnown) snprintf(b, sizeof b, ", target %d\xC2\xB0", (int)(v.nozzle.tgt + 0.5f)); else b[0] = 0;
    addRow("Nozzle", "%d\xC2\xB0 now%s", (int)(v.nozzle.cur + 0.5f), b);
  }
  if (v.bed.known) {
    if (v.bed.tgtKnown) snprintf(b, sizeof b, ", target %d\xC2\xB0", (int)(v.bed.tgt + 0.5f)); else b[0] = 0;
    addRow("Bed", "%d\xC2\xB0 now%s", (int)(v.bed.cur + 0.5f), b);
  }
  if (v.wifiKnown) addRow("Printer Wi-Fi signal", "%d dBm (reported by the printer)", (int)v.wifiDbm);
  if (v.errorKnown && v.printError) addRow("Error code", "%08lX - see the printer screen / Bambu wiki", (unsigned long)v.printError);
  else if (v.errorKnown) addRow("Error code", "none");
  if (v.hmsCount) {
    for (int i = 0; i < v.hmsCount && i < HMS_MAX; i++) { fmtHms(v.hms[i], b, sizeof b); addRow(i == 0 ? "HMS notices" : "", "%s", b); }
    if (v.hmsCount > HMS_MAX) addRow("", "+%d more", (int)v.hmsCount - HMS_MAX);
  }
  if (v.amsKnown) {
    for (int u = 0; u < AMS_UNITS; u++) if (v.unitPresent[u]) {
      if (v.unitHumIdx[u]) addRow("AMS unit", "%d: humidity level %d of 5 (a category, not %%)", u + 1, (int)v.unitHumIdx[u]);
      else addRow("AMS unit", "%d", u + 1);
      if (v.unitHumPct[u] >= 0) addRow("", "humidity %d%%", (int)v.unitHumPct[u]);
    }
    for (int i = 0; i < v.trayCount; i++) {
      const TrayView &t = v.trays[i];
      char rem[16]; if (t.remain >= 0) snprintf(rem, sizeof rem, "  ~%d%%", (int)t.remain); else rem[0] = 0;
      char sw[24] = "";
      if (t.hasColor) snprintf(sw, sizeof sw, "#%06lX " LV_SYMBOL_STOP "#", (unsigned long)t.rgb);       // recoloured square = filament colour
      char key[28]; snprintf(key, sizeof key, "Slot %d.%d%s", t.unit + 1, t.idx + 1, t.active ? "  (in use)" : "");
      DRow *r = addRow(key, "%s %s%s", sw, t.type[0] ? t.type : "filament", rem);
      if (r) r->recolor = t.hasColor;
    }
    if (v.extPresent) addRow(v.ext.active ? "External spool (in use)" : "External spool", "%s", v.ext.type[0] ? v.ext.type : "loaded");
    if (v.trayCount == 0 && !v.extPresent && v.unitCount == 0) addRow("AMS", "none reported");
  }
  if (v.fw[0]) addRow("Printer firmware", "%s", v.fw);

  // ---- link & diagnostics ----
  addRow("Printer address", "%s  (serial %s)%s%s", y.host[s], y.serial[s],
         y.inNet[s] < 0 ? "\nNOT in the Wi-Fi network the monitor is on" : y.inNet[s] > 0 ? "\nin the monitor's Wi-Fi network" : "",
         y.hostFound[s] ? "\nfound automatically (the printer's address changed)" : "");
  addRow("Link security", "%s", y.tlsMode[s]);
  if (y.client[s][0]) addRow("Transport", "%s", y.client[s]);
  addRow("Messages", "%lu received, %lu status, %lu ignored", (unsigned long)v.ctr.rxMsgs, (unsigned long)v.ctr.rxPrint, (unsigned long)v.ctr.rxIgnored);
  addRow("Rejected", "%lu bad JSON, %lu too big, %lu fragments, %lu other topic, %lu fields", (unsigned long)(v.ctr.rxBadJson + v.ctr.rxNoMem),
         (unsigned long)v.ctr.rxOversize, (unsigned long)v.ctr.rxFragErr, (unsigned long)v.ctr.rxTopicReject, (unsigned long)v.ctr.rxFieldReject);
  addRow("Reconnects", "%lu   largest message %lu B", (unsigned long)v.ctr.reconnects, (unsigned long)v.ctr.maxMsgBytes);
  if (y.wifiRssi) addRow("Monitor Wi-Fi", "%d dBm (this device)", y.wifiRssi);
  else addRow("Monitor Wi-Fi", "not connected%s%s", y.wifiStatus[0] ? " - " : "", y.wifiStatus);
  if (y.clockValid) addRow("Clock", "synchronised, finish times in %s", y.utcOffset[0] ? y.utcOffset : "UTC");
  else addRow("Clock", "not synchronised - finish times hidden");
  if (y.psramTotal) snprintf(b, sizeof b, "on, %luk free", (unsigned long)(y.psramFree / 1024)); else snprintf(b, sizeof b, "off");
  addRow("Memory", "%luk free (min %luk), PSRAM %s", (unsigned long)(y.heapFree / 1024), (unsigned long)(y.heapMin / 1024), b);
  fmtAge(y.uptimeS * 1000UL, a, sizeof a);
  addRow("Firmware", "%s  up %s%s%s", y.fw, a, y.demo ? "  DEMO BUILD" : "", y.touchFails ? "  touch errors" : "");
}

static void refreshDetails() {
  buildDetailRows(g_detSlot);
  for (int i = 0; i < DET_ROWS; i++) {
    DetRow &r = g_rows[i];
    if (i < g_nrows) {
      const DRow &d = g_drows[i];
      if (lv_label_get_recolor(r.val) != d.recolor) lv_label_set_recolor(r.val, d.recolor);
      setTxt(r.key, d.key); setTxt(r.val, d.val);
      showObj(r.key, d.key[0] != 0);
      showObj(r.cont, true);
    } else showObj(r.cont, false);
  }
}

void uiSetDetailsOpen(bool open, Slot s) {
  if (open == g_detOpen && s == g_detSlot) return;
  g_detOpen = open; g_detSlot = s;
  if (open) {
    char t[24]; snprintf(t, sizeof t, "%s details", g_views[s].name[0] ? g_views[s].name : (s == SLOT_P2S ? "P2S" : "A1"));
    setTxt(g_detTitle, t);
    setBg(g_detTitlePill, kAccent[s]);
    fitShadow(g_detTitlePill, g_detTitleShadow, true);
    refreshDetails();
    lv_obj_scroll_to_y(g_detList, 0, LV_ANIM_OFF);
    showObj(g_det, true);
    showObj(g_ban, false); showObj(g_banShadow, false); g_banVisible = false;
  } else {
    showObj(g_det, false);
  }
}
bool uiDetailsOpen() { return g_detOpen; }
void uiDetailsScrollTo(int y) { if (g_detList) lv_obj_scroll_to_y(g_detList, y, LV_ANIM_OFF); }

// ------------------------------------------------------------------ public update ----
void uiPagesUpdate(const PrinterView views[SLOTS], const Banner *banner, const bool dots[SLOTS], const SysInfo &sys) {
  for (int s = 0; s < SLOTS; s++) g_views[s] = views[s];
  g_sys = sys;
  g_haveViews = true;
  for (int s = 0; s < SLOTS; s++) {
    const Slot other = (s == SLOT_P2S) ? SLOT_A1 : SLOT_P2S;
    updatePage(g_pg[s], g_views[s], dots[other]);
  }
  updateBanner(banner);
  if (g_detOpen) refreshDetails();
}

// ------------------------------------------------------------------ navigation ----
static void animX(void *obj, int32_t v) { lv_obj_set_x((lv_obj_t *)obj, (lv_coord_t)v); }
static void animDone(lv_anim_t *a) { (void)a; g_anim = false; lv_obj_set_x(g_pager, -g_cur * L::W); }

static void runAnim(int from, int to, uint32_t ms, uint32_t playbackMs) {
  lv_anim_del(g_pager, animX);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, g_pager);
  lv_anim_set_exec_cb(&a, animX);
  lv_anim_set_values(&a, from, to);
  lv_anim_set_time(&a, ms);
  if (playbackMs) lv_anim_set_playback_time(&a, playbackMs);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_ready_cb(&a, animDone);
  g_anim = true;
  lv_anim_start(&a);
}

Slot uiCurrentSlot() { return (Slot)g_cur; }
bool uiBusy() { return g_anim; }

void uiGoto(Slot s, bool animate) {
  if (g_detOpen) uiSetDetailsOpen(false, s);
  const int from = lv_obj_get_x(g_pager);
  g_cur = s;
  if (animate && from != -(int)s * L::W) runAnim(from, -(int)s * L::W, PM_PAGE_ANIM_MS, 0);
  else { lv_anim_del(g_pager, animX); g_anim = false; lv_obj_set_x(g_pager, -(int)s * L::W); }
  if (g_cb.pageShown) g_cb.pageShown(s);
}

void uiSwipe(int dir) {
  if (g_anim || g_detOpen) return;
  if (dir < 0 && g_cur == 0) uiGoto(SLOT_A1, true);
  else if (dir > 0 && g_cur == 1) uiGoto(SLOT_P2S, true);
  else if (dir < 0) { runAnim(-g_cur * L::W, -g_cur * L::W - 16, 110, 140); }      // already on the last page: gentle bounce
  else { runAnim(-g_cur * L::W, -g_cur * L::W + 16, 110, 140); }                   // already on the first page
}

// ------------------------------------------------------------------ hit testing ----
enum class Hit { None, Nav, Details, BannerBody, BannerClose, Back };
static bool inRect(int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; }

static Hit hitTest(int x, int y, lv_obj_t **obj) {
  *obj = nullptr;
  if (g_detOpen) {
    if (inRect(x, y, 0, 0, L::M + L::BACK_W + 12, L::DET_BODY_Y)) { *obj = g_detBack; return Hit::Back; }
    return Hit::None;
  }
  Page &p = g_pg[g_cur];
  const int navX = (g_cur == SLOT_P2S) ? (L::W - L::M - L::NAV_W - L::SH) : L::M;
  const int detX = (g_cur == SLOT_P2S) ? L::M : (L::W - L::M - L::DET_W - L::SH);
  // the targets are slightly larger than they look (finger-friendly): +4 px around
  if (g_banVisible) {
    const int bw = L::W - 2 * L::M - L::SH;
    if (inRect(x, y, L::M + bw - L::BAN_CLOSE_W, 0, L::BAN_CLOSE_W + L::M + L::SH, L::BAN_Y + L::BAN_H + 4)) { *obj = g_ban; return Hit::BannerClose; }
    if (inRect(x, y, 0, 0, L::M + bw - L::BAN_CLOSE_W, L::BAN_Y + L::BAN_H + 4)) { *obj = g_ban; return Hit::BannerBody; }
  }
  if (inRect(x, y, navX - 4, L::FOOT_Y - 4, L::NAV_W + 8 + L::SH, L::FOOT_H + 8)) { *obj = p.nav; return Hit::Nav; }
  if (inRect(x, y, detX - 4, L::FOOT_Y - 4, L::DET_W + 8 + L::SH, L::FOOT_H + 8)) { *obj = p.det; return Hit::Details; }
  return Hit::None;
}

void uiPress(int16_t x, int16_t y) {
  if (g_anim) return;
  lv_obj_t *o;
  if (hitTest(x, y, &o) != Hit::None && o) { g_pressed = o; lv_obj_add_state(o, LV_STATE_PRESSED); }
}
void uiPressCancel() {
  if (g_pressed) { lv_obj_clear_state(g_pressed, LV_STATE_PRESSED); g_pressed = nullptr; }
}

void uiTap(int16_t x, int16_t y) {
  uiPressCancel();
  if (g_anim) return;
  lv_obj_t *o;
  switch (hitTest(x, y, &o)) {
    case Hit::Nav: uiGoto(g_cur == SLOT_P2S ? SLOT_A1 : SLOT_P2S, true); break;
    case Hit::Details: uiSetDetailsOpen(true, (Slot)g_cur); break;
    case Hit::Back: uiSetDetailsOpen(false, g_detSlot); if (g_cb.pageShown) g_cb.pageShown((Slot)g_cur); break;
    case Hit::BannerBody: { Slot s = g_banSlot; showObj(g_ban, false); showObj(g_banShadow, false); g_banVisible = false; uiGoto(s, true); break; }
    case Hit::BannerClose: { Slot s = g_banSlot; showObj(g_ban, false); showObj(g_banShadow, false); g_banVisible = false; if (g_cb.bannerDismissed) g_cb.bannerDismissed(s); break; }
    default: break;
  }
}

// ------------------------------------------------------------------ self check (preview / tests) ----
int uiSelfCheck() {
  int bad = 0;
  auto chk = [&](bool ok, const char *what) { if (!ok) { printf("  UI CHECK FAILED: %s\n", what); bad++; } };
  auto vis = [](lv_obj_t *o) { return !lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN); };
  auto widthOf = [](const char *t, const lv_font_t *f) { return (int)lv_txt_get_width(t, (uint32_t)strlen(t), f, 0, LV_TEXT_FLAG_NONE); };
  auto msgHeight = [](const char *t) { lv_point_t sz; lv_txt_get_size(&sz, t, F14, 0, 0, L::PW, LV_TEXT_FLAG_NONE); return (int)sz.y; };
  const int inner = L::ARC_D - 2 * L::ARC_W;                      // free space inside the ring
  for (int s = 0; s < SLOTS; s++) {
    Page &p = g_pg[s];
    lv_obj_update_layout(p.root);
    lv_area_t ra; lv_obj_get_coords(p.root, &ra);                 // page origin (the pager may be scrolled sideways)
    lv_obj_t *items[] = {p.pill, p.chip, p.linkTxt, p.disc, p.title, p.sub, p.big, p.cap, p.msg, p.tc, p.nav, p.det};
    for (lv_obj_t *o : items) {
      if (!vis(o)) continue;
      lv_area_t a; lv_obj_get_coords(o, &a);
      a.x1 -= ra.x1; a.x2 -= ra.x1; a.y1 -= ra.y1; a.y2 -= ra.y1;
      const bool ok = a.x1 >= 0 && a.x2 + L::SH < L::W && a.y1 >= 0 && a.y2 + L::SH < L::H;
      if (!ok) printf("    widget %p of page %d at (%d,%d)-(%d,%d)\n", (void *)o, s, a.x1, a.y1, a.x2, a.y2);
      chk(ok, "widget (with its shadow) inside the 320x240 screen");
    }
    // the state sticker must not run into the printer name pill (or the badge into the link line)
    lv_area_t n, c; lv_obj_get_coords(p.pill, &n); lv_obj_get_coords(p.chip, &c);
    chk(n.x2 + L::SH + 6 < c.x1, "printer name and state sticker do not overlap");
    // the big number fits inside the ring
    if (vis(p.pct)) {
      lv_area_t a; lv_obj_get_coords(p.pct, &a);
      chk(a.x2 - a.x1 + 1 <= inner && a.y2 - a.y1 + 1 <= inner, "percentage fits inside the ring");
    }
    // the remaining time does not run into the right edge
    if (vis(p.big)) { lv_area_t a; lv_obj_get_coords(p.big, &a); chk(a.x2 - ra.x1 < L::W - L::M, "remaining time fits"); }
    // right-panel text never reaches the temperature stickers
    if (vis(p.tc)) {
      lv_area_t t; lv_obj_get_coords(p.tc, &t);
      for (lv_obj_t *o : {p.cap, p.msg}) if (vis(o)) { lv_area_t a; lv_obj_get_coords(o, &a); chk(a.y2 < t.y1, "text stays above the temperatures"); }
    }
    // nothing that explains the situation is shortened to "..."
    chk(widthOf(p.linkC.last, F12) <= lv_obj_get_width(p.linkTxt), "the link line is not cut off");
    if (vis(p.msg)) chk(msgHeight(p.msgC.last) <= lv_obj_get_height(p.msg), "the explanation is not cut off");
  }
  // the same for every connection state, not only the ones on screen right now (with data that is almost a day old)
  static const Link kLinks[] = {Link::Waiting, Link::Connecting, Link::Reconnecting, Link::WifiDown, Link::ClockWait, Link::ClockNotSynced, Link::Unreachable,
                                Link::PortClosed, Link::TlsError, Link::AuthError, Link::BrokerRefused, Link::Syncing, Link::NoData, Link::Live, Link::Stale,
                                Link::Offline, Link::BadConfig, Link::LowMemory, Link::Unsupported, Link::PoweredOff};
  for (Link l : kLinks) {
    PrinterView v;
    v.link = l; v.hasData = v.hadData = true; v.dataAgeMs = v.silentMs = 86340000UL;
    char line[64]; linkLine(v, line, sizeof line);
    const char *why = l == Link::PoweredOff ? kMsgOff : linkExplain(l);
    const bool lineOk = widthOf(line, F12) <= L::LINK_W, whyOk = msgHeight(why) <= L::MSG_H;
    if (!lineOk || !whyOk) printf("    \"%s\" / \"%s\"\n", line, why);
    chk(lineOk, "every link line fits");
    chk(whyOk, "every explanation fits");
  }
  for (const char *m : {kMsgHeard, kMsgOtherNet, kMsgNoWifiSet}) chk(msgHeight(m) <= L::MSG_H, "every explanation fits");
  // every percentage fits inside the ring, too
  int widest = 0;
  for (int v = 0; v <= 100; v++) {
    char t[8]; snprintf(t, sizeof t, "%d%%", v);
    const int w = widthOf(t, percentFont(v));
    if (w > widest) widest = w;
  }
  if (widest > inner) printf("    the widest percentage needs %d px, the ring leaves %d px\n", widest, inner);
  chk(widest <= inner, "every percentage fits inside the ring");
  chk(L::FOOT_H >= 40 && L::BACK_H >= 40 && L::BAN_H + 4 >= 40, "touch targets are at least 40 px high");
  return bad;
}

}  // namespace pm
