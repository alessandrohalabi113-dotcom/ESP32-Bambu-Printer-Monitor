#include "check.h"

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

int main() {
  testFormat();
  testConfig();
  testClassify();
  testAnnounce();
  testPresence();
  testJobTitle();
  testScreenRot();
  testParser();
  testState();
  testEvents();
  testGesture();
  testAssembler();
  printf("\n%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
