#include "check.h"
#include "../printer_monitor/pm_format.h"

int g_checks = 0, g_failed = 0;
const char *g_section = "";

void testParser();
void testState();
void testEvents();
void testGesture();
void testAssembler();
void testFormat();
void testConfig();
void testClassify();
void testAnnounce();
void testPresence();
void testJobTitle();
void testScreenRot();
void testTimezone();
void testRecovery();

// The zone every test runs in unless it installs its own: UTC+4, no daylight saving.
int32_t testZone(int64_t) { return 4 * 3600; }

int main() {
  pm::setUtcOffsetFn(testZone);
  testFormat();
  testTimezone();
  testConfig();
  testClassify();
  testAnnounce();
  testPresence();
  testJobTitle();
  testScreenRot();
  testParser();
  testState();
  testRecovery();
  testEvents();
  testGesture();
  testAssembler();
  printf("\n%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
