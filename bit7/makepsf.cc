// Generate a PC Screen Font (PSF) file from a bit7 config.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ansi.h"
#include "base/logging.h"
#include "base/print.h"
#include "font-image.h"
#include "image.h"
#include "map-util.h"
#include "packet-writer.h"
#include "utf8.h"
#include "util.h"

using namespace std;
using uint8 = uint8_t;
using uint32 = uint32_t;
using uint64 = uint64_t;

using Glyph = FontImage::Glyph;

template<class C, class K>
static bool ContainsKey(const C &c, const K &k) {
  return c.find(k) != c.end();
}

static Config ParseAndCheckConfig(std::string_view cfg_file) {
  Config config = Config::ParseConfig(cfg_file);
  CHECK(!config.pngfile.empty()) << "Required config line: pngfile";
  CHECK(!config.family_name.empty()) << "Required config line: family-name";

  CHECK(config.charbox_width > 0) << "Config line charbox-width must be >0";
  CHECK(config.charbox_height > 0) << "Config line charbox-height must be >0";

  CHECK(config.descent >= 0) << "Config line descent must be >= 0";

  CHECK(config.chars_across > 0);
  CHECK(config.chars_down > 0);

  if (config.ribbi != Config::RIBBI::REGULAR) {
    const string &fam = config.family_name;
    CHECK(!Util::EndsWith(fam, " Bold") &&
          !Util::EndsWith(fam, " Italic")) <<
      "Family name '" << fam << "' ends with Bold or Italic, but "
      "ribbi is not REGULAR. It should be just the base (family) "
      "name.";
  }

  return config;
}

// The 256 (or fewer) glyphs encoded in the font, in the order that
// they should appear. They are given by their unicode codepoints.
static std::vector<uint32_t> GlyphCodepoints() {
  std::vector<uint32_t> glyphs;

  // NUL unmapped, so make it the <?> glyph
  glyphs.push_back(0xFFFD);

  // CP-437 from 0x01-0x1F
  for (uint32_t cp : {
      0x263A, 0x263B, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022, 0x25D8,
      0x25CB, 0x25D9, 0x2642, 0x2640, 0x266A, 0x266B, 0x263C, 0x25BA,
      0x25C4, 0x2195, 0x203C, 0x00B6, 0x00A7, 0x25AC, 0x21A8, 0x2191,
      0x2193, 0x2192, 0x2190, 0x221F, 0x2194, 0x25B2, 0x25BC }) {
    glyphs.push_back(cp);
  }

  // Printable ASCII.
  for (int a = 0x20; a <= 0x7E; a++) {
    glyphs.push_back(a);
  }

  CHECK(glyphs[' '] == ' ') << "Linux wants this to be the space "
    "glyph.";

  // "DEL" house
  glyphs.push_back(0x2302);

  for (uint32_t cp : {
      0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,
      0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
      0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,
      0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
      0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
      0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
      0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
      0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
      0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
      0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
      0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
      0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
      0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4,
      0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
      0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,
      0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, }) {
    glyphs.push_back(cp);
  }

  // 255 = nbsp in CP-437; might as well put something here.
  glyphs.push_back(0x1F4A9);

  return glyphs;
}

// Mapping from unicode codepoints to glyph. This is primarily
// just the source codepoints for the glyphs, but we also support
// synonyms (like non-breaking space can just be mapped to space).
static std::vector<std::pair<uint32_t, uint8_t>> MakeUnicodeMap(
    const std::vector<uint32_t> glyph_codepoints) {
  CHECK(glyph_codepoints.size() <= 256);

  std::unordered_map<uint32_t, uint8_t> glyph;
  for (int i = 0; i < glyph_codepoints.size(); i++) {
    glyph[glyph_codepoints[i]] = i;
  }

  // Reuse the 'to' codepoint's glyph for the 'from' one.
  // 'to' must be mapped, and 'from' unmapped.
  auto Homoglyph = [&glyph](uint32_t from, uint32_t to) {
      if (!glyph.contains(from)) {
        auto it = glyph.find(to);
        if (it != glyph.end()) {
          glyph[from] = it->second;
        }
      }
    };

  // TODO: Many more homoglyphs.
  Homoglyph(0x00A0, ' ');

  return MapToSortedVec(glyph);
}

static void MakePSF(std::string_view config_file,
                    std::string_view psf_file) {
  const Config config = ParseAndCheckConfig(config_file);

  FontImage font_image(config);
  auto &unicode = font_image.unicode_to_glyph;

  std::vector<uint32_t> glyphs = GlyphCodepoints();
  CHECK(glyphs.size() == 256) << "Linux requires exactly 256 or 512.";
  std::vector<std::pair<uint32_t, uint8_t>> unicode_map =
    MakeUnicodeMap(glyphs);

  const int width = config.charbox_width - config.spacing;
  const int height = config.charbox_height;
  const int bytes_per_row = (width + 7) / 8;
  const int charsize = height * bytes_per_row;

  PacketWriter pw;
  // PSF2 file magic
  pw.Bytes({0x72, 0xb5, 0x4a, 0x86});
  // Version
  pw.W32LE(0x00000000);
  // Header size
  pw.W32LE(32);
  // Flags (PSF2_HAS_UNICODE_TABLE)
  pw.W32LE(0x00000001);
  pw.W32LE(glyphs.size());
  pw.W32LE(charsize);
  pw.W32LE(height);
  pw.W32LE(width);
  CHECK(pw.size() == 32);

  // Bitmap data: height rows of ceil(width / 8) bytes per glyph,
  // MSB-first within each byte.
  int missing_glyphs = 0;
  for (uint32_t cp : glyphs) {
    const Glyph *glyph = nullptr;
    auto it = unicode.find(cp);
    if (it != unicode.end()) {
      CHECK(it->second >= 0 && it->second < (int)font_image.glyphs.size());
      glyph = &font_image.glyphs[it->second];
    } else if (cp != ' ') {
      missing_glyphs++;
    }

    for (int y = 0; y < height; y++) {
      for (int b = 0; b < bytes_per_row; b++) {
        uint8_t byte = 0;
        if (glyph != nullptr) {
          for (int bit = 0; bit < 8; bit++) {
            const int x = b * 8 + bit;
            if (x < width && glyph->pic.GetPixel(x, y) != 0) {
              byte |= (uint8_t)(1 << (7 - bit));
            }
          }
        }
        pw.Byte(byte);
      }
    }
  }
  CHECK(pw.size() == 32 + glyphs.size() * (size_t)charsize);

  if (missing_glyphs > 0) {
    Print("Warning: {} of {} glyphs were missing in the font.\n",
          missing_glyphs, glyphs.size());
  }

  // Unicode table: for each glyph in order, UTF-8 encoded codepoints
  // terminated by 0xFF (PSF2_SEPARATOR).
  std::vector<std::vector<uint32_t>> table(glyphs.size());
  for (size_t i = 0; i < glyphs.size(); i++) {
    table[i].push_back(glyphs[i]);
  }
  for (const auto &[cp, idx] : unicode_map) {
    CHECK(idx < table.size());
    if (cp != glyphs[idx]) {
      table[idx].push_back(cp);
    }
  }

  for (const std::vector<uint32_t> &cps : table) {
    for (uint32_t cp : cps) {
      std::string enc = UTF8::Encode(cp);
      CHECK(!enc.empty()) << "Invalid codepoint: " << cp;
      pw.Bytes(enc);
    }
    pw.Byte(0xFF);
  }

  Util::WriteFileBytes(psf_file, pw.View());
  Print("Wrote {}\n", psf_file);
}

int main(int argc, char **argv) {
  ANSI::Init();
  CHECK(argc == 3) << "Usage: ./makepsf.exe config.cfg out.psf\n";

  MakePSF(argv[1], argv[2]);

  return 0;
}
