// Tiny test runner. Include from exactly one translation unit per binary:
// it defines main().
#ifndef TEST_H
#define TEST_H

#include <stdint.h>
#include <stdio.h>

#include <string>
#include <type_traits>
#include <vector>

namespace testing {

struct TestCase {
  const char* name;
  void (*fn)();
};

inline std::vector<TestCase>& registry() {
  static std::vector<TestCase> tests;
  return tests;
}

inline bool currentFailed = false;

struct Registrar {
  Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

inline void fail(const char* file, int line, const std::string& what) {
  printf("  %s:%d: %s\n", file, line, what.c_str());
  currentFailed = true;
}

template <typename T>
std::string show(const T& v) {
  if constexpr (std::is_integral_v<T> || std::is_enum_v<T>) {
    return std::to_string(static_cast<long long>(v));
  } else {
    return "(unprintable)";
  }
}

inline std::string show(const std::vector<uint8_t>& v) {
  std::string s;
  char hex[4];
  for (uint8_t b : v) {
    snprintf(hex, sizeof(hex), "%02X ", b);
    s += hex;
  }
  return "[" + s + "]";
}

}  // namespace testing

#define TEST(name)                                                       \
  static void test_##name();                                             \
  static testing::Registrar registrar_##name(#name, test_##name);        \
  static void test_##name()

#define CHECK(cond)                                                      \
  do {                                                                   \
    if (!(cond)) testing::fail(__FILE__, __LINE__, "CHECK(" #cond ")");  \
  } while (0)

#define CHECK_EQ(a, b)                                                   \
  do {                                                                   \
    const auto& va_ = (a);                                               \
    const auto& vb_ = (b);                                               \
    if (!(va_ == vb_))                                                   \
      testing::fail(__FILE__, __LINE__,                                  \
                    "CHECK_EQ(" #a ", " #b "): " + testing::show(va_) +  \
                        " != " + testing::show(vb_));                    \
  } while (0)

int main() {
  int passed = 0;
  int failed = 0;
  for (const testing::TestCase& t : testing::registry()) {
    testing::currentFailed = false;
    t.fn();
    printf("%s %s\n", testing::currentFailed ? "FAIL" : "PASS", t.name);
    if (testing::currentFailed) {
      failed++;
    } else {
      passed++;
    }
  }
  printf("%d passed, %d failed\n", passed, failed);
  return failed == 0 ? 0 : 1;
}

#endif
