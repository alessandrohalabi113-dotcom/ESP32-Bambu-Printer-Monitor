#include "announce.h"
#include "pm_format.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace pm {

static bool startsWithNoCase(const char *s, size_t n, const char *prefix) {
  const size_t p = strlen(prefix);
  if (n < p) return false;
  for (size_t i = 0; i < p; i++) if (tolower((unsigned char)s[i]) != tolower((unsigned char)prefix[i])) return false;
  return true;
}

static bool containsNoCase(const char *s, size_t n, const char *needle) {
  const size_t k = strlen(needle);
  for (size_t i = 0; i + k <= n; i++) if (startsWithNoCase(s + i, n - i, needle)) return true;
  return false;
}

// Copies [v, v+n) into out (trimmed). Returns the copied length.
static size_t copyTrim(const char *v, size_t n, char *out, size_t cap) {
  while (n && (*v == ' ' || *v == '\t')) { v++; n--; }
  while (n && (v[n - 1] == ' ' || v[n - 1] == '\t' || v[n - 1] == '\r')) n--;
  if (n >= cap) n = cap - 1;
  memcpy(out, v, n);
  out[n] = 0;
  return n;
}

// "192.168.1.5", "http://192.168.1.5:80/x" -> "192.168.1.5"; anything else -> empty.
static void ipFromLocation(const char *loc, char *out, size_t cap) {
  out[0] = 0;
  const char *p = loc;
  if (startsWithNoCase(p, strlen(p), "http://")) p += 7;
  char tmp[16]; size_t k = 0;
  while (p[k] && (isdigit((unsigned char)p[k]) || p[k] == '.') && k < sizeof tmp - 1) { tmp[k] = p[k]; k++; }
  tmp[k] = 0;
  if (p[k] && p[k] != ':' && p[k] != '/') return;                   // something else follows (a host name, too long ...)
  uint32_t ip;
  if (parseIp4(tmp, ip)) snprintf(out, cap, "%s", tmp);
}

static bool plausibleSerial(const char *s) {
  const size_t n = strlen(s);
  if (n < 8 || n > 31) return false;
  for (size_t i = 0; i < n; i++) if (!isalnum((unsigned char)s[i])) return false;
  return true;
}

bool parseAnnounce(const char *buf, size_t len, const char *srcIp, Announce &out) {
  out = Announce();
  if (!buf || len < 10) return false;
  if (!startsWithNoCase(buf, len, "NOTIFY ") && !startsWithNoCase(buf, len, "HTTP/1.1 200")) return false;
  if (!containsNoCase(buf, len, "bambu")) return false;                // NT "urn:bambulab-com:..." / "Dev*.bambu.com" headers

  char loc[48] = {0};
  bool alive = true;
  size_t i = 0;
  while (i < len) {
    size_t e = i;
    while (e < len && buf[e] != '\n') e++;
    const char *line = buf + i;
    const size_t n = e - i;
    const char *colon = (const char *)memchr(line, ':', n);
    if (colon) {
      const size_t kn = (size_t)(colon - line);
      const char *v = colon + 1;
      const size_t vn = n - kn - 1;
      auto is = [&](const char *key) { return kn == strlen(key) && startsWithNoCase(line, kn, key); };
      if (is("USN")) copyTrim(v, vn, out.serial, sizeof out.serial);
      else if (is("Location")) copyTrim(v, vn, loc, sizeof loc);
      else if (is("DevModel.bambu.com")) copyTrim(v, vn, out.model, sizeof out.model);
      else if (is("DevConnect.bambu.com")) copyTrim(v, vn, out.connect, sizeof out.connect);
      else if (is("NTS")) { char nts[24]; copyTrim(v, vn, nts, sizeof nts); alive = !containsNoCase(nts, strlen(nts), "byebye"); }
    }
    i = e + 1;
  }
  if (!alive) return false;                                          // a "going away" notice is not a sign of life
  if (!plausibleSerial(out.serial)) return false;
  ipFromLocation(loc, out.ip, sizeof out.ip);
  if (!out.ip[0] && srcIp) { uint32_t ip; if (parseIp4(srcIp, ip)) snprintf(out.ip, sizeof out.ip, "%s", srcIp); }
  return true;
}

}  // namespace pm
