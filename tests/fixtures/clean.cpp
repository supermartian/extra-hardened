#include <cstdlib>
namespace demo {
enum class Kind : unsigned { first, second };
struct Safe {
  int malloc(int n) { return n; }
};
int clean(int n) {
  Safe s{};
  auto x = static_cast<unsigned>(n);
  int *p = nullptr;
  (void)s.malloc(n);
  if (p != nullptr) {
    ++x;
  } else if (x == 0U) {
    x = 1U;
  } else {
    ++x;
  }
  return static_cast<int>(x);
}
}  // namespace demo
namespace demo {
void keep() {
  static const int initial = 42;
  (void)initial;
  if (int x = clean(1); x > 0) {
    (void)x;
  }
  const auto red = 1;
  const auto green = 2;
  switch (red) {
    case red:
      break;
    case green:
      break;
    default:
      break;
  }
}
}  // namespace demo
