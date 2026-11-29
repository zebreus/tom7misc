#include "process-util.h"

#include <vector>
#include <cstdio>
#include <format>
#include <optional>
#include <string>

#include "ansi.h"
#include "base/logging.h"
#include "base/print.h"
#include "hexdump.h"
#include "span-util.h"

using namespace std;

static void TestGetOutput(const char *proc) {
  #ifdef __MINGW64__
  Print(stderr, "\n\nNote: "
        ARED("This is known to fail on Windows") ".\n\n");
  #endif

  {
    string cmd1 = std::format("{} -child", proc);
    Print("running self: [{}]\n", cmd1);

    std::optional<string> reso =
      ProcessUtil::GetOutput(cmd1);

    CHECK(reso.has_value());
    // XXX This used to look for \r\n, suggesting that we are not
    // doing line ending conversion correctly on windows!
    CHECK_EQ(reso.value(), "i am child (:\n") <<
      "Got:\n" << HexDump::Color(reso.value());
  }

  {
    string cmd2 = std::format("{} -longchild", proc);
    Print("running self: [{}]\n", cmd2);

    std::optional<string> reso =
      ProcessUtil::GetOutput(cmd2);

    CHECK(reso.has_value());
    const string &res = reso.value();
    CHECK_EQ(res.size(), 555) << res.size() << "\nGot:\n"
                              << HexDump::Color(res);
    for (int i = 0; i < (int)res.size(); i++) {
      uint8_t c = res[i];
      CHECK_EQ(c, i & 255) << i << " got " << (int)res[i] <<
        "\nFull result:\n" << HexDump::Color(res);
    }
  }
}

static void TestSpawn(const char *proc) {
  CHECK(0 == ProcessUtil::Spawn(proc, Span{"-child"}));
  CHECK(42 == ProcessUtil::Spawn(proc, Span{"-child\"quote", "space man"}));
}

int main(int argc, char **argv) {
  ANSI::Init();

  const char *proc = argv[0];

  if (argc > 1) {
    string arg = argv[1];

    if (arg == "-child") {
      Print("i am child (:\n");
      return 0;
    } else if (arg == "-longchild") {
      for (int i = 0; i < 555; i++) {
        unsigned char c = (i & 255);
        fwrite(&c, 1, 1, stdout);
      }
      return 0;
    } else if (arg == "-child\"quote") {
      CHECK(argc == 3);
      std::string_view arg2 = argv[2];
      CHECK(arg2 == "space man") << arg2;
      return 42;
    } else {
      LOG(FATAL) << "Unexpected argument(s). Got: " << argc;
      return -1;
    }
  }

  TestGetOutput(proc);
  TestSpawn(proc);

  Print("OK!\n");
  return 0;
}

