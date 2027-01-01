#include "gtl/top_n.h"

#include <cstdio>
#include <memory>
#include <vector>

#include "ansi.h"
#include "base/logging.h"

static void Test() {
  // Top 10 integers under 100! You won't believe number #4!
  gtl::TopN<int> top(10);

  int a = 1;
  for (int i = 0; i < 100; i++) {
    a += 71;
    a %= 100;
    top.push(a);
  }

  std::unique_ptr<std::vector<int>> v(top.Extract());
  top.Reset();

  // Now should have 99, 98, ...
  CHECK(v->size() == 10);
  for (int i = 0; i < 10; i++) {
    CHECK((*v)[i] == 99 - i) << (*v)[i];
  }
}

// Regression: Popping and std::move used to happen in the wrong order
// when using the "dropped" argument, temporarily violating the heap
// precondition. Only really shows up in asserting builds, though.
static void TestDropped() {
  TopN<std::string, std::less<std::string>> top(2);
  std::string dropped = "x";
  top.push("cherry", &dropped);
  CHECK(dropped == "x");
  top.push("apple", &dropped);
  CHECK(dropped == "x");
  top.push("banana", &dropped);
  CHECK(dropped == "cherry");
  top.push("aardvark", &dropped);
  CHECK(dropped == "banana");

  std::unique_ptr<std::vector<std::string>> v(top.Extract());
  top.Reset();
  CHECK(v->size() == 2);
  CHECK((*v)[0] == "aardvark");
  CHECK((*v)[1] == "apple");
}

int main(int argc, char **argv) {
  ANSI::Init();
  Test();

  Print("OK\n");
  return 0;
}

