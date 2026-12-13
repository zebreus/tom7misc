
#include "rapidjson/document.h"

#include <cstdio>
#include <string>

#include "ansi.h"
#include "base/print.h"
#include "base/logging.h"

using std::string;

// Test of rapidjson library, and a simple example.
static void TestRapid() {
  using namespace rapidjson;
  Document document;
  CHECK(!document.Parse(R"({ "a": 5, "b": "hello", "c": [3, 4] })").
        HasParseError());
  CHECK(document.IsObject());
  CHECK(document.HasMember("a"));
  CHECK(document.HasMember("b"));
  CHECK(!document.HasMember("no"));
  CHECK_EQ("hello", (string)document["b"].GetString());
  CHECK_EQ((string)"hello", document["b"].GetString());
  CHECK(document["a"].IsNumber());
  CHECK(document["a"].IsInt());
  CHECK_EQ(5, document["a"].GetInt());

  const Value &c = document["c"];
  CHECK(c.IsArray());
  CHECK_EQ(2, c.Size());
  std::vector<int> vs;
  for (const Value &v : c.GetArray()) {
    CHECK(v.IsInt());
    vs.push_back(v.GetInt());
  }
  CHECK(vs.size() == 2 && vs[0] == 3 && vs[1] == 4);
}

int main(int argc, char **argv) {
  ANSI::Init();

  TestRapid();

  Print("OK\n");
  return 0;
}
