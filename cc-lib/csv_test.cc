
#include "csv.h"

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "base/logging.h"

static void TestParseToVector() {
  std::vector<std::vector<std::string>> csv =
    CSV::ParseFile("test.csv");

  /*
    column one, two, three
    1,2,3
    5,,6
    incomplete line,
    "quoted, string","", nothing
  */

  for (const std::vector<std::string> &row : csv) {
    for (const std::string &field : row) {
      printf("[%s]", field.c_str());
    }
    printf("\n");
  }

  CHECK(csv.size() == 4);
  CHECK(csv[0].size() == 3);
  CHECK(csv[0][0] == "1");
  CHECK(csv[0][1] == "2");
  CHECK(csv[0][2] == "3");
  CHECK(csv[1].size() == 3);
  CHECK(csv[1][1] == "");
  CHECK(csv[2].size() == 2);
  CHECK(csv[2][0] == "incomplete line");
  CHECK(csv[2][1] == "");
  CHECK(csv[3].size() == 3);
  CHECK(csv[3][0] == "quoted, string");
  CHECK(csv[3][1] == "");
  CHECK(csv[3][2] == " nothing");
}

static std::vector<std::vector<std::string>> ParseString(
    const std::string &contents,
    bool include_header = false) {
  const std::string filename = "csv_test_tmp.csv";
  {
    std::ofstream out(filename, std::ios::binary | std::ios::trunc);
    CHECK(out.is_open());
    out.write(contents.data(), contents.size());
  }
  std::vector<std::vector<std::string>> csv =
      CSV::ParseFile(filename, include_header);
  std::remove(filename.c_str());
  return csv;
}

static void TestMissingAndEmptyFiles() {
  {
    std::vector<std::vector<std::string>> csv =
        CSV::ParseFile("nonexistent_file_for_csv_test.csv");
    CHECK(csv.empty());
  }

  {
    std::vector<std::vector<std::string>> csv = ParseString("");
    CHECK(csv.empty());
  }

  {
    std::vector<std::vector<std::string>> csv = ParseString("", true);
    CHECK(csv.empty());
  }
}

static void TestIncludeHeader() {
  std::vector<std::vector<std::string>> csv =
      CSV::ParseFile("test.csv", true);
  CHECK(csv.size() == 5);
  CHECK(csv[0].size() == 3);
  CHECK(csv[0][0] == "column one");
  CHECK(csv[0][1] == " two");
  CHECK(csv[0][2] == " three");
  CHECK(csv[1].size() == 3);
  CHECK(csv[1][0] == "1");
  CHECK(csv[4].size() == 3);
  CHECK(csv[4][0] == "quoted, string");
}

static void TestFinalEmptyQuotedField() {
  {
    std::vector<std::vector<std::string>> csv =
        ParseString("h1,h2\na,\"\"");
    CHECK(csv.size() == 1);
    CHECK(csv[0].size() == 2);
    CHECK(csv[0][0] == "a");
    CHECK(csv[0][1] == "");
  }

  {
    std::vector<std::vector<std::string>> csv =
        ParseString("h1,h2\na,\"\"\n");
    CHECK(csv.size() == 1);
    CHECK(csv[0].size() == 2);
    CHECK(csv[0][0] == "a");
    CHECK(csv[0][1] == "");
  }

  {
    std::vector<std::vector<std::string>> csv =
        ParseString("\"\"", true);
    CHECK(csv.size() == 1);
    CHECK(csv[0].size() == 1);
    CHECK(csv[0][0] == "");
  }
}

static void TestBlankLines() {
  const std::vector<std::vector<std::string>> expected = {
      {"1"}, {""}, {"3"}, {""}, {""}, {"5"}
  };

  {
    std::vector<std::vector<std::string>> csv =
        ParseString("h\n1\n\n3\n\n\n5\n");
    CHECK(csv == expected);
  }

  {
    std::vector<std::vector<std::string>> csv =
        ParseString("h\r\n1\r\n\r\n3\r\n\r\n\r\n5\r\n");
    CHECK(csv == expected);
  }
}

static void TestTrailingTextAfterQuote() {
  {
    std::vector<std::vector<std::string>> csv =
        ParseString("h,i\na,\"b\" \nc,d\ne,f\n");
    CHECK(csv.size() == 3);
    CHECK(csv[0].size() == 2);
    CHECK(csv[0][0] == "a");
    CHECK(csv[0][1] == "b ");
    CHECK(csv[1].size() == 2);
    CHECK(csv[1][0] == "c");
    CHECK(csv[1][1] == "d");
    CHECK(csv[2].size() == 2);
    CHECK(csv[2][0] == "e");
    CHECK(csv[2][1] == "f");
  }

  {
    std::vector<std::vector<std::string>> csv =
        ParseString("h,i\na,\"b\"x,c\nd,\"e\"\"f\"g,h\n");
    CHECK(csv.size() == 2);
    CHECK(csv[0].size() == 3);
    CHECK(csv[0][0] == "a");
    CHECK(csv[0][1] == "bx");
    CHECK(csv[0][2] == "c");
    CHECK(csv[1].size() == 3);
    CHECK(csv[1][0] == "d");
    CHECK(csv[1][1] == "e\"fg");
    CHECK(csv[1][2] == "h");
  }

  {
    std::vector<std::vector<std::string>> csv =
        ParseString("h,i\na,\"b\" ");
    CHECK(csv.size() == 1);
    CHECK(csv[0].size() == 2);
    CHECK(csv[0][0] == "a");
    CHECK(csv[0][1] == "b ");
  }
}

static void TestCRLFSplitAcrossChunkBoundary() {
  // 41-byte header + 249,999 * 40-byte rows puts '\r' at offset 9,999,999
  // and '\n' at offset 10,000,000 (ITERATION_CHUNK_SIZE).
  const std::string header =
      "01234567890123456789,012345678901234567\r\n";
  const std::string row =
      "01234567890123456789,01234567890123456\r\n";
  CHECK(header.size() == 41);
  CHECK(row.size() == 40);

  const int num_rows = 250000;
  std::string contents;
  contents.reserve(header.size() + num_rows * row.size());
  contents += header;
  for (int i = 0; i < num_rows; i++) {
    contents += row;
  }
  CHECK(contents[9999999] == '\r');
  CHECK(contents[10000000] == '\n');

  std::vector<std::vector<std::string>> csv = ParseString(contents);
  CHECK(csv.size() == (size_t)num_rows);
  CHECK(csv[249998].size() == 2);
  CHECK(csv[249999].size() == 2);
}

int main(int argc, char **argv) {

  TestParseToVector();
  TestMissingAndEmptyFiles();
  TestIncludeHeader();
  TestFinalEmptyQuotedField();
  TestBlankLines();
  TestTrailingTextAfterQuote();
  TestCRLFSplitAcrossChunkBoundary();

  printf("OK\n");
  return 0;
}
