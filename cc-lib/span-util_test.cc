
#include "span-util.h"

#include <span>
#include <string>
#include <string_view>

#include "base/logging.h"
#include "base/print.h"
#include "ansi.h"

static void TakeSpanOfStringView3(std::span<const std::string_view> args) {
  CHECK(args.size() == 3);
  CHECK(args[0] == "hello" && args[1] == "'n" && args[2] == "goodbye");
}

static void TakeSpanOfInt3(std::span<const int> args) {
  CHECK(args.size() == 3);
  CHECK(args[0] < args[1] && args[1] < args[2]);
}

static void TestSpanOfInt() {
  TakeSpanOfInt3(Span{1, 2, 3});
  TakeSpanOfInt3(Span{10, 20, 30});
}

static void TestSpanOfStringView() {
  std::string hello = "hello", n = "'n", goodbye = "goodbye";
  TakeSpanOfStringView3(Span{hello, n, goodbye});

  TakeSpanOfStringView3(Span{"hello", "'n", "goodbye"});
}

int main(int argc, char **argv) {
  ANSI::Init();

  TestSpanOfInt();
  TestSpanOfStringView();

  Print("OK\n");
  return 0;
}
