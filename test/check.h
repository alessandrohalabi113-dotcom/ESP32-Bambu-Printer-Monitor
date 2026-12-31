// Minimal check macros for the host tests (no framework needed).
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <string>
#include <vector>

extern int g_checks, g_failed;
extern const char *g_section;

#define SECTION(name) do { g_section = (name); printf("[%s]\n", g_section); } while (0)
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_failed++; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { g_checks++; auto _a = (a); auto _b = (b); if (!(_a == _b)) { g_failed++; printf("  FAIL %s:%d  %s == %s  (got %lld vs %lld)\n", __FILE__, __LINE__, #a, #b, (long long)_a, (long long)_b); } } while (0)
#define CHECK_STR(a, b) do { g_checks++; std::string _a = (a); std::string _b = (b); if (_a != _b) { g_failed++; printf("  FAIL %s:%d  %s == \"%s\"  (got \"%s\")\n", __FILE__, __LINE__, #a, _b.c_str(), _a.c_str()); } } while (0)
#define CHECK_NEAR(a, b, eps) do { g_checks++; double _a = (a), _b = (b); if (fabs(_a - _b) > (eps)) { g_failed++; printf("  FAIL %s:%d  %s ~ %s  (got %g vs %g)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)
