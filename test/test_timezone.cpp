// Local time in zones other than the test default (UTC+4): half-hour offsets, daylight saving, and the PM_TIMEZONE examples.
#include "check.h"
#include "../printer_monitor/pm_format.h"
#include <stdlib.h>
#include <time.h>

using namespace pm;

int32_t testZone(int64_t epochUtc);                          // test_main.cpp

static const int64_t kNoon = 1792411200;                     // Monday 2026-10-19 12:00 UTC
static const int64_t kSummerEnds = 1792890000;               // Sunday 2026-10-25 01:00 UTC: clocks in Europe go back

static int32_t zoneIndia(int64_t) { return 5 * 3600 + 1800; }
static int32_t zoneNewfoundland(int64_t) { return -(3 * 3600 + 1800); }
static int32_t zoneLondon(int64_t t) { return t < kSummerEnds ? 3600 : 0; }

static struct tm brokenDown(int year, int mon, int mday, int yday, int hour, int min) {
  struct tm t = {};
  t.tm_year = year - 1900; t.tm_mon = mon - 1; t.tm_mday = mday; t.tm_yday = yday; t.tm_hour = hour; t.tm_min = min;
  return t;
}

#if defined(__unix__) || defined(__APPLE__)
static int32_t libraryOffset(const char *tz, int64_t epochUtc) {   // the same steps as net_manager.cpp
  setenv("TZ", tz, 1);
  tzset();
  const time_t t = (time_t)epochUtc;
  struct tm local, utc;
  localtime_r(&t, &local);
  gmtime_r(&t, &utc);
  return utcOffsetFromTm(local, utc);
}
#endif

void testTimezone() {
  char b[32];

  SECTION("time zone: UTC when nothing is installed");
  setUtcOffsetFn(nullptr);
  CHECK_EQ(utcOffsetAt(kNoon), 0);
  fmtClockHM(kNoon, b, sizeof b); CHECK_STR(b, "12:00");
  fmtEta(kNoon + 34200, kNoon, b, sizeof b); CHECK_STR(b, "21:30");              // the same moment is "Tomorrow 01:30" at UTC+4

  SECTION("time zone: half-hour offsets, and a day that differs from UTC's");
  setUtcOffsetFn(zoneIndia);
  fmtClockHM(kNoon, b, sizeof b); CHECK_STR(b, "17:30");
  setUtcOffsetFn(zoneNewfoundland);
  fmtClockHM(kNoon, b, sizeof b); CHECK_STR(b, "08:30");
  CHECK_EQ(weekdayLocal(kNoon), 1);
  CHECK_EQ(weekdayLocal(kNoon - 10 * 3600), 0);                                  // Monday 02:00 UTC is still Sunday 22:30 there

  SECTION("time zone: a print that runs across the end of summer time");
  setUtcOffsetFn(zoneLondon);
  fmtClockHM(kSummerEnds - 1800, b, sizeof b); CHECK_STR(b, "01:30");
  fmtClockHM(kSummerEnds + 1800, b, sizeof b); CHECK_STR(b, "01:30");            // the hour that happens twice
  fmtEta(kSummerEnds + 11 * 3600, kSummerEnds - 13 * 3600, b, sizeof b); CHECK_STR(b, "Tomorrow 12:00");

  SECTION("time zone: offset text");
  fmtUtcOffset(0, b, sizeof b); CHECK_STR(b, "UTC");
  fmtUtcOffset(4 * 3600, b, sizeof b); CHECK_STR(b, "UTC+4");
  fmtUtcOffset(-5 * 3600, b, sizeof b); CHECK_STR(b, "UTC-5");
  fmtUtcOffset(5 * 3600 + 2700, b, sizeof b); CHECK_STR(b, "UTC+5:45");
  fmtUtcOffset(-(3 * 3600 + 1800), b, sizeof b); CHECK_STR(b, "UTC-3:30");

  SECTION("time zone: offset from broken-down times, also across midnight and New Year");
  CHECK_EQ(utcOffsetFromTm(brokenDown(2026, 10, 19, 291, 16, 0), brokenDown(2026, 10, 19, 291, 12, 0)), 4 * 3600);
  CHECK_EQ(utcOffsetFromTm(brokenDown(2026, 10, 20, 292, 1, 30), brokenDown(2026, 10, 19, 291, 21, 30)), 4 * 3600);
  CHECK_EQ(utcOffsetFromTm(brokenDown(2026, 10, 19, 291, 22, 0), brokenDown(2026, 10, 20, 292, 1, 30)), -(3 * 3600 + 1800));
  CHECK_EQ(utcOffsetFromTm(brokenDown(2027, 1, 1, 0, 2, 0), brokenDown(2026, 12, 31, 364, 22, 0)), 4 * 3600);
  CHECK_EQ(utcOffsetFromTm(brokenDown(2026, 12, 31, 364, 20, 0), brokenDown(2027, 1, 1, 0, 1, 0)), -5 * 3600);

#if defined(__unix__) || defined(__APPLE__)
  SECTION("time zone: the PM_TIMEZONE examples in monitor_config.example.h mean what they say");
  {
    const int64_t winter = 1768478400, summer = 1784116800;                     // 2026-01-15 and 2026-07-15, 12:00 UTC
    struct { const char *tz; int32_t winterS, summerS; } t[] = {
      {"GST-4", 14400, 14400},
      {"UTC0", 0, 0},
      {"GMT0BST,M3.5.0/1,M10.5.0", 0, 3600},
      {"CET-1CEST,M3.5.0,M10.5.0/3", 3600, 7200},
      {"IST-5:30", 19800, 19800},
      {"EST5EDT,M3.2.0,M11.1.0", -18000, -14400},
      {"PST8PDT,M3.2.0,M11.1.0", -28800, -25200},
    };
    for (auto &c : t) {
      CHECK_EQ(libraryOffset(c.tz, winter), c.winterS);
      CHECK_EQ(libraryOffset(c.tz, summer), c.summerS);
    }
    CHECK_EQ(libraryOffset("GMT0BST,M3.5.0/1,M10.5.0", kSummerEnds - 1), 3600);
    CHECK_EQ(libraryOffset("GMT0BST,M3.5.0/1,M10.5.0", kSummerEnds), 0);
    unsetenv("TZ");
    tzset();
  }
#endif

  setUtcOffsetFn(testZone);
}
