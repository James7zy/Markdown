// Minimal zero-dependency test runner (ADR-0001).
#pragma once
#include <cstdio>
#include <vector>

namespace mt {
struct Case {
  const char* name;
  void (*fn)();
};
inline std::vector<Case>& registry() {
  static std::vector<Case> r;
  return r;
}
inline int& failures() {
  static int f = 0;
  return f;
}
struct Reg {
  Reg(const char* n, void (*fn)()) { registry().push_back({n, fn}); }
};
}  // namespace mt

#define TEST(name)                               \
  static void name();                            \
  static const mt::Reg name##_reg(#name, name);  \
  static void name()

#define CHECK(cond)                                                       \
  do {                                                                    \
    if (!(cond)) {                                                        \
      std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__,         \
                   __LINE__, #cond);                                      \
      ++mt::failures();                                                   \
    }                                                                     \
  } while (0)

#define CHECK_EQ(a, b)                                                    \
  do {                                                                    \
    if (!((a) == (b))) {                                                  \
      std::fprintf(stderr, "%s:%d: CHECK_EQ(%s, %s) failed\n", __FILE__,  \
                   __LINE__, #a, #b);                                     \
      ++mt::failures();                                                   \
    }                                                                     \
  } while (0)
