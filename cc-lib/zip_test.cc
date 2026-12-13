
#include "zip.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <format>
#include <span>
#include <utility>
#include <vector>
#include <string_view>
#include <cstdint>
#include <memory>
#include <string>

#include "ansi.h"
#include "arcfour.h"
#include "base/logging.h"
#include "base/print.h"
#include "base/stringprintf.h"
#include "image.h"
#include "periodically.h"
#include "randutil.h"
#include "threadutil.h"
#include "timer.h"
#include "util.h"

// These do whole-buffer decompression, but using the stream interface,
// to exercise that.

static std::vector<uint8_t> StreamUnzipPtr(const uint8_t *data, size_t size) {
  std::unique_ptr<ZIP::DecodeBuffer> dec(ZIP::DecodeBuffer::Create());
  CHECK(dec.get() != nullptr);

  dec->InsertPtr(data, size);

  return dec->GetOutputVector();
}

static std::vector<uint8_t> StreamUnzipVector(const std::vector<uint8_t> &v) {
  return StreamUnzipPtr(v.data(), v.size());
}

static std::string StreamUnzipString(const std::string &s) {
  std::unique_ptr<ZIP::DecodeBuffer> dec(ZIP::DecodeBuffer::Create());
  CHECK(dec.get() != nullptr);

  dec->InsertString(s);

  return dec->GetOutputString();
}


static std::vector<uint8_t> StreamZipPtr(const uint8_t *data, size_t size,
                                         int level = 7) {
  std::unique_ptr<ZIP::EncodeBuffer> enc(ZIP::EncodeBuffer::Create(level));
  CHECK(enc.get() != nullptr);

  enc->InsertPtr(data, size);
  enc->Finalize();
  return enc->GetOutputVector();
}

static std::vector<uint8_t> StreamZipVector(const std::vector<uint8_t> &v,
                                            int level = 7) {
  return StreamZipPtr(v.data(), v.size(), level);
}

static std::string StreamZipString(const std::string &s, int level) {
  std::unique_ptr<ZIP::EncodeBuffer> enc(ZIP::EncodeBuffer::Create(level));
  CHECK(enc.get() != nullptr);

  enc->InsertString(s);
  enc->Finalize();
  return enc->GetOutputString();
}


static std::string DumpString(std::string_view s) {
  std::string out = std::format("{} bytes:\n", (int)s.size());

  for (int p = 0; p < (int)s.size(); p += 16) {
    // Print line, first hex, then ascii
    for (int i = 0; i < 16; i++) {
      int idx = p + i;
      if (idx < (int)s.size()) {
        uint8_t c = s[idx];
        AppendFormat(&out, "{:02x} ", c);
      } else {
        AppendFormat(&out, " . ");
      }
    }

    AppendFormat(&out, "| ");

    for (int i = 0; i < 16; i++) {
      int idx = p + i;
      if (idx < (int)s.size()) {
        uint8_t c = s[idx];
        if (c >= 32 && c < 127) {
          AppendFormat(&out, "{}", (char)c);
        } else {
          AppendFormat(&out, ".");
        }
      } else {
        AppendFormat(&out, " ");
      }
    }

    AppendFormat(&out, "\n");
  }

  return out;
}

static std::string DumpStringDiff(std::string_view s1,
                                  std::string_view s2) {
  std::string out = std::format("{} bytes vs {} bytes\n",
                                (int)s1.size(), (int)s2.size());
# define ANSI_LEFT  ANSI_FG(210, 128, 128)
# define ANSI_RIGHT ANSI_FG(210, 160, 112)

  bool equal_prefix = true;

  auto Equal16 = [s1, s2](int p) {
      for (int i = 0; i < 16; i++) {
        const size_t idx = p + i;
        if (idx >= s1.size() || idx >= s2.size()) return false;
        if (s1[idx] != s2[idx]) return false;
      }
      return true;
    };

  for (int p = 0; p < (int)std::max(s1.size(), s2.size()); p += 16) {
    if (equal_prefix && Equal16(p)) {
      continue;
    } else if (equal_prefix) {
      if (p > 0) {
        AppendFormat(&out,
            AGREY("...") " " ABLUE("{} equal bytes") " " AGREY("...") "\n",
            p);
      }
      equal_prefix = false;
    }

    // Print line, first hex, then ascii
    for (int i = 0; i < 16; i++) {
      const size_t idx = p + i;
      const int c1 = idx < s1.size() ? (uint8_t)s1[idx] : -1;
      const int c2 = idx < s2.size() ? (uint8_t)s2[idx] : -1;
      if (c1 == c2) {
        if (c1 >= 0) {
          AppendFormat(&out, AGREY("{:02x}=="), (uint8_t)c1);
        } else {
          AppendFormat(&out, AGREY("::::"));
        }
      } else {
        #define L
        AppendFormat(&out, ANSI_LEFT);
        if (c1 >= 0) {
          AppendFormat(&out, "{:02x}", (uint8_t)c1);
        } else {
          AppendFormat(&out, "__");
        }

        AppendFormat(&out, ANSI_RIGHT);
        if (c2 >= 0) {
          AppendFormat(&out, "{:02x}", (uint8_t)c2);
        } else {
          AppendFormat(&out, "__");
        }
      }
    }

    #if 0
    AppendFormat(&out, "| ");

    for (int i = 0; i < 16; i++) {
      int idx = p + i;
      if (idx < (int)s.size()) {
        uint8_t c = s[idx];
        if (c >= 32 && c < 127) {
          AppendFormat(&out, "{}", (char)c);
        } else {
          AppendFormat(&out, ".");
        }
      } else {
        AppendFormat(&out, " ");
      }
    }
    #endif

    AppendFormat(&out, ANSI_RESET "\n");
  }

  return out;
}


static std::string DumpVector(const std::vector<uint8_t> &v) {
  return DumpString(std::string_view{(const char *)v.data(), v.size()});
}

static std::string DumpVectorDiff(const std::vector<uint8_t> &v1,
                                  const std::vector<uint8_t> &v2) {
  return DumpStringDiff(std::string_view{(const char *)v1.data(), v1.size()},
                        std::string_view{(const char *)v2.data(), v2.size()});
}

static void TestOneRoundTrip(const std::string &s) {
  std::string enc = StreamZipString(s, 7);
  std::string dec = StreamUnzipString(enc);
  if (dec != s) {
    Print("{}\n", DumpStringDiff(s, dec));

    Print("Input " AWHITE("{}") " bytes, encoded " AYELLOW("{}")
          ", decoded " APURPLE("{}") "\n",
          (int)s.size(), (int)enc.size(), (int)dec.size());

    LOG(FATAL) << "Diffs";
    LOG(FATAL) << "Round trip failed for: " << s << "\n"
      "Which encoded to:\n" << DumpString(enc) <<
      "And then decoded to:\n" << DumpString(dec);
  }
}

static void TestOneRoundTrip(const std::vector<uint8_t> &v) {
  std::vector<uint8_t> enc = StreamZipVector(v, 7);
  std::vector<uint8_t> dec_raw = ZIP::UnzipPtr(enc.data(), enc.size());
  std::vector<uint8_t> dec = StreamUnzipVector(enc);
  if (dec_raw != v) {
    if (dec_raw == dec) {
      Print("Streamed and raw decompression match!\n");
    }
    LOG(FATAL) << "'Raw' decompression didn't work!\n";
  }

  if (dec != v) {

    Print("{}\n", DumpVectorDiff(v, dec));
    LOG(FATAL) << "Diffs.\n";

    LOG(FATAL) << "Round trip failed for: " << DumpVector(v) << "\n"
      "Which encoded to:\n" << DumpVector(enc) <<
      "And then decoded to:\n" << DumpVector(dec);
  }
}

static void TestRoundTripRandom() {
  Periodically status_per(0.25);
  Timer timer;

  static constexpr int NUM_THREADS = 8;

  static constexpr int NUM_ROUNDS = 8192;
  ParallelComp(
      NUM_ROUNDS,
      [&](int i) {
        ArcFour rc(std::format("zip_test.{}", i));
        int size = 1 + RandTo(&rc, 131072 * 4);

        std::vector<uint8_t> v;
        v.reserve(size);

        switch (rc.Byte() & 3) {
        default:
        case 0:
          // Uniformly random.
          for (int x = 0; x < size; x++) {
            v.push_back(rc.Byte());
          }
          break;
        case 1: {
          // Runs of random length.
          uint8_t b = rc.Byte();
          while ((int)v.size() < size) {
            uint8_t x = rc.Byte();
            if ((x & 0xf) == 0) {
              b = rc.Byte();
            } else {
              v.push_back(b);
            }
          }
          break;
        }
        case 2: {
          v.push_back(rc.Byte());

          // Alternating a substring of the existing buffer,
          // then a new random byte.
          while ((int)v.size() < size) {
            int pos = RandTo(&rc, v.size());
            int len = std::min(size - v.size(),
                               RandTo(&rc, v.size() - pos));
            for (int i = 0; i < len; i++) {
              v.push_back(v[pos + i]);
            }
            v.push_back(rc.Byte());
          }

          break;
        }
        }

        TestOneRoundTrip(v);
        if (status_per.ShouldRun()) {
          Print(ANSI_UP "{}\n",
                ANSI::ProgressBar(i, NUM_ROUNDS,
                                  "Random vector round-trips",
                                  timer.Seconds()));
        }
      },
      NUM_THREADS);
}

static bool RoundTripOK(const std::vector<uint8_t> &v) {
  std::vector<uint8_t> enc = StreamZipVector(v, 7);
  std::vector<uint8_t> dec_raw = ZIP::UnzipPtr(enc.data(), enc.size());
  return dec_raw == v;
}

static void ShrinkExample(std::vector<uint8_t> v) {
  Print("Shrinking example of size {}.\n", (int)v.size());
  Periodically status_per(1.0);
  Periodically save_per(60.0);
  bool dirty = true;
  auto Save = [&dirty, &v]() {
      if (dirty) {
        const std::string filename = "counterexample";
        Util::WriteFileBytes(filename, v);
        Print("Wrote " AGREEN("{}") "\n", filename);
        dirty = false;
      }
    };

  int shrunk = 0;
  // First, binary search, trimming the tail.
  size_t lb = 0;
  while (lb < v.size()) {
    std::vector<uint8_t> cpy = v;
    size_t m = (lb + v.size()) >> 1;
    cpy.resize(m);
    if (RoundTripOK(cpy)) {
      lb = m + 1;
    } else {
      v = std::move(cpy);
      dirty = true;
      shrunk++;
    }
    if (status_per.ShouldRun()) {
      Print("shrunk {}. lb {}, size {}\n", shrunk, (int)lb, (int)v.size());
    }
  }
  Print("Binary search to size %d.\n", (int)v.size());
  Save();

  int pos = 0;
  int printified = 0;
  for (;;) {
    std::vector<uint8_t> cpy = v;

    pos %= cpy.size();

    if (cpy[pos] < 33 || cpy[pos] > 126) {
      uint8_t c = 33 + (cpy[pos] % (126 - 33));
      cpy[pos] = c;
      if (!RoundTripOK(cpy)) {
        v[pos] = c;
        dirty = true;
        printified++;
      }
    }

    // Try removing a byte.
    cpy.erase(cpy.begin() + pos);
    if (!RoundTripOK(cpy)) {
      v = std::move(cpy);
      dirty = true;
      shrunk++;
    }
    pos++;

    if (status_per.ShouldRun()) {
      Print("Current size {}. Shrunk {}. Printified {}.\n",
            (int)v.size(), shrunk, printified);
    }
    if (save_per.ShouldRun()) Save();
  }
}

[[maybe_unused]]
static void FindCounterexample() {
  ArcFour rc("zip_test");

  static constexpr int NUM_ROUNDS = 4096;
  for (int i = 0; i < NUM_ROUNDS; i++) {
    int size = 1 + RandTo(&rc, 131072 * 2);
    // int size = 128;
    std::vector<uint8_t> v;
    v.reserve(size);
    for (int x = 0; x < size; x++) v.push_back(rc.Byte());

    if (!RoundTripOK(v)) {
      Print("Found counterexample with {} bytes.\n",
            (int)v.size());
      ShrinkExample(std::move(v));
      return;
    }
  }
}

static void TestRoundTripFixed() {
  // TODO: Generate random test vectors (making sure to have some that
  // are compressible) and test that s == decompress(compress(s)).

  // TestOneRoundTrip("");

  TestOneRoundTrip("hi");

  TestOneRoundTrip(
      "aaaaaaaaaaaaaaaaaaaaaaaaaaaa"
      "123456789 3.141592653589\n"
      "aaaaaaaaaaaaaa"
      "a aardvark. a albatros. a appalacian.\n"
      "0000000001111111112222222222333333333\n"
      "2 4 8 16 32 64 128 256 512 1024 2048 4096 8192 16384\n");

  Print("Fixed tests " AGREEN("OK") "\n");
}

static void TestRegression1() {
  std::string s(32769, 'x');
  TestOneRoundTrip(s);
}

static void TestRegression2() {
  std::vector<uint8_t> ctr = Util::ReadFileBytes("counterexample");
  if (ctr.empty()) {
    Print("Note: Missing the file 'counterexample'!\n");
    return;
  }
  std::vector<uint8_t> enc_raw = ZIP::ZipPtr(ctr.data(), ctr.size());
  std::vector<uint8_t> enc = StreamZipPtr(ctr.data(), ctr.size());
  if (enc_raw != enc) {
    Print("Encoded differ!!\n");
    Print("{}\n", DumpVectorDiff(enc_raw, enc));
  }

  std::vector<uint8_t> dec_raw = ZIP::UnzipPtr(enc_raw.data(),
                                               enc_raw.size());
  std::vector<uint8_t> dec = ZIP::UnzipPtr(enc.data(),
                                           enc.size());
  CHECK(dec_raw == ctr);
  CHECK(dec == ctr);
  Print("Regression 2 " AGREEN("OK") "\n");
}

static void TestLong1() {
  std::string s(33333, 'x');
  for (int i = 0; i < (int)s.size(); i = i + (i >> 2) + 1) {
    s[i] = 'O';
  }
  TestOneRoundTrip(s);
  printf("Long 1 " AGREEN("OK") "\n");
}

static void TestLong2() {
  std::vector<uint8_t> s(131072 * 16, '-');
  for (int i = 0; i < (int)s.size(); i++) {
    s[i] = 'a' + (i % 26);
  }
  TestOneRoundTrip(s);

  Print("Long 2 " AGREEN("OK") "\n");
}

static void TestRegression3() {
  ArcFour rc("reg3");
  Periodically status_per(0.25);
  Timer timer;

  Print("Regression 3:\n");
  static constexpr int SIZE = 1 << 16;
  for (int64_t s = 1; s < SIZE; s += 97) {

    std::vector<uint8_t> compressible;
    for (int i = 0; i < SIZE; i++)
      compressible.push_back(RandTo(&rc, 25) + 'a');

    std::vector<uint8_t> enc = ZIP::ZipVector(compressible, 9);

    std::unique_ptr<ZIP::DecodeBuffer> db(ZIP::DecodeBuffer::Create());

    std::vector<uint8_t> dec;
    dec.reserve(compressible.size());

    uint8_t *data = enc.data();
    int64_t size_left = enc.size();
    while (size_left > 0) {
      int64_t chunk = std::min(size_left, s);
      db->InsertPtr(data, chunk);
      size_left -= chunk;
      data += chunk;

      while (db->OutputSize() > 0) {
        for (uint8_t b : db->GetOutputVector()) {
          dec.push_back(b);
        }
      }
    }

    CHECK(dec == compressible) << s;
    if (status_per.ShouldRun()) {
      Print(ANSI_UP "{}\n",
            ANSI::ProgressBar(s, SIZE, "Regression 3",
                              timer.Seconds()));
    }
  }

  Print("Regression 3 " AGREEN("OK") "\n");
}

static void TestZlib() {
  for (const std::string s : {
      "lorem ipsum dolor sit amet",
      "zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzza",
      "15:05:42 15:05:43 15:05:44 15:05:45 15:05:46 15:05:47",
      "",
      "a",
      ("\xFF\x01\xFF" "1234567891234566789"),
    }) {
    Print("[{}]\n", s);
    std::string enc = ZIP::ZlibString(s);
    std::string dec = ZIP::UnZlibString(enc);
    CHECK(s == dec) << s;
  }
  Print("zlib round trip " AGREEN("OK") "\n");
}

static void TestPNGRGBA() {
  ImageRGBA img(16, 16);
  img.Clear32(0xFF3355CC);
  img.BlendFilledCircle32(3, 4, 4, 0x33998aCC);
  img.BlendPixel32(2, 7, 0xFFFF22FF);
  img.SetPixel32(15, 0, 0x00000000);
  CHECK(img == img);

  std::vector<uint8_t> png_bytes =
    ZIP::EncodeAsPNG(img.Width(), img.Height(), img.ToBuffer8());

  std::unique_ptr<ImageRGBA> img2(
      ImageRGBA::LoadFromMemory(png_bytes));
  CHECK(img2.get() != nullptr);

  CHECK(img == *img2);
}

static void TestPNGRGB() {
  ImageRGBA img_rgba(16, 16);
  img_rgba.Clear32(0xFF3355CC);
  img_rgba.BlendFilledCircle32(3, 4, 4, 0x33998aCC);
  img_rgba.BlendPixel32(2, 7, 0xFFFF22FF);
  img_rgba.SetPixel32(15, 0, 0x00000000);
  ImageRGB img = img_rgba.CompositeOntoMatte(0x440000FF);
  CHECK(img == img);

  std::vector<uint8_t> png_bytes =
    ZIP::RGBEncodeAsPNG(img.Width(), img.Height(), img.ToBuffer8());

  std::unique_ptr<ImageRGBA> img2_rgba(
      ImageRGBA::LoadFromMemory(png_bytes));
  CHECK(img2_rgba.get() != nullptr);

  // Alpha channel should all be FF.
  for (int y = 0; y < img2_rgba->Height(); y++) {
    for (int x = 0; x < img2_rgba->Height(); x++) {
      CHECK((img2_rgba->GetPixel32(x, y) & 0xFF) == 0xFF);
    }
  }
  ImageRGB img2 = img2_rgba->IgnoreAlpha();

  CHECK(img == img2);
}

static std::vector<uint8_t> StringVec(std::string_view s) {
  std::vector<uint8_t> v(s.size());
  if (!s.empty()) {
    // Need to avoid memcpy if data is actually nullptr.
    memcpy(v.data(), s.data(), s.size());
  }
  return v;
}

static void TestCCZ() {
  for (std::string_view s : {
      ("215E;VULGAR FRACTION SEVEN EIGHTHS;No;0;ON;"
       "<fraction> 0037 2044 0038;;;7/8;N;FRACTION SEVEN EIGHTHS;;;;"),
      "consectetur adipiscing elit, sed do eiusmod tempor incididunt",
      "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee0",
      "11:12:02 11:12:03 11:12:04 11:12:05 11:12:06 11:12:08",
      "",
      " ",
      ("\xFF\x01\xFF" "1234567891234566789" "\xFF"),
    }) {
    std::vector<uint8_t> v = StringVec(s);
    std::vector<uint8_t> enc = ZIP::CCZ(v);

    // encoded with leading bytes
    std::vector<uint8_t> padenc = {3, 2, 1};
    ZIP::AppendCCZ(&padenc, s, 9);
    CHECK(padenc.size() > 3);

    std::vector<uint8_t> dec = ZIP::UnCCZ(enc);
    CHECK(v == dec) << s;
    std::string decs = ZIP::UnCCZString(enc);
    CHECK(decs.size() == dec.size());

    for (size_t i = 0; i < dec.size(); i++) {
      // Account for signed characters
      const uint8_t c1 = decs[i];
      const uint8_t c2 = dec[i];
      CHECK(c1 == c2) << std::format("On \"{}\":\n"
                                     "Offset {}, {:02x} vs {:02x}",
                                     s,
                                     i, decs[i], dec[i]);
    }

    std::vector<uint8_t> pdec = ZIP::UnCCZ(std::span<const uint8_t>(padenc).
                                           subspan(3));
    CHECK(pdec == v) << s;
  }
  Print("ccz round trip " AGREEN("OK") "\n");
}


int main(int argc, char **argv) {
  ANSI::Init();

  TestZlib();
  TestRegression1();
  TestLong1();
  TestLong2();
  TestRoundTripFixed();
  TestRegression2();
  TestRegression3();
  // FindCounterexample();
  TestRoundTripRandom();

  TestPNGRGBA();
  TestPNGRGB();
  TestCCZ();

  Print("OK\n");
  return 0;
}
