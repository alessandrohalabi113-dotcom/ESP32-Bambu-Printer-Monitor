#include "job_title.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace pm {

static const size_t kMaxChars = 20;              // what fits on the main screen in the title font
static const int kMaxWords = 4;
static const int kMaxTokens = 24;
static const size_t kMaxPlateDigits = 4;         // a longer number is not a plate number (and must not overflow an int)

static int lc(char c) { return tolower((unsigned char)c); }

static bool eqNoCase(const char *a, const char *b) {
  for (; *a && *b; a++, b++) if (lc(*a) != lc(*b)) return false;
  return *a == 0 && *b == 0;
}
static bool startsNoCase(const char *s, const char *pre) {
  for (; *pre; s++, pre++) if (lc(*s) != lc(*pre)) return false;
  return true;
}
static bool allDigits(const char *t) { if (!*t) return false; for (; *t; t++) if (!isdigit((unsigned char)*t)) return false; return true; }

// 0.4mm, 0.20mm, 1.75, 15%, 120g, 2cm
static bool isMeasure(const char *t) {
  const char *p = t;
  if (!isdigit((unsigned char)*p)) return false;
  while (isdigit((unsigned char)*p) || *p == '.') p++;
  if (*p == 0) return strchr(t, '.') != nullptr;                     // "1.75" (plain integers are handled separately)
  return eqNoCase(p, "mm") || eqNoCase(p, "cm") || eqNoCase(p, "%") || eqNoCase(p, "g") || eqNoCase(p, "kg") || eqNoCase(p, "um");
}

// print times: 45m, 1h, 1h23m, 2h05m, 30min, 90s, 1d2h
static bool isDuration(const char *t) {
  const char *p = t;
  bool hms = false;                                                   // "3D" alone is "3D", not three days
  while (*p) {
    if (!isdigit((unsigned char)*p)) return false;
    while (isdigit((unsigned char)*p)) p++;
    if (startsNoCase(p, "min")) { p += 3; hms = true; }
    else if (*p && strchr("hmsHMS", *p)) { p++; hms = true; }
    else if (*p == 'd' || *p == 'D') p++;
    else return false;
  }
  return hms;
}

// v2, V3, v1.2, ver2, rev3, revA, final, final2, copy, copy2
static bool isVersion(const char *t) {
  const char *p = t;
  if (lc(p[0]) == 'v' && isdigit((unsigned char)p[1])) { p++; while (isdigit((unsigned char)*p) || *p == '.') p++; return *p == 0; }
  if (startsNoCase(t, "ver") || startsNoCase(t, "rev")) {
    p = t + 3;
    if (!*p) return true;
    if (isdigit((unsigned char)*p)) { while (isdigit((unsigned char)*p) || *p == '.') p++; return *p == 0; }
    return p[1] == 0 && isalpha((unsigned char)*p);                  // revA
  }
  static const char *const words[] = {"final", "copy"};
  for (const char *w : words) {
    if (startsNoCase(t, w)) { p = t + strlen(w); while (isdigit((unsigned char)*p)) p++; return *p == 0; }
  }
  return false;
}

static bool inList(const char *t, const char *const *list, size_t n) {
  for (size_t i = 0; i < n; i++) if (eqNoCase(t, list[i])) return true;
  return false;
}
static const char *const kMaterials[] = {"pla", "pla+", "petg", "abs", "asa", "tpu", "pva", "hips", "pacf", "placf", "petgcf", "pa6", "pa12", "pctg"};
// words that are only noise right next to a material ("PLA Basic", "Silk PLA", "PETG-CF"); elsewhere they may be part of a name
static const char *const kFinishes[] = {"cf", "gf", "hf", "silk", "matte", "basic", "tough", "glow", "galaxy", "marble", "sparkle", "translucent"};
static const char *const kPrinters[] = {"bambu", "bambulab", "bbl", "a1", "a1m", "a1mini", "p1s", "p1p", "p2s", "x1", "x1c", "x1e", "h2d", "h2s", "ams"};
static const char *const kSlicer[] = {"plate", "plates", "gcode", "3mf", "stl", "step", "stp", "obj", "nozzle", "layer", "layers", "infill", "sliced",
                                      "profile", "default", "mm"};
#define LIST(a) a, sizeof(a) / sizeof(a[0])

static bool isNoiseWord(char *const *tok, int nt, int i) {
  const char *t = tok[i];
  if (inList(t, LIST(kMaterials)) || inList(t, LIST(kPrinters)) || inList(t, LIST(kSlicer))) return true;
  const char *prev = i > 0 ? tok[i - 1] : "", *next = i + 1 < nt ? tok[i + 1] : "";
  if (inList(t, LIST(kFinishes)) && (inList(prev, LIST(kMaterials)) || inList(next, LIST(kMaterials)))) return true;
  if (eqNoCase(t, "lab") && eqNoCase(prev, "bambu")) return true;       // "Bambu Lab"
  if (eqNoCase(t, "mini") && eqNoCase(prev, "a1")) return true;        // "A1 mini"
  return false;
}

// Strips folders and (repeated) file extensions: "/data/Metadata/plate_1.gcode.3mf" -> "plate_1"
static void baseName(const char *in, char *out, size_t n) {
  const char *s = in;
  for (const char *p = in; *p; p++) if (*p == '/' || *p == '\\') s = p + 1;
  snprintf(out, n, "%s", s);
  static const char *ext[] = {".3mf", ".gcode", ".bgcode", ".stl", ".step", ".stp", ".obj", ".amf"};
  bool again = true;
  while (again) {
    again = false;
    const size_t L = strlen(out);
    for (const char *e : ext) {
      const size_t k = strlen(e);
      if (L > k) {
        bool m = true;
        for (size_t i = 0; i < k; i++) if (lc(out[L - k + i]) != lc(e[i])) { m = false; break; }
        if (m) { out[L - k] = 0; again = true; break; }
      }
    }
  }
}

void shortJobTitle(const char *name, char *out, size_t n) {
  if (!out || !n) return;
  out[0] = 0;
  char base[128];
  baseName(name ? name : "", base, sizeof base);

  // 1) split into tokens on separators, keeping '.' inside tokens for now (0.4mm, v1.2)
  char buf[160];
  size_t bl = 0;
  for (const char *p = base; *p && bl + 2 < sizeof buf; p++) {
    const unsigned char c = (unsigned char)*p;
    const bool sep = c == '_' || c == '-' || c == ' ' || c == '+' || c == ',' || c == '(' || c == ')' || c == '[' || c == ']' ||
                     c == '{' || c == '}' || c == '#' || c == '&' || c == '\t';
    if (sep) { buf[bl++] = ' '; continue; }
    // CamelCase: "CuteDragon" -> "Cute Dragon", "3DBenchy" -> "3D Benchy"
    if (p > base && isupper(c) && bl && buf[bl - 1] != ' ') {
      const unsigned char prev = (unsigned char)p[-1], next = (unsigned char)p[1];
      if (islower(prev) || (isupper(prev) && islower(next))) buf[bl++] = ' ';
    }
    buf[bl++] = (char)c;
  }
  buf[bl] = 0;

  char *tok[kMaxTokens];
  int nt = 0;
  for (char *p = buf; *p && nt < kMaxTokens;) {
    while (*p == ' ') p++;
    if (!*p) break;
    tok[nt++] = p;
    while (*p && *p != ' ') p++;
    if (*p) *p++ = 0;
  }

  // 2) drop noise; remember a plate number for the fallback
  int plateNo = -1;
  const char *keep[kMaxTokens];
  int nk = 0;
  for (int i = 0; i < nt; i++) {
    char *t = tok[i];
    while (*t == '.') t++;                                            // ".hidden" or a stray dot
    size_t L = strlen(t);
    while (L && t[L - 1] == '.') t[--L] = 0;
    if (!L) continue;
    if (eqNoCase(t, "plate") && i + 1 < nt && allDigits(tok[i + 1]) && strlen(tok[i + 1]) <= kMaxPlateDigits) {
      plateNo = 0;
      for (const char *d = tok[i + 1]; *d; d++) plateNo = plateNo * 10 + (*d - '0');
    }
    tok[i] = t;
    if (allDigits(t) || isMeasure(t) || isDuration(t) || isVersion(t) || isNoiseWord(tok, nt, i)) continue;
    // "PLA-CF" style parts were split already; a remaining token made only of punctuation is skipped
    bool alnum = false; for (const char *c = t; *c; c++) if (isalnum((unsigned char)*c) || ((unsigned char)*c >= 0x80)) { alnum = true; break; }
    if (!alnum) continue;
    // no duplicates ("Benchy Benchy")
    bool dup = false; for (int k = 0; k < nk; k++) if (eqNoCase(keep[k], t)) { dup = true; break; }
    if (dup) continue;
    keep[nk++] = t;
  }

  // 3) join up to kMaxWords words / kMaxChars characters (whole words only); lower-case words get a capital letter
  const size_t cap = kMaxChars < n - 1 ? kMaxChars : n - 1;
  size_t ol = 0;
  for (int k = 0, words = 0; k < nk && words < kMaxWords; k++, words++) {
    const char *w = keep[k];
    const size_t L = strlen(w);
    const size_t sep = ol ? 1 : 0;
    size_t copy = L;
    if (ol + sep + L > cap) {
      if (ol) break;                                                  // whole words only
      copy = cap;                                                     // a single very long word: cut it
      while (copy && ((unsigned char)w[copy] & 0xC0) == 0x80) copy--; // never cut a UTF-8 character in half
    }
    if (sep) out[ol++] = ' ';
    memcpy(out + ol, w, copy);
    bool allLower = true;                                              // "bracket" -> "Bracket"; "x4", "DEMO", "iPhone" stay as they are
    for (size_t c = 0; c < copy; c++) if (!islower((unsigned char)w[c])) { allLower = false; break; }
    if (allLower && islower((unsigned char)out[ol])) out[ol] = (char)toupper((unsigned char)out[ol]);
    ol += copy;
    out[ol] = 0;
    if (copy < L) break;
  }
  if (ol == 0) {
    if (plateNo > 0) snprintf(out, n, "Plate %d", plateNo);
    else snprintf(out, n, "Print job");
  }
}

}  // namespace pm
