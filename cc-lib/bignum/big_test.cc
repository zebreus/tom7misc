
#include "bignum/big.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <format>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#ifndef BIG_USE_GMP
#include "bignum/bign.h"
#endif

#include "ansi.h"
#include "arcfour.h"
#include "base/do-not-optimize.h"
#include "base/logging.h"
#include "base/stringprintf.h"
#include "periodically.h"
#include "randutil.h"
#include "status-bar.h"
#include "timer.h"
#include "base/print.h"

using int64 = int64_t;
using namespace std;

static constexpr bool RUN_BENCHMARKS = false;

static constexpr bool VERBOSE = false;

#define CHECK_SEQ(a, b) do {                                            \
    auto aa = (a);                                                      \
    auto bb = (b);                                                      \
    CHECK(aa == bb) << "Expected equal strings:\n" << #a << "\n" << #b  \
                    << "\nValues:\n" << aa << "\n" << bb << "\n";       \
  } while (false)

#define CHECK_IEQ(a, b) do {                                            \
    BigInt aa = BigInt(a);                                              \
    BigInt bb = BigInt(b);                                              \
    CHECK(BigInt::Eq(aa, bb)) << "Expected equal BigInts:\n" <<         \
      #a << "\n" << #b << "\nWhich had values:\n" <<                    \
      aa.ToString() << "\n" << bb.ToString() << "\n";                   \
  } while (false)

#define CHECK_REQ(a, b) do {                                            \
    BigRat aa = (a);                                                    \
    BigRat bb = (b);                                                    \
    CHECK(BigRat::Eq(aa, bb)) << "Expected equal BigRats:\n" <<         \
      #a << "\n" << #b << "\nWhich had values:\n" <<                    \
      aa.ToString() << "\n" << bb.ToString() << "\n";                   \
  } while (false)

static void TestToString() {
  for (int i = -100000; i < 100000; i++) {
    BigInt bi(i);
    string s = bi.ToString();
    CHECK(!s.empty());
    CHECK_IEQ(BigInt(s), bi);
    // We do some resizing tricks in the GMP version, which
    // can inadvertently leave nul bytes.
    for (char c : s) CHECK(c != 0) << i;
  }

  std::string max_neg =
    BigInt(std::numeric_limits<int64_t>::lowest()).ToString();
  if (VERBOSE) {
    Print(stderr, "%s\n", max_neg.c_str());
  }

  CHECK_SEQ(max_neg, "-9223372036854775808");
}

static void TestSign() {
  CHECK(BigInt::Sign(BigInt(-3)) == -1);
  CHECK(BigInt::Sign(BigInt(0)) == 0);
  CHECK(BigInt::Sign(BigInt("19823749283749817")) == 1);
  CHECK(BigInt::Sign(BigInt("-999999999999999999999")) == -1);

  CHECK(BigInt::Sign(BigInt(std::numeric_limits<int64_t>::lowest())) == -1);
}

static void CopyAndAssign() {
  BigInt a{1234};
  BigInt b{5678};
  BigInt c = a;
  a = b;
  CHECK(BigInt::Eq(a, b));
  CHECK(!BigInt::Eq(a, c));
  {
    BigInt z{8888};
    a = z;
  }
  CHECK(a.ToInt() == 8888);

  string s = "19023784902837490187239087619087234981723094871902"
    "38741908273498172390487129038471902837409182734908172309487"
    "98767676767676738347482712341";
  BigInt big(s);
  CHECK(big.ToString() == s);
  big = a;
  CHECK(big.ToInt() == 8888);
  CHECK(big.ToU64() == 8888u);


  BigInt d{7777};
  BigInt e{8888};
  d = std::move(e);
  CHECK(d.ToString() == "8888");
  e = BigInt::Plus(d, BigInt{1});
  CHECK(e.ToString() == "8889");
  BigInt f(std::move(e));
  CHECK(f.ToString() == "8889");
}

static void TestToU64() {

  {
    auto uo = BigInt(0).ToU64();
    CHECK(uo.has_value() && uo.value() == 0);
  }

  CHECK(!BigInt(-1).ToU64().has_value());

  {
    auto uo =
      BigInt::Minus(
          BigInt::LeftShift(BigInt(1), 64),
          BigInt{1}).ToU64();
    CHECK(uo.has_value() && uo.value() == (uint64_t)-1);
  }

  {
    BigInt bi = BigInt(std::numeric_limits<int64_t>::lowest());
    CHECK(!bi.ToU64().has_value());
  }
}

static void TestFromU64() {
  BigInt b = BigInt::FromU64(0xDEADBEEF'CAFED00D);
  CHECK(b.ToString() == "16045690984503103501") << b.ToString();
}

static void TestFromBigEndianBytes() {
  std::vector<uint8_t> bytes = {
    0xDE, 0xAD, 0xBE, 0xEF, 0xCA, 0xFE, 0xD0, 0x0D,
  };
  BigInt b = BigInt::FromBigEndianBytes(bytes);
  CHECK(b.ToString() == "16045690984503103501") << b.ToString();
}

static void BigEndianBytesRoundTrip() {
  uint64_t crap = 0x12345678CAFED00D;
  auto RoundTrip = [&crap](const BigInt &a, int extra_space) {
      std::vector<uint8_t> buf(BigInt::NumBytes(a) + extra_space);
      // Start with junk in there.
      for (uint8_t &b : buf) {
        b = (uint8_t)crap;
        crap ^= std::rotl<uint64_t>(crap, 17);
        crap++;
      }

      CHECK(BigInt::ToBigEndianBytes(a, std::span<uint8_t>(buf)));
      BigInt c = BigInt::FromBigEndianBytes(buf);
      CHECK(BigInt::Eq(a, c)) << a.ToString() <<
        "\nbecame\n" << c.ToString();
    };

  RoundTrip(BigInt(0), 0);
  RoundTrip(BigInt(0), 1);
  RoundTrip(BigInt(0), 2);
  RoundTrip(BigInt(0), 17);

  BigInt a{1};
  for (int i = 0; i < 1371; i++) {
    RoundTrip(a, i % 3);
    a = BigInt::LeftShift(std::move(a), 1);
    if (crap & 1) a = BigInt::BitwiseOr(std::move(a), BigInt{1});
  }

  std::vector<uint8_t> fails(6);
  CHECK(!BigInt::ToBigEndianBytes(BigInt(-1), std::span<uint8_t>(fails)));
  CHECK(!BigInt::ToBigEndianBytes(BigInt(int64_t{0xCAFED000000000D}),
                                  std::span<uint8_t>(fails)));
}

static void TestHex() {
  CHECK_SEQ(BigInt::FromHex("AC0FFEE0000000000D00D7").ToString(),
            "208010778084855049450488023");
  CHECK_SEQ(BigInt::FromHex("AC0FFEE000000000D00D7").ToString(),
            "13000673630303440591454423");
  CHECK(BigInt::Eq(BigInt::FromHex("0"), BigInt(0)));
  CHECK(BigInt::Eq(BigInt::FromHex("0"), BigInt(0)));
  CHECK(BigInt::Eq(BigInt::FromHex(""), BigInt(0)));
  CHECK(BigInt::Eq(BigInt::FromHex("1"), BigInt(1)));
  CHECK(BigInt::Eq(BigInt::FromHex("F"), BigInt(15)));
  CHECK(BigInt::Eq(BigInt::FromHex("FF"), BigInt(255)));
  CHECK(BigInt::Eq(BigInt::FromHex("FFF"), BigInt(4095)));
}

static void HashCode() {
  BigInt a{1234};
  BigInt b{5678};
  // Technically this can be anything, but it would probably be a bug if
  // small integers don't get different values.
  CHECK(BigInt::HashCode(a) != BigInt::HashCode(b));
  CHECK(BigInt::HashCode(a) == BigInt::HashCode(a));

  string s = "19023784902837490187239087619087234981723094871902387"
    "41908273498172390487129038471902837409182734908172309487987676"
    "76767676738347482712341";
  BigInt big(s);
  CHECK(BigInt::HashCode(a) != BigInt::HashCode(big));
  CHECK(BigInt::HashCode(big) == BigInt::HashCode(big));
}

static void TestRatString() {
  {
    BigRat a("123");
    CHECK_SEQ(a.ToString(), "123");
  }

  {
    BigRat b("-4");
    CHECK_SEQ(b.ToString(), "-4");
  }

  {
    BigRat c("41/17");
    CHECK_SEQ(c.ToString(), "41/17");
  }

  {
    BigRat d("-41/17");
    CHECK_SEQ(d.ToString(), "-41/17");
  }
}

static void TestRatFromDecimal() {
  {
    BigRat a = BigRat::FromDecimal("1.0");
    CHECK(BigRat::Eq(a, BigRat(1, 1)));
  }

  {
    BigRat a = BigRat::FromDecimal("0.5");
    CHECK(BigRat::Eq(a, BigRat(1, 2)));
  }

  {
    BigRat a = BigRat::FromDecimal("2.5");
    CHECK(BigRat::Eq(a, BigRat(5, 2)));
  }

  {
    BigRat a = BigRat::FromDecimal("-2.5");
    CHECK(BigRat::Eq(a, BigRat(-5, 2)));
  }

  {
    BigRat a = BigRat::FromDecimal("-0");
    CHECK(BigRat::Eq(a, BigRat(0, 1)));
  }
}

static void TestRatFromDouble() {
  // XXX test this more!
  {
    BigRat z = BigRat::FromDouble(0.0);
    std::string s = z.ToString();
    CHECK(s == "0") << s;
  }

  {
    BigRat one_half = BigRat::FromDouble(0.5);
    std::string s = one_half.ToString();
    CHECK(s == "1/2") << s;
  }

  {
    double ud = 0.4999999999999431;
    CHECK(ud < 0.5);
    BigRat u = BigRat::FromDouble(ud);
    Print("%s\n", u.ToString());
    CHECK(BigRat::Less(u, BigRat(1, 2))) << u.ToString();
  }

  {
    BigRat r = BigRat::FromDouble(65536);
    std::string s = r.ToString();
    CHECK(s == "65536") << s;
  }

  {
    BigRat r = BigRat::FromDouble(65537);
    std::string s = r.ToString();
    CHECK(s == "65537") << s;
  }

  {
    BigRat r = BigRat::FromDouble(-65535);
    std::string s = r.ToString();
    CHECK(s == "-65535") << s;
  }

  {
    BigRat r = BigRat::FromDouble(1.0 / -65536.0);
    std::string s = r.ToString();
    CHECK(s == "-1/65536") << s;
  }

  BigRat huge = BigRat::FromDouble(1.0e300);
  CHECK(BigRat::Greater(huge, BigRat(0)));
  BigRat almost_huge = BigRat::FromDouble(1.0e299);
  CHECK(BigRat::Greater(huge, almost_huge));

  // Note: This number is not exactly representable as a double
  // (not just 1/3, but 0.3333333). GMP gives slightly different
  // approximation, which I think is more correct.
  BigRat thirdish = BigRat::FromDouble(0.3333333);
  double t = thirdish.ToDouble();
  CHECK(std::abs(t - 0.3333333) < 0.0000001) << thirdish.ToString();

  {
    // Subnormals.
    const double d_min = std::numeric_limits<double>::denorm_min();
    CHECK(d_min > 0.0);
    const BigRat correct_r(BigInt(1), BigInt::Pow(BigInt(2), 1074));
    const BigRat r = BigRat::FromDouble(d_min);
    CHECK(BigRat::Eq(r, correct_r));
  }

  Print("Rat FromDouble: OK\n");
}

static void TestRatToDouble() {
  {
    BigRat one_half(1, 2);
    double h = one_half.ToDouble();
    CHECK(std::abs(h - 0.5) < 1e-30) << h;
    Print("OK: {:.17g}\n", h);
  }

  {
    BigRat about_one_half(BigInt("100000000001"),
                          BigInt("200000000000"));
    double expected = 100000000001.0 / 200000000000.0;
    double actual = about_one_half.ToDouble();
    CHECK(std::abs(actual - expected) < 1e-10) <<
      std::format("Expected: {:.17g}\n"
                   "Actual: {:.17g}\n", expected, actual);
  }

  {
    BigRat about_one_half(
        BigInt("10000000000000000000000000000000000000000001"),
        BigInt("20000000000000000000000000000000000000000000"));
    CHECK(std::abs(about_one_half.ToDouble() - 0.5) < 1e-20);
  }
}

static void TestToDouble() {
  BigInt a{1234};
  BigInt b{-5678};

  CHECK((BigInt(0)).ToDouble() == 0.0);
  CHECK(a.ToDouble() == 1234.0);
  CHECK(b.ToDouble() == -5678.0);

  {
    BigInt big("7000000000000000000000000000"
               "000000000000000000000000000000000");
    double d = big.ToDouble();
    CHECK(d > 0.0);
    CHECK(std::isfinite(d));
    CHECK(d > 7e59 && d < 7e61) << std::format("{:.11g}\n", d);
  }

  {
    BigInt big("-7000000000000000000000000000"
               "000000000000000000000000000000000");
    double d = big.ToDouble();
    CHECK(d < 0.0);
    CHECK(std::isfinite(d));
    CHECK(d < -7e59 && d > -7e61) << std::format("{:.11g}\n", d);
  }

  // TODO: Test infinite cases
}

static void TestMod() {
  CHECK_IEQ(BigInt::Mod(BigInt{3}, BigInt{5}), BigInt{3});
  CHECK_IEQ(BigInt::Mod(BigInt{7}, BigInt{5}), BigInt{2});
  CHECK_IEQ(BigInt::Mod(BigInt{10}, BigInt{5}), BigInt{0});
  CHECK_IEQ(BigInt::Mod(BigInt{-1}, BigInt{5}), BigInt{4});
}

static void TestEq() {
  BigInt a{1234};
  BigInt b{5678};

  CHECK_IEQ(BigInt::Times(a, b), 7006652);
}

static void TestPow() {
  BigRat q(11,15);

  BigRat qqq = BigRat::Times(q, BigRat::Times(q, q));
  BigRat qcubed = BigRat::Pow(q, 3);
  CHECK(BigRat::Eq(qqq, qcubed)) <<
    std::format("{} vs {}", qqq.ToString(), qcubed.ToString());
}

// Sloooow
static BigInt ReferencePowMod(const BigInt &base, const BigInt &exp,
                              const BigInt &mod) {
  auto eo = exp.ToInt();
  CHECK(eo.has_value());
  const int64_t e = eo.value();
  BigInt res(1);

  for (int i = 0; i < e; i++) {
    res = BigInt::CMod(BigInt::Times(res, base), mod);
  }

  return res;
}

static void TestPowMod() {
  for (std::string_view aa : {"0", "1", "2", "131", "1751", "31337"}) {
    BigInt a(aa);
    for (std::string_view bb : {"0", "1", "2", "17", "1331", "101017"}) {
      BigInt b(bb);
      for (std::string_view mm : {"2", "3", "5", "8", "65537"}) {
        BigInt m(mm);

        BigInt r = BigInt::PowMod(a, b, m);
        BigInt rr = ReferencePowMod(a, b, m);
        CHECK_SEQ(r.ToString(), rr.ToString());
      }
    }
  }
}

// TODO: Test/document behavior on negative inputs
static void TestQuotRem() {
  BigInt a(37);
  BigInt b(5);

  const auto [q, r] = BigInt::QuotRem(a, b);
  CHECK(BigRat::Eq(q, BigInt(7)));
  CHECK(BigRat::Eq(r, BigInt(2)));
}

static void TestPrimeFactors() {
  Timer timer;
  Print("Prime factors..\n");
  auto FTOS = [](const std::vector<std::pair<BigInt, int>> &fs) {
      string s;
      for (const auto &[b, i] : fs) {
        AppendFormat(&s, "{}^{} ", b.ToString(), i);
      }
      return s;
    };

  BigInt bi31337(31337);
  {
    std::vector<std::pair<BigInt, int>> factors =
      BigInt::PrimeFactorization(bi31337);

    CHECK(factors.size() == 1);
    CHECK(factors[0].second == 1);
    CHECK(BigInt::Eq(factors[0].first, bi31337));
  }

  {
    BigInt x(31337 * 71);
    std::vector<std::pair<BigInt, int>> factors =
      BigInt::PrimeFactorization(x);

    CHECK(factors.size() == 2) << FTOS(factors);
    CHECK(BigInt::Eq(factors[0].first, BigInt(71)));
    CHECK(factors[0].second == 1) << factors[0].second;
    CHECK(BigInt::Eq(factors[1].first, bi31337));
    CHECK(factors[1].second == 1) << factors[0].second;
  }

  {
    BigInt bi31337sq(31337 * 31337);
    std::vector<std::pair<BigInt, int>> factors =
      BigInt::PrimeFactorization(bi31337sq);

    CHECK(factors.size() == 1) << FTOS(factors);
    CHECK(BigInt::Eq(factors[0].first, bi31337));
    CHECK(factors[0].second == 2) << factors[0].second;
  }

  {
    // Largest 64-bit prime.
    BigInt p("18446744073709551557");
    std::vector<std::pair<BigInt, int>> factors =
      BigInt::PrimeFactorization(p);

    CHECK(BigInt::IsProbablyPrime(p, 32));
    CHECK(BigInt::IsPrime(p));

    CHECK(factors.size() == 1) << FTOS(factors);
    CHECK(BigInt::Eq(factors[0].first, p)) << factors[0].first.ToString();
    CHECK(factors[0].second == 1) << factors[0].second;
  }

  {
    BigInt x("11682658198262752314377738154934272");
    std::vector<std::pair<BigInt, int>> factors =
      BigInt::PrimeFactorization(x);

    CHECK(factors.size() == 3) << FTOS(factors);
    CHECK(BigInt::Eq(factors[0].first, 2));
    CHECK(factors[0].second == 18);

    CHECK(BigInt::Eq(factors[1].first, 3));
    CHECK(factors[1].second == 1);

    CHECK(BigInt::Eq(factors[2].first,
                     BigInt("14855268094714803459647799371")));
    CHECK(factors[2].second == 1);
  }

  {
    BigInt x(1);
    // Must all be distinct and prime
    const array f = {
      2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 37, 41, 43, 47, 419,
      541, 547, 31337,
    };
    for (int factor : f) {
      x = BigInt::Times(x, BigInt(factor));
    }

    std::vector<std::pair<BigInt, int>> factors =
      BigInt::PrimeFactorization(x);

    CHECK(factors.size() == f.size());
    for (int i = 0; i < (int)f.size(); i++) {
      CHECK(factors[i].second == 1);
      CHECK(BigInt::IsPrime(factors[i].first));
      CHECK(BigInt::Eq(factors[i].first, BigInt(f[i])));
    }
  }

  CHECK(BigInt::IsProbablyPrime(BigInt("2847516444895613959067741"), 64));
  CHECK(BigInt::IsPrime(BigInt("2847516444895613959067741")));
  CHECK(!BigInt::IsProbablyPrime(
            BigInt("934765193746581762467777777777777777777777"), 64));
  CHECK(!BigInt::IsPrime(BigInt("934765193746581762467777777777777777777777")));
  CHECK(!BigInt::IsProbablyPrime(
            BigInt(
                "934765193746581762467777777777777777777777"
                "99999999999999999999999999"), 64));
  CHECK(!BigInt::IsPrime(BigInt(
                             "934765193746581762467777777777777777777777"
                             "99999999999999999999999999")));

  // This is 7907^8, bigger than 2^64 and only with factors in the
  // trial division list.
  CHECK(!BigInt::IsPrime(BigInt("15278964097073166593290816202401")));
  CHECK(!BigInt::IsProbablyPrime(
            BigInt("15278964097073166593290816202401"), 32));

  CHECK(BigInt::IsPrime(BigInt("351287497542881756276856991")));
  CHECK(BigInt::IsProbablyPrime(BigInt("351287497542881756276856991"), 64));
  CHECK(!BigInt::IsPrime(BigInt("351287497542881756276856997")));
  CHECK(!BigInt::IsProbablyPrime(BigInt("351287497542881756276856997"), 64));

  CHECK(BigInt::IsProbablyPrime(
            BigInt("36810898113683429059692379139738721323647376409491014157"), 64));

  CHECK(BigInt::IsProbablyPrime(
            BigInt("2871856218107427379960936944425882732846010327626613179095159878800893591143935691173601490558081638031076860171"), 64));


  CHECK(BigInt::IsProbablyPrime(
            BigInt("23778489029892836999435984213197969543147208"
                   "12182515510434297800338407156682609569285213"
                   "24829276602215887604926261909612695238233550"
                   "161061361"), 64));

  /*
    too hard for current implementation

    CHECK(BigInt::IsPrime(BigInt("36810898113683429059692379139738721323647376409491014157")));

    CHECK(BigInt::IsPrime(BigInt("2871856218107427379960936944425882732846010327626613179095159878800893591143935691173601490558081638031076860171")));

    CHECK(BigInt::IsPrime(BigInt("23778489029892836999435984213197969543147208"
                               "12182515510434297800338407156682609569285213"
                               "24829276602215887604926261909612695238233550"
                               "161061361")));
  */

  // Primorials
  {
    BigInt prim(1);
    for (uint64_t n = 2; n <= 128; n++) {
      if (!BigInt::IsPrime(BigInt(n)))
        continue;

      prim = BigInt::Times(prim, BigInt{n});

      std::vector<std::pair<BigInt, int>> factors =
        BigInt::PrimeFactorization(prim);

      BigInt product(1);
      for (const auto &[p, e] : factors) {
        CHECK(e == 1) << n;
        for (int r = 0; r < e; r++) {
          product = BigInt::Times(product, p);
        }
      }

      CHECK(BigInt::Eq(product, prim)) << n;
    }
  }

  Print("Prime factorization OK in {}.\n",
        ANSI::Time(timer.Seconds()));
}


static void BenchDiv2() {
  double total_sec = 0.0;
  const int iters = 100;
  const BigInt two(2);
  for (int i = 0; i < iters; i++) {
    BigInt x = BigInt::Pow(two, 30000);
    Timer t;

    for (;;) {
      const auto [q, r] = BigInt::QuotRem(x, two);
      if (BigInt::Eq(r, 0)) {
        x = q;
      } else {
        break;
      }
    }

    CHECK(BigInt::Eq(x, 1));

    total_sec += t.Seconds();
    if (i % 10 == 0) {
      Print("{}/{}\n", i, iters);
    }
  }

  Print("{} iters in {:.5f}s = {:.3f}/s\n",
        iters, total_sec, iters / total_sec);
}

static void TestPi() {
  Print("----\n");
  {
    BigInt i{int64_t{1234567}};
    BigInt j{int64_t{33}};
    BigInt k = BigInt::Times(i, j);
    BigInt m("102030405060708090987654321");

    Print("Integer: {} {} {}\n{}\n",
           i.ToString(),
           j.ToString(),
           k.ToString(),
           m.ToString());
    fflush(stdout);
  }

  BigRat sum;
  #if BIG_USE_GMP
  static constexpr int LIMIT = 10000;
  #else
  static constexpr int LIMIT = 1000;
  #endif

  for (int i = 0; i < LIMIT; i++) {
    // + 1/1, - 1/3, + 1/5
    BigRat term{(i & 1) ? -1 : 1,
        i * 2 + 1};
    sum = BigRat::Plus(sum, term);
    if (i < 50) {
      BigRat tpi = BigRat::Times(sum, BigRat{4,1});
      Print("Approx pi: {} = {}\n",
            tpi.ToString(),
            tpi.ToDouble());
      fflush(stdout);
    } else if (i % 1000 == 0) {
      Print("{}...\n", i);
      fflush(stdout);
    }
  }

  BigRat res = BigRat::Times(sum, BigRat(4, 1));
  /*
  printf("Final approx pi: %s\n",
         res.ToString().c_str());
  fflush(stdout);
  */

  // This sequence converges REALLY slow!
  BigRat pi_lb(314, 100);
  BigRat pi_ub(315, 100);

  CHECK(BigRat::Compare(pi_lb, pi_ub) == -1);
  CHECK(BigRat::Compare(pi_lb, res) == -1);
  CHECK(BigRat::Compare(res, pi_ub) == -1);
}

static void TestLeadingZero() {
  // TODO: Test this through BigNum interface. Ideally
  // the test should not care about the implementation.
#ifndef BIG_USE_GMP
  CHECK(BnnNumLeadingZeroBitsInDigit(1ULL) == 63);
  CHECK(BnnNumLeadingZeroBitsInDigit(0b1000ULL) == 60);
  CHECK(BnnNumLeadingZeroBitsInDigit(~0ULL) == 0);
  CHECK(BnnNumLeadingZeroBitsInDigit(0ULL) == 64);

  CHECK(std::countl_zero<BigNumDigit>(1ULL) == 63);
  CHECK(std::countl_zero<BigNumDigit>(0b1000ULL) == 60);
  CHECK(std::countl_zero<BigNumDigit>(~0ULL) == 0);
  CHECK(std::countl_zero<BigNumDigit>(0ULL) == 64);
#endif
}

static void TestToInt() {
# define ROUNDTRIP(x) do {                                              \
  BigInt bi((int64_t)(x));                                              \
  std::optional<int64_t> io = bi.ToInt();                               \
  CHECK(io.has_value()) << std::format("{:x}", x) << "("                \
                        << bi.ToString(16) << ")";                      \
  CHECK((x) == io.value()) << std::format("{:x}", x) << " vs "          \
                           << bi.ToString(16);                          \
} while (0)

  ROUNDTRIP(0);
  ROUNDTRIP(1);
  ROUNDTRIP(-1);
  ROUNDTRIP(0x7FFFFFFEL);
  ROUNDTRIP(0x7FFFFFFFL);
  ROUNDTRIP(0x80000000LL);
  ROUNDTRIP(0x80000000LL);
  ROUNDTRIP(0x7FFFFFFFFFFFFFFELL);
  ROUNDTRIP(0x7FFFFFFFFFFFFFFFLL);

  // The Bz wrapper does not support the most negative number.
  #ifdef BIG_USE_GMP
  ROUNDTRIP(std::numeric_limits<int64_t>::lowest());
  CHECK(BigInt::Minus(
            BigInt::Negate(BigInt(int64_t{0x7FFFFFFFFFFFFFFF})),
            BigInt(1)).ToInt().has_value());
  #endif

# define NOROUNDTRIP(bi) do {                                     \
    std::optional<int64_t> io = (bi).ToInt();                     \
    CHECK(!io.has_value()) << #bi << " =\n" <<                    \
      bi.ToString() << " " << io.value();                         \
  } while (false)
  NOROUNDTRIP(BigInt::Plus(BigInt(int64_t{0x7FFFFFFFFFFFFFFF}),
                           BigInt(1)));
  NOROUNDTRIP(BigInt::Times(BigInt(int64_t{0x7FFFFFFFFFFFFFFF}),
                            BigInt(10000)));

  NOROUNDTRIP(BigInt::Minus(
                  BigInt(std::numeric_limits<int64_t>::lowest()),
                  BigInt{1}));

# undef ROUNDTRIP
# undef NOROUNDTRIP
}

static uint64_t Sqrt64Nuprl(uint64_t xx) {
  // printf("SqrtNuprl(%llu)\n", xx);
  if (xx <= 1) return xx;
  // z = xx / 4
  uint64_t z = xx >> 2;
  uint64_t r2 = 2 * Sqrt64Nuprl(z);
  uint64_t r3 = r2 + 1;
  // printf("r2 = %llu, r3 = %llu\n", r2, r3);
  return (xx < r3 * r3) ? r2 : r3;
}

static void TestSqrt() {
  for (const uint64_t u : std::initializer_list<uint64_t>{
        1234567, 0x7FFFFFFFFFFFFFFFULL, 121,
        0x0ffff,
        0x10000,
        0x10001,
        0x0ffffff,
        0x1000000,
        0x1000001,
        0x0ffffffff,
        0x100000000,
        0x100000001,
        0x0ffffffffff,
        0x10000000000,
        0x10000000001,
        0x0ffffffffffff,
        0x1000000000000,
        0x1000000000001,
        0x0ffffffffffffff,
        0x100000000000000,
        0x100000000000001,
        0, 1, 2, 3, 4, 5, 6, 9999999999999ULL, 31337 * 31337ULL}) {
    BigInt ub(u);

    // Sqare root of squares should be equal
    BigInt uu = BigInt::Times(ub, ub);
    CHECK(BigInt::Eq(BigInt::Sqrt(uu), ub)) << u;

    {
      const auto [v, vrem] = BigInt::SqrtRem(uu);
      CHECK(BigInt::Eq(v, ub));
      CHECK(BigInt::Eq(vrem, BigInt{0}));
    }

    uint64_t us64 = Sqrt64Nuprl(u);
    BigInt usb = BigInt::Sqrt(ub);
    CHECK(BigInt::Eq(usb, BigInt(us64))) << u << " " << us64;
    const auto [vsb, vrem] = BigInt::SqrtRem(ub);
    CHECK(BigInt::Eq(vsb, BigInt(us64)));
    BigInt back = BigInt::Plus(BigInt::Times(vsb, vsb), vrem);
    CHECK(BigInt::Eq(back, ub));
  }

  BigInt u = BigInt::Sqrt(BigInt("100000000000000000000"));
  CHECK(BigInt::Eq(u, int64_t{10000000000})) << u.ToString();
}

static void TestGCD() {
  BigInt g = BigInt::GCD(BigInt(8), BigInt(12));
  CHECK(BigInt::Eq(g, BigInt(4)));
}

static void TestLCM() {
  CHECK(BigInt::Eq(BigInt::LCM(BigInt(20), BigInt(40)), BigInt(40)));
  CHECK(BigInt::Eq(BigInt::LCM(BigInt(3), BigInt(7)), BigInt(21)));
  CHECK(BigInt::Eq(BigInt::LCM(BigInt(-1), BigInt(7)), BigInt(7)));
  CHECK(BigInt::Eq(BigInt::LCM(BigInt(2), BigInt(-7)), BigInt(14)));
  CHECK(BigInt::Eq(BigInt::LCM(BigInt(0), BigInt(-7)), BigInt(0)));
  CHECK(BigInt::Eq(BigInt::LCM(BigInt(333), BigInt(0)), BigInt(0)));
  CHECK(BigInt::Eq(BigInt::LCM(BigInt(0), BigInt(0)), BigInt(0)));
}

static void TestLog() {
  BigInt x = BigInt::LeftShift(BigInt(1), 301);
  double y = BigInt::LogBase2(x);
  CHECK(y >= 300.99 && y <= 301.01) << y;

  double z = BigInt::NaturalLog(x);
  CHECK(z >= 208.6 && z <= 208.7) << z;
}

static void TestShift() {
  {
    BigInt a{"12398471982735675717171221"};
    BigInt b = BigInt::LeftShift(a, 18);
    BigInt c = BigInt::Times(a, BigInt{262144});
    CHECK(BigInt::Eq(b, c));
  }

  {
    BigInt a{"1293472907097860173485720741"};
    BigInt c = BigInt::RightShift(a, 51);
    CHECK(BigInt::Eq(c, BigInt("574417361275"))) << c.ToString();
  }
}

static void TestAnd() {
  {
    BigInt a{"19827348723"};
    BigInt b{"123908472983749187767123045885812"};
    BigInt c = BigInt::BitwiseAnd(a, b);
    CHECK(BigInt::Eq(c, BigInt("227083376"))) << c.ToString();
  }

  {
    BigInt a{"-19827348723"};
    BigInt b{"123908472983749187767123045885812"};
    BigInt c = BigInt::BitwiseAnd(a, b);
    CHECK(BigInt::Eq(c, BigInt("123908472983749187767122818802436")))
      << c.ToString();
  }

  {
    BigInt a("11122233344487293847298734827");
    uint64_t b = 0xFEFFFFFFFFFEDCBAULL;
    uint64_t c = BigInt::BitwiseAnd(a, b);
    CHECK(c == 0xbecb0d895d7858aa) << c;
  }

  {
    BigInt z(0);
    CHECK(0 == BigInt::BitwiseAnd(z, 1234));
  }

}

static void TestXor() {
  CHECK(BigInt::Eq(BigInt{0},
                   BigInt::BitwiseXor(BigInt{12345}, BigInt{12345})));
  CHECK(BigInt::Eq(BigInt{5},
                   BigInt::BitwiseXor(BigInt{4}, BigInt{1})));
}

static void TestOr() {
  CHECK(BigInt::Eq(BigInt{12345},
                   BigInt::BitwiseOr(BigInt{12345}, BigInt{12345})));
  CHECK(BigInt::Eq(BigInt{5}, BigInt::BitwiseOr(BigInt{4}, BigInt{1})));
  CHECK(BigInt::Eq(BigInt{5}, BigInt::BitwiseOr(BigInt{5}, BigInt{1})));
}

static void TestDivExact() {
  BigInt a{"23984727341"};
  BigInt b{"12737177354116809923874293874113"};
  BigInt c = BigInt::Times(a, b);
  BigInt d = BigInt::DivExact(c, a);
  BigInt e = BigInt::DivExact(c, b);
  CHECK(BigInt::Eq(b, d));
  CHECK(BigInt::Eq(a, e));
}

static void TestDivFloor() {
  // No rounding.
  CHECK(BigInt::Eq(
            BigInt::DivFloor(BigInt(-4), BigInt(-2)),
            2));
  CHECK(BigInt::Eq(
            BigInt::DivFloor(BigInt(40), BigInt(-20)),
            -2));
  CHECK(BigInt::Eq(
            BigInt::DivFloor(BigInt(-400), 200),
            -2));
  CHECK(BigInt::Eq(
            BigInt::DivFloor(BigInt(-4000), -2000),
            2));

  // Round towards negative infinity.
  // This is the same for positive numbers.
  CHECK(BigInt::Eq(
            BigInt::Div(BigInt(1234567), 175),
            BigInt::DivFloor(BigInt(1234567), 175)));

  CHECK(BigInt::Eq(
            BigInt::DivFloor(BigInt(10), -3),
            -4));

  CHECK(BigInt::Eq(
            BigInt::DivFloor(BigInt(-10001),
                             BigInt(10)),
            -1001));
}

static void TestJacobi() {
  CHECK(BigInt::Jacobi(BigInt(11), BigInt(17)) == -1);
  CHECK(BigInt::Jacobi(BigInt(1), BigInt(1)) == 1);
  CHECK(BigInt::Jacobi(BigInt(6), BigInt(15)) == 0);

  CHECK(BigInt::Jacobi(BigInt(30), BigInt(59)) == -1);
}

static void TestModRem() {
  BigInt neg1{-1};
  BigInt four{4};

  CHECK(BigInt::Eq(BigInt::Mod(neg1, four), 3));
  const auto [q, r] = BigInt::QuotRem(neg1, four);
  CHECK(BigInt::Eq(q, 0)) << q.ToString();
  CHECK(BigInt::Eq(r, -1)) << r.ToString();
}

static void TestDiv() {
  // Check that Div has the same rounding behavior as C++11.
  for (int x = -14; x < 7; x++) {
    for (int y = -7; y < 14; y++) {
      if (y != 0) {
        int z = x / y;
        BigInt bz = BigInt::Div(BigInt(x), BigInt(y));
        BigInt bq = BigInt::QuotRem(BigInt(x), BigInt(y)).first;

        CHECK(BigInt::Eq(bz, z)) <<
          std::format("{} / {} = {} (got {})\n",
                       x, y, z, bz.ToString());

        CHECK(BigInt::Eq(bq, z)) <<
          std::format("{} / {} = {} (got {})\n",
                      x, y, z, bq.ToString());
      }
    }
  }
}

static void TestCMod() {
  // Check that CMod has the same rounding behavior as C++11.
  for (int x = -14; x < 7; x++) {
    for (int y = -7; y < 14; y++) {
      if (y != 0) {
        int z = x % y;
        BigInt bz = BigInt::CMod(BigInt(x), BigInt(y));
        BigInt br = BigInt::QuotRem(BigInt(x), BigInt(y)).second;

        CHECK(BigInt::Eq(bz, z)) <<
          std::format("{} % {} = {} (got {})\n",
                       x, y, z, bz.ToString());
        CHECK(BigInt::Eq(br, z)) <<
          std::format("{} % {} = {} (got {})\n",
                      x, y, z, br.ToString());

        // Also check int64 version.
        int64_t ibz = BigInt::CMod(BigInt(x), (int64_t)y);
        CHECK(BigInt::Eq(bz, ibz));
      }
    }
  }
}

#define CHECK_HAS_EQ(aopt, b) do {                        \
    std::optional<BigInt> aopt_ = (aopt);                 \
    BigInt b_ = (b);                                      \
    CHECK(aopt_.has_value()) << #aopt << " vs " << #b;    \
    CHECK(BigInt::Eq(aopt_.value(), b_)) <<               \
      #aopt << " vs " << #b << "\n"                       \
      "Got: " << aopt_.value().ToString() << "\n"         \
      "Want: " << b_.ToString();                          \
  } while (0)

static void TestInvert() {
  for (const char *bs : {
      "1", "2", "3", "4", "5", "100", "10001", "31337",
      // 2^64
      "18446744073709551616",
      // 2^64 - 1
      "18446744073709551615",
      // 2^64 + 1
      "18446744073709551617",
      // 2^127
      "170141183460469231731687303715884105728"}) {
    const BigInt modulus(bs);

    if (BigInt::Eq(modulus, 1)) {
      // Degenerate case.
      CHECK_HAS_EQ(BigInt::ModInverse(BigInt(1), modulus),
                   BigInt(0));
    } else {
      // Otherwise, modular inverse of 1 always exists and is 1.
      CHECK_HAS_EQ(BigInt::ModInverse(BigInt(1), modulus),
                   BigInt(1));
    }

    if (BigInt::Less(modulus, BigInt(100000)) &&
        BigInt::IsPrime(modulus)) {

      for (BigInt a(1); BigInt::Less(a, modulus);
           a = BigInt::Plus(a, BigInt{1})) {
        auto ao = BigInt::ModInverse(a, modulus);
        CHECK(ao.has_value()) << "Every nonzero value has an inverse "
          "mod a prime p: " << a.ToString() << "^-1 mod " <<
          modulus.ToString();
        BigInt inv = ao.value();
        CHECK(BigInt::Greater(inv, 0) &&
              BigInt::Less(inv, modulus)) << inv.ToString();
        BigInt product = BigInt::CMod(BigInt::Times(inv, a), modulus);
        CHECK(BigInt::Eq(product, 1)) << product.ToString();
      }

    } else {

      for (const char *as : {
          "2", "3", "5", "6", "11", "27", "51",
          "120", "121",
          "15232", "90210",
          // 2^64 - 1
          "18446744073709551615"}) {
        const BigInt a(as);

        if (BigInt::Less(a, modulus)) {
          std::optional<BigInt> ao = BigInt::ModInverse(a, modulus);
          if (ao.has_value()) {
            BigInt inv = ao.value();
            CHECK(BigInt::Greater(inv, 0) &&
                  BigInt::Less(inv, modulus)) << inv.ToString();
            BigInt product = BigInt::CMod(BigInt::Times(inv, a), modulus);
            CHECK(BigInt::Eq(product, 1)) << product.ToString();
          }
        }
      }
    }
  }

  Print("Modular inverse OK.\n");
}

static void TestSwap() {
  {
    BigInt a("11223344556677889900");
    BigInt b("55555555555555555555");

    std::swap(a, b);
    CHECK(a.ToString() == "55555555555555555555");
    CHECK(b.ToString() == "11223344556677889900");
  }

  {
    BigInt a("11223344556677889900");
    BigInt b("55555555555555555555");

    a.Swap(&b);
    CHECK(a.ToString() == "55555555555555555555");
    CHECK(b.ToString() == "11223344556677889900");
  }

}


static void TestRatSwap() {
  {
    BigRat a(BigInt("11111111111111111117"), BigInt("555555555555555555555"));
    BigRat b(BigInt("11111111111111111111"), BigInt("259259259259259259259"));

    std::swap(a, b);
    CHECK(a.ToString() == "11111111111111111111/259259259259259259259");
    CHECK(b.ToString() == "11111111111111111117/555555555555555555555");
  }

  {
    BigRat a(BigInt("11111111111111111117"), BigInt("555555555555555555555"));
    BigRat b(BigInt("11111111111111111111"), BigInt("259259259259259259259"));

    a.Swap(&b);
    CHECK(a.ToString() == "11111111111111111111/259259259259259259259");
    CHECK(b.ToString() == "11111111111111111117/555555555555555555555");
  }

  {
    BigRat zero;
    BigRat b(BigInt("11111111111111111111"), BigInt("259259259259259259259"));

    std::swap(zero, b);
    CHECK_SEQ(b.ToString(), "0");
    CHECK_SEQ(zero.ToString(), "11111111111111111111/259259259259259259259");
  }

  {
    BigRat zero;
    BigRat b(BigInt("11111111111111111111"), BigInt("259259259259259259259"));

    zero.Swap(&b);
    CHECK_SEQ(b.ToString(), "0");
    CHECK_SEQ(zero.ToString(), "11111111111111111111/259259259259259259259");
  }

}

static void TestRatMove() {
  {
    BigRat a(BigInt("11111111111111111117"), BigInt("555555555555555555555"));
    BigRat b(BigInt("11111111111111111111"), BigInt("259259259259259259259"));

    BigRat c{std::move(a)};
    CHECK(c.ToString() == "11111111111111111117/555555555555555555555");

    a = std::move(b);
    CHECK(a.ToString() == "11111111111111111111/259259259259259259259");

    b = BigRat(7);
    CHECK(b.ToString() == "7");
    CHECK(a.ToString() == "11111111111111111111/259259259259259259259");
  }

  const BigRat val1("123/456");
  const BigRat val2("-987/654");
  const BigRat val3("111111111111111111111111111111111111111111/"
                    "222222222222222222222222222222222222222222");


  {
    BigRat a = val1;
    BigRat b(std::move(a));
    CHECK(BigRat::Eq(b, val1));
  }

  // Move assignment into a valid object.
  {
    BigRat a = val1;
    BigRat b = val2;
    b = std::move(a);
    CHECK(BigRat::Eq(b, val1));
  }

  // Test copy- and move-assignment to a moved-from object.
  {
    BigRat a = val1;
    BigRat dummy(std::move(a));

    a = val2;
    CHECK(BigRat::Eq(a, val2));

    BigRat d = val3;
    a = std::move(d);
    CHECK(BigRat::Eq(a, val3));

    CHECK(BigRat::Eq(dummy, val1));
  }

  // Test self-assignment.
  {
    BigRat a = val1;
    BigRat &a_ref = a;
    DoNotOptimize(a_ref);
    a = a_ref;
    CHECK(BigRat::Eq(a, val1));
    CHECK(BigRat::Eq(a, a_ref));

    DoNotOptimize(a_ref);
    a = std::move(a_ref);
    // The self-assignment guard should leave 'a' unmodified.
    CHECK(BigRat::Eq(a, val1));
  }

  {
    BigRat a = val3;
    BigRat b = std::move(a);
    BigRat c = std::move(b);
    CHECK(BigRat::Eq(c, val3));
  }

  {
    BigRat a = BigRat(41, 31337);
    BigRat b(std::move(a));

    BigRat c = BigRat(7, 27);
    a = std::move(c);

    CHECK_SEQ(b.ToString(), "41/31337");
    CHECK(BigRat::Eq(a, BigRat(7, 27)));
  }
}

static void TestRatSqrt() {
  Timer timer;
  Print("Test sqrt:\n");
  {
    BigInt inv_epsilon{1000000000};
    BigRat half = BigRat::Sqrt(BigRat(1, 4), inv_epsilon);

    BigRat err = BigRat::Abs(BigRat::Minus(half, BigRat(1, 2)));

    BigRat epsilon{BigInt(1), inv_epsilon};
    CHECK(BigRat::LessEq(err, epsilon));
  }

  {
    #if BIG_USE_GMP
    const char *INV_EPS =
      "1000000000000000000000000000000000000000000000000000"
      "00000000000000000000000000000000000000000000000000000"
      "00000000000000000000000000000000000000000000000000000";
    const char *INV_EPS2 =
      "10000000000000000000000000000000000000000000000000000";
    #else
    const char *INV_EPS = "10000000000000000000000000000";
    const char *INV_EPS2 = "10000000000";
    #endif

    BigInt inv_epsilon{INV_EPS};

    BigRat approx_pi =
      BigRat::FromDecimal(
          "3.141592653589793238462643383279502884197169399375105820974"
          "94459230781640628620899862803482534211706798214808651328230"
          "66470938446095505822317253594081284811174502841027019385211"
          "05559644622948954930381964428810975665933446128475648233786"
          "78316527120190914564856692346034861045432664821339360726024"
          "9141273724587006");

    BigRat root_pi = BigRat::Sqrt(approx_pi, inv_epsilon);

    BigRat expected =
      BigRat::FromDecimal(
          "1.772453850905516027298167483341145182797549456122387128213"
          "80778985291128459103218137495065673854466541622682362428257"
          "06662361528657244226025250937096027870684620376986531051228"
          "49925173028950826228932095379267962800174639015351479720516"
          "70019018523401858544697449491264031392177552590621640541933"
          "25009063984076137334774751534336679897893658518364087954511"
          "65161738760059067393431791332809854846248184902054654852195");

    BigRat err = BigRat::Abs(BigRat::Minus(root_pi, expected));

    BigRat epsilon{BigInt{1}, inv_epsilon};
    CHECK(BigRat::LessEq(err, epsilon));

    BigRat sq = BigRat::Times(expected, expected);

    BigRat err2 = BigRat::Abs(BigRat::Minus(approx_pi, sq));
    BigRat eps2 = BigRat(BigInt{1}, BigInt{INV_EPS2});
    CHECK(BigRat::LessEq(err2, eps2));
  }


  {
    #if BIG_USE_GMP
    const char *INV_EPS =
      "1000000000000000000000000000000000000000000000000000"
      "00000000000000000000000000000000000000000000000000000"
      "00000000000000000000000000000000000000000000000000000";
    #else
    const char *INV_EPS = "10000000000000000000000000000";
    #endif

    BigInt inv_epsilon(INV_EPS);

    BigRat expected =
      BigRat::FromDecimal(
          "1.41421356237309504880168872420969807856967187537694807317667"
          "9737990732478462107038850387534327641572735013846230912297024"
          "9248360558507372126441214970999358314132226659275055927557999"
          "5050115278206057147010955997160597027453459686201472851741864"
          "0889198609552329230484308714321450839762603627995251407989687"
          "2533965463318088296406206152583523950547457502877599617298355"
          "7522033753185701135437460340849884716038689997069900481503054"
          "4027790316454247823068492936918621580578463111596668713013015"
          "6185689872372352885092648612494977154218334204285686060146824"
          "7207714358548741556570696776537202264854470158588016207584749"
          "2265722600208558446652145839889394437092659180031138824646815"
          "7082630100594858704003186480342194897278290641045072636881313"
          "7398552561173220402450912277002269411275736272804957381089675"
          "0401836986836845072579936472906076299694138047565482372899718"
          "032680247442062926912485");

    BigRat root2 = BigRat::Sqrt(BigRat(2), inv_epsilon);
    BigRat err = BigRat::Abs(BigRat::Minus(root2, expected));
    CHECK(BigRat::LessEq(err, BigRat(BigInt(1), inv_epsilon)));
  }

  Print("Sqrt OK in {}\n", ANSI::Time(timer.Seconds()));
}

static void TestRatParts() {
  {
    BigRat r("1234567/77773");
    CHECK(r.Numerator().ToString() == "1234567");
    CHECK(r.Denominator().ToString() == "77773");
    const auto &[n, d] = r.Parts();
    CHECK(BigInt::Eq(n, r.Numerator()));
    CHECK(BigInt::Eq(d, r.Denominator()));
  }

  {
    BigRat r("-1/3");
    CHECK(r.Numerator().ToString() == "-1");
    CHECK(r.Denominator().ToString() == "3");
    const auto &[n, d] = r.Parts();
    CHECK(BigInt::Eq(n, r.Numerator()));
    CHECK(BigInt::Eq(d, r.Denominator()));
  }

  {
    BigRat r("7");
    CHECK(r.Numerator().ToString() == "7");
    CHECK(r.Denominator().ToString() == "1");
    const auto &[n, d] = r.Parts();
    CHECK(BigInt::Eq(n, r.Numerator()));
    CHECK(BigInt::Eq(d, r.Denominator()));
  }

  {
    BigRat r("0/4");
    CHECK(r.Numerator().ToString() == "0");
    CHECK(r.Denominator().ToString() == "1");
    const auto &[n, d] = r.Parts();
    CHECK(BigInt::Eq(n, r.Numerator()));
    CHECK(BigInt::Eq(d, r.Denominator()));
  }
}

static void TestRatSqrtBounds() {

  auto Show = [](const BigRat &lb, const BigRat &ub) {
      return std::format("lb: {} ({:.17g}), ub: {} ({:.17g})",
                         lb.ToString(),
                         lb.ToDouble(),
                         ub.ToString(),
                         ub.ToDouble());
    };

  Timer timer;
  Print("Test sqrt:\n");

  struct Testcase {
    BigInt inv_epsilon;
    BigRat xx;
  };

  std::vector<Testcase> testcases = {
    // The case where the result is a simple rational number is
    // actually the most interesting, since it can force us into
    // a situation where our interval unluckily "straddles" a
    // simple fraction (namely that answer). SqrtBounds handles
    // this correctly, though.
    {.inv_epsilon = BigInt{100}, .xx = BigRat(1, 4)},
    {.inv_epsilon = BigInt{1000000000}, .xx = BigRat(1, 4)},

    {.inv_epsilon = BigInt{10}, .xx = BigRat(0)},

    {.inv_epsilon = BigInt{1}, .xx = BigRat(64)},
    {.inv_epsilon = BigInt{123}, .xx = BigRat(64)},

    {.inv_epsilon = BigInt{1000000},
     .xx = BigRat(BigInt("100000000000000000000"))},

    // Irrational.
    {.inv_epsilon = BigInt{1000}, .xx = BigRat(3, 4)},
    {.inv_epsilon = BigInt{1000000000}, .xx = BigRat(3, 4)},

    {.inv_epsilon = BigInt{31337}, .xx = BigRat(13323377777, 77773)},
    {.inv_epsilon = BigInt{"1011001110001111"},
     .xx = BigRat(13323377777, 77773)},

    // Irrational, but the interval straddles a simple fraction that is
    // not the root. Regression: this used the wrong side.
    {.inv_epsilon = BigInt{100}, .xx = BigRat(24)},
  };

  for (const Testcase &test : testcases) {
    BigRat epsilon{BigInt(1), test.inv_epsilon};
    const auto &[lb, ub] = BigRat::SqrtBounds(test.xx, test.inv_epsilon);

    Print("sqrt({}) ∊ [{}, {}]\n",
          test.xx.ToString(),
          lb.ToString(),
          ub.ToString());

    BigRat width = BigRat::Minus(ub, lb);
    CHECK(BigRat::LessEq(width, epsilon)) <<
      width.ToString() << " vs " << epsilon.ToString() <<
      "\nfor: " << Show(lb, ub);
    const auto [ln, ld] = lb.Parts();
    const auto [un, ud] = ub.Parts();
    CHECK(BigInt::LessEq(ld, test.inv_epsilon)) << Show(lb, ub);
    CHECK(BigInt::LessEq(ud, test.inv_epsilon)) << Show(lb, ub);

    BigRat llb = BigRat::Times(lb, lb);
    BigRat uub = BigRat::Times(ub, ub);

    CHECK(BigRat::LessEq(llb, test.xx) &&
          BigRat::LessEq(test.xx, uub)) << "Expected\n"
                                        << Show(llb, uub)
                                        << "\nto contain:\n"
                                        << test.xx.ToString();
  }
}


static void TestRatCbrt() {
  Print("Test cbrt:\n");
  {
    BigInt inv_epsilon = BigInt(int64_t{1000000000});
    BigRat half = BigRat::Cbrt(BigRat(1, 8), inv_epsilon);

    BigRat err = BigRat::Abs(BigRat::Minus(half, BigRat(1, 2)));

    CHECK(BigRat::LessEq(err, BigRat(BigInt(1), inv_epsilon))) <<
      half.ToString() << "\n = \n" << half.ToDouble();
  }

  {
    #if BIG_USE_GMP
    const char *INV_EPS =
      "1000000000000000000000000000000000000000000000000000"
      "00000000000000000000000000000000000000000000000000000"
      "00000000000000000000000000000000000000000000000000000";
    const char *INV_EPS2 =
      "10000000000000000000000000000000000000000000000000000";
    #else
    const char *INV_EPS = "10000000000000000000000000000";
    const char *INV_EPS2 = "10000000000";
    #endif

    BigInt inv_epsilon{INV_EPS};

    BigRat approx_pi =
      BigRat::FromDecimal(
          "3.141592653589793238462643383279502884197169399375105820974"
          "94459230781640628620899862803482534211706798214808651328230"
          "66470938446095505822317253594081284811174502841027019385211"
          "05559644622948954930381964428810975665933446128475648233786"
          "78316527120190914564856692346034861045432664821339360726024"
          "9141273724587006");

    BigRat cbrt_pi = BigRat::Cbrt(approx_pi, inv_epsilon);

    BigRat expected =
      BigRat::FromDecimal(
          "1.464591887561523263020142527263790391738596855627937174357"
          "25593713839364979828626614568206782035382089750397001521899"
          "32809245750259902118221943750432362715959855331660754443485"
          "09903392045088050903776065494919699342658172267942315230283"
          "41629182121187298054296401930582483384853899500923551707960"
          "75783189347980366547850256686536710438778249536690301754859"
          "12120284965639908171248396095188032464249826403243390244800"
          "31842046360937876480565369407819683548409250105232633503176"
          "35399902875649696425049942464679589940958825254252541166052");

    BigRat err = BigRat::Abs(BigRat::Minus(cbrt_pi, expected));

    BigRat epsilon(BigInt(1), inv_epsilon);
    CHECK(BigRat::LessEq(err, epsilon));

    BigRat cube = BigRat::Times(expected,
                                BigRat::Times(expected, expected));

    BigRat err2 = BigRat::Abs(BigRat::Minus(approx_pi, cube));
    BigRat eps2 = BigRat{BigInt(1), BigInt{INV_EPS2}};
    CHECK(BigRat::LessEq(err2, eps2)) << cube.ToDouble();
  }
  Print("Cbrt OK\n");
}

static void TestRatTruncate() {
  Print("Test rat truncate:\n");

  {
    BigRat r = BigRat::Truncate(BigRat{1, 2}, BigInt(1000));
    CHECK(r.ToString() == "1/2") << r.ToString();
  }


  BigRat pi = BigRat::FromDouble(std::numbers::pi);

  {
    BigRat r = BigRat::Truncate(pi, BigInt(10));
    CHECK(r.ToString() == "22/7") << r.ToString();
  }

  {
    BigRat r = BigRat::Truncate(BigRat::Negate(pi), BigInt(1000));
    CHECK(r.ToString() == "-355/113") << r.ToString();
  }


  {
    BigRat r = BigRat::Truncate(pi, BigInt(2000000));
    CHECK(r.ToString() == "5419351/1725033") << r.ToString();
  }


  BigRat phi = BigRat::FromDouble(std::numbers::phi);
  {
    // Successive Fibonacci numbers approximate phi. Also, in some
    // sense this is the hardest real number to approximate rationally.
    BigRat r = BigRat::Truncate(phi, BigInt(40000000));
    CHECK(r.ToString() == "63245986/39088169") << r.ToString();
  }

  {
    BigRat r = BigRat::Truncate(pi, BigInt(1));
    CHECK(r.ToString() == "3") << r.ToString();
  }

  // Exact fractions.
  {
    BigRat r = BigRat::Truncate(BigRat{7, 11}, BigInt(1000));
    CHECK(r.ToString() == "7/11") << r.ToString();
  }

  {
    BigRat r = BigRat::Truncate(BigRat{7, 11}, BigInt(1000));
    CHECK(r.ToString() == "7/11") << r.ToString();
  }

  // Test integer fallback behavior.
  {
    BigRat r = BigRat::Truncate(BigRat{27, 11}, BigInt(1));
    CHECK(r.ToString() == "2" || r.ToString() == "3");
  }

  {
    BigRat r = BigRat::Truncate(BigRat{0}, BigInt(1000));
    CHECK(r.ToString() == "0");
  }

  Print("Truncate OK\n");
}

static void TestRatElementaryBounds() {
  Print("Elementary bounds...\n");
  {
    // If the fraction already fits in the denominator,
    // the result is exact.
    const auto &[lb, ub] =
      BigRat::ElementaryBounds(BigRat{7, 11}, BigInt(1000));
    CHECK(lb.ToString() == "7/11" && ub.ToString() == "7/11");
  }

  {
    const auto &[lb, ub] =
      BigRat::ElementaryBounds(BigRat{-16, 171}, BigInt(1000));
    CHECK(lb.ToString() == "-16/171" && ub.ToString() == "-16/171");
  }

  {
    // Denegerates to Floor/Ceil with a denominator of 1.
    const auto &[lb, ub] =
      BigRat::ElementaryBounds(BigRat{27, 11}, BigInt(1));
    CHECK(lb.ToString() == "2" && ub.ToString() == "3");
  }

  {
    // Denegerates to Floor/Ceil with a denominator of 1.
    const auto &[lb, ub] =
      BigRat::ElementaryBounds(BigRat(27), BigInt(1));
    CHECK(lb.ToString() == "27" && ub.ToString() == "27");
  }

  {
    // Zero is a special case.
    const auto &[lb, ub] =
      BigRat::ElementaryBounds(BigRat(0), BigInt(1000));
    CHECK(lb.ToString() == "0" && ub.ToString() == "0");
  }

  {
    // Interesting cases where we were very close to a simple
    // fraction.
    BigRat a = BigRat::FromDouble(0.50000001);
    const auto &[lb, ub] = BigRat::ElementaryBounds(a, BigInt(1000));
    CHECK(BigRat::LessEq(BigRat::Minus(a, lb), BigRat(1, 1000)));
    CHECK(BigRat::LessEq(BigRat::Minus(ub, a), BigRat(1, 1000)));
    CHECK(lb.ToString() == "1/2") << lb.ToString();
    CHECK(ub.ToString() == "500/999") << ub.ToString();
  }

  {
    BigRat a = BigRat::FromDouble(0.33333332);
    const auto &[lb, ub] = BigRat::ElementaryBounds(a, BigInt(1000));
    CHECK(lb.ToString() == "333/1000") << lb.ToString();
    CHECK(ub.ToString() == "1/3") << ub.ToString();
  }

  Timer timer;
  Periodically status_per(1.0);
  StatusBar status(1);
  const int64_t TIMES = 100'000;
  ArcFour rc("test");
  for (int i = 0; i < TIMES; i++) {
    // Include negative values.
    double d = RandDouble(&rc) * 128.0 - 64.0;

    uint64_t denom =
      (rc.Byte() < 20) ?
      1 + RandTo(&rc, 1024) :
      // To 2^50.
      1 + RandTo(&rc, uint64_t{1125899906842624});
    BigInt inv_epsilon(denom);

    BigRat r = BigRat::FromDouble(d);
    const auto &[lb, ub] = BigRat::ElementaryBounds(r, inv_epsilon);

    CHECK(BigRat::LessEq(lb, r)) << "Wanted " << lb.ToString() << " <= "
                                 << r.ToString();
    CHECK(BigRat::LessEq(r, ub)) << "Wanted " << r.ToString() << " <= "
                                 << ub.ToString();

    // The width of the interval must be no more than the
    // requested one.
    BigRat width = BigRat::Minus(ub, lb);
    BigRat epsilon = BigRat(BigInt(1), inv_epsilon);
    CHECK(BigRat::LessEq(width, epsilon))
      << "Width was: " << width.ToString();

    const auto [ln, ld] = lb.Parts();
    const auto [un, ud] = ub.Parts();

    CHECK(BigInt::LessEq(ld, inv_epsilon));
    CHECK(BigInt::LessEq(ud, inv_epsilon));

    status_per.RunIf([&]() {
        status.Progress(i, TIMES, "ElementaryBounds test");
      });
  }

  Print("ElementaryBounds x {} in {}\n",
         TIMES, ANSI::Time(timer.Seconds()));
}

static void TestSimplifyInterval() {
  // TODO
}

static void TestRatNegate() {
  BigRat pp("1234567891234567891/10000000000000000000");
  BigRat r = BigRat::Negate(std::move(pp));
  CHECK(r.ToString() == "-1234567891234567891/10000000000000000000")
    << r.ToString();
}

static void TestCtz() {
  CHECK(BigInt::BitwiseCtz(BigInt(0)) == 0);
  CHECK(BigInt::BitwiseCtz(BigInt(-1)) == 0);
  CHECK(BigInt::BitwiseCtz(BigInt(1)) == 0);
  CHECK(BigInt::BitwiseCtz(BigInt(2)) == 1);
  CHECK(BigInt::BitwiseCtz(BigInt(-2)) == 1);
  CHECK(BigInt::BitwiseCtz(BigInt(1024)) == 10);

  CHECK(BigInt::BitwiseCtz(BigInt("350488137400481480704")) == 16 * 4);

  CHECK(BigInt::BitwiseCtz(
            BigInt::Times(BigInt::Pow(BigInt{2}, 389), BigInt{33})) == 389);
}

static void TestDivisibleBy() {
  BigInt threes("3333333333333333333333333333333333333333333333");
  CHECK(BigInt::DivisibleBy(threes, 3));
  CHECK(BigInt::DivisibleBy(threes, BigInt(3)));

  BigInt p(31337);
  BigInt xp = BigInt::Times(threes, p);
  CHECK(!BigInt::DivisibleBy(p, 3));
  CHECK(!BigInt::DivisibleBy(p, BigInt(3)));
  CHECK(BigInt::DivisibleBy(xp, 3));
  CHECK(BigInt::DivisibleBy(xp, BigInt(3)));

  CHECK(BigInt::DivisibleBy(xp, xp));
  CHECK(BigInt::DivisibleBy(xp, threes));
  CHECK(BigInt::DivisibleBy(p, 1));
}

static void TestCompare() {
  BigInt zero{0};
  BigInt one{1};
  BigInt two{2};
  BigInt neg_one{-1};
  BigInt neg_two{-2};

  BigInt large_pos("33333333333333333333333333333333333333333");
  BigInt large_neg("-888888888888888888833333333333333333333333");

  for (const auto &[a, b] :
         std::initializer_list<std::pair<BigInt, BigInt>>{
         {one, two},
         {zero, one},
         {zero, two},
         {neg_one, zero},
         {large_neg, zero},
         {neg_one, two},
         {neg_one, one},
         {neg_two, neg_one},
         {large_neg, large_pos},
         {large_neg, neg_two},
         {two, large_pos},
       }) {
      CHECK(BigInt::Less(a, b));
      CHECK(!BigInt::Less(b, a));
      CHECK(BigInt::LessEq(a, b));
      CHECK(!BigInt::LessEq(b, a));
      CHECK(BigInt::LessEq(a, a));
      CHECK(BigInt::LessEq(b, b));
      CHECK(!BigInt::Eq(a, b));
      CHECK(!BigInt::Eq(b, a));

      CHECK(BigInt::Greater(b, a));
      CHECK(BigInt::GreaterEq(b, a));
      CHECK(!BigInt::Greater(a, b));
      CHECK(!BigInt::GreaterEq(a, b));
      CHECK(BigInt::GreaterEq(a, a));
      CHECK(BigInt::GreaterEq(b, b));
  }
}

static void TestRatCompare() {

  CHECK(BigRat::Compare(BigRat(1, 5), BigRat(2, 5)) == -1);
  CHECK(BigRat::Compare(BigRat(1, 5), BigRat(-2, 5)) == 1);
  CHECK(BigRat::Compare(BigRat(5, 10), BigRat(1, 2)) == 0);

  CHECK(BigRat::Eq(BigRat(1, 2),
                   BigRat::Max(BigRat(5, 10), BigRat(1, 2))));
  CHECK(BigRat::Eq(BigRat(1, 2),
                   BigRat::Max(BigRat(1, 10), BigRat(1, 2))));

  CHECK(BigRat::Eq(BigRat(1, 2),
                   BigRat::Max(BigRat(5, 10), BigRat(-1, 3))));

  CHECK(BigRat::Less(BigRat(BigInt(9007199254739967),
                            BigInt(18014398509481984)),
                     BigRat(1, 2)));

  // 9007199254739967/18014398509481984 is 0.4999999999999431010
  CHECK(BigRat::Compare(BigRat(BigInt(9007199254739967),
                               BigInt(18014398509481984)),
                        BigRat(1, 2)) == -1);

  // Have to be a little careful since 0 can have any denominator
  // in its canonical form.
  CHECK(!BigRat::Eq(BigRat(0), 1));
  CHECK(!BigRat::Eq(BigRat(0, 4), 1));
  CHECK(BigRat::Eq(BigRat(0), 0));
  CHECK(BigRat::Eq(BigRat(0, 4), 0));
  CHECK(BigRat::Eq(BigRat(0, -4), 0));
}

static void TestRatHashCode() {
  // Technically this can be anything, but it would probably be a bug if
  // small integers don't get different values.
  std::unordered_set<uint64_t> distinct;
  for (const auto &r : {
        BigRat{123, 1},
        BigRat{567, 1},
        BigRat{123, 2},
        BigRat{567, 2}
    }) {
    Print("Hashcode {}\n", r.ToString());
    distinct.insert(BigRat::HashCode(r));
  }
  CHECK(distinct.size() == 4);

  BigInt n{
    "1902378490283749018723908761908723498172309487190"
    "2387419082734981723904871290384719028374091827349"
    "0817230948798767676767676738347482712341"};
  BigInt d{
    "2398198723048348182374029384190823049810881688181"
    "8111167474847741177777777777777777777777720394881"
    "18060668834743080000273410875486776387"};

  distinct.insert(BigRat::HashCode(BigRat(n, d)));
  CHECK(distinct.size() == 5);
  distinct.insert(BigRat::HashCode(BigRat(d, n)));
  CHECK(distinct.size() == 6);
  distinct.insert(BigRat::HashCode(BigRat(d, n)));
  CHECK(distinct.size() == 6);

  distinct.insert(BigRat::HashCode(BigRat(BigInt::Negate(n), d)));
  CHECK(distinct.size() == 7) << "Is it ignoring the sign bit?";
  Print("RatHashCode OK\n");
}

static void TestRatSign() {
  CHECK(BigRat::Sign(BigRat(BigInt(-3))) == -1);
  CHECK(BigRat::Sign(BigRat(BigInt(0))) == 0);
  CHECK(BigRat::Sign(BigRat(BigInt("19823749283749817"))) == 1);
  CHECK(BigRat::Sign(BigRat(BigInt("-999999999999999999999"))) == -1);

  CHECK(BigRat::Sign(BigRat(-3, 2)) == -1);
  CHECK(BigRat::Sign(BigRat(3, -2)) == -1);
  CHECK(BigRat::Sign(BigRat(0, -1)) == 0);
  CHECK(BigRat::Sign(BigRat(3215, 75)) == 1);
  CHECK(BigRat::Sign(BigRat(-3, -4)) == 1);
  Print("RatSign OK\n");
}

static void TestRatFloorCeil() {
  CHECK_IEQ(BigRat::Floor(BigRat(1, 2)), 0);
  CHECK_IEQ(BigRat::Floor(BigRat(0)), 0);
  CHECK_IEQ(BigRat::Floor(BigRat::FromDouble(1.0e-12)), 0);
  CHECK_IEQ(BigRat::Floor(BigRat::FromDouble(1.0 + 1.0e-12)), 1);
  CHECK_IEQ(BigRat::Floor(BigRat::FromDouble(-1.0 + 1.0e-12)), -1);
  CHECK_IEQ(BigRat::Floor(BigRat("36893488147419103232")),
            BigInt("36893488147419103232"));
  CHECK_IEQ(BigRat::Floor(BigRat::Plus(BigRat("36893488147419103232"),
                                       BigRat(1, 357))),
            BigInt("36893488147419103232"));
  CHECK_IEQ(BigRat::Floor(BigRat::Plus(BigRat("-36893488147419103232"),
                                       BigRat(1, 357))),
            BigInt("-36893488147419103232"));

  // Ceil
  CHECK_IEQ(BigRat::Ceil(BigRat(1, 2)), 1);
  CHECK_IEQ(BigRat::Ceil(BigRat(0)), 0);
  CHECK_IEQ(BigRat::Ceil(BigRat(-1)), -1);
  CHECK_IEQ(BigRat::Ceil(BigRat::FromDouble(1.0e-12)), 1);
  CHECK_IEQ(BigRat::Ceil(BigRat::FromDouble(1.0 + 1.0e-12)), 2);
  CHECK_IEQ(BigRat::Ceil(BigRat::FromDouble(1.0 - 1.0e-12)), 1);
  CHECK_IEQ(BigRat::Ceil(BigRat::FromDouble(-1.0 + 1.0e-12)), 0);
  CHECK_IEQ(BigRat::Ceil(BigRat("36893488147419103232")),
            BigInt("36893488147419103232"));
  CHECK_IEQ(BigRat::Ceil(BigRat::Plus(BigRat("36893488147419103232"),
                                       BigRat(1, 357))),
            BigInt("36893488147419103233"));
  CHECK_IEQ(BigRat::Ceil(BigRat::Plus(BigRat("-36893488147419103232"),
                                       BigRat(1, 357))),
            BigInt("-36893488147419103231"));
  CHECK_IEQ(BigRat::Ceil(BigRat::Minus(BigRat("-36893488147419103232"),
                                       BigRat(1, 357))),
            BigInt("-36893488147419103232"));
  Print("RatFoorCeil OK\n");
}

static void TestSmallAndLarge() {
  // int64_t boundaries and promotion for uint64_t.
  {
    BigInt max_i64(std::numeric_limits<int64_t>::max());
    CHECK(max_i64.ToString() == "9223372036854775807");

    max_i64 = BigInt::Plus(std::move(max_i64), BigInt{1});
    CHECK(max_i64.ToString() == "9223372036854775808");

    BigInt min_i64(std::numeric_limits<int64_t>::lowest());
    CHECK(min_i64.ToString() == "-9223372036854775808");

    min_i64 = BigInt::Minus(std::move(min_i64), BigInt{1});
    CHECK(min_i64.ToString() == "-9223372036854775809");

    // Too big to store as an int64_t.
    BigInt max_u64(std::numeric_limits<uint64_t>::max());
    CHECK(max_u64.ToString() == "18446744073709551615");
  }

  // Promotion to large.
  {
    BigInt half_max = BigInt(std::numeric_limits<int64_t>::max() / 2);
    // This should still be a small int.
    BigInt almost_max = BigInt::Plus(half_max, half_max);
    CHECK_IEQ(almost_max, BigInt(int64_t{9223372036854775806}));
    // This addition should cause an overflow and promotion.
    BigInt overflowed = BigInt::Plus(almost_max, BigInt{100});
    CHECK_IEQ(overflowed, BigInt("9223372036854775906"));
    BigInt overflowed2 = BigInt::Plus(almost_max, BigInt(100));
    CHECK_IEQ(overflowed, BigInt("9223372036854775906"));
  }

  // Mix of small and large arithmetic.
  {
    BigInt small_pos(123);
    BigInt large_pos("10000000000000000000000");
    BigInt large_neg("-10000000000000000000000");

    // small + large
    CHECK_IEQ(BigInt::Plus(small_pos, large_pos),
              BigInt("10000000000000000000123"));
    CHECK_IEQ(BigInt::Plus(large_pos, small_pos),
              BigInt("10000000000000000000123"));

    // large - small
    CHECK_IEQ(BigInt::Minus(large_neg, small_pos),
              BigInt("-10000000000000000000123"));
    CHECK_IEQ(BigInt::Minus(small_pos, large_pos),
              BigInt("-9999999999999999999877"));

    // large * small
    CHECK_IEQ(BigInt::Times(large_pos, small_pos),
              BigInt("1230000000000000000000000"));
    CHECK_IEQ(BigInt::Times(small_pos, large_pos),
              BigInt("1230000000000000000000000"));

    // large / small
    CHECK_IEQ(BigInt::Div(large_pos, small_pos),
              BigInt("81300813008130081300"));
    CHECK_IEQ(BigInt::DivFloor(large_pos, small_pos),
              BigInt("81300813008130081300"));
    CHECK(!BigInt::DivisibleBy(large_pos, small_pos));
    CHECK(!BigInt::DivisibleBy(large_neg, small_pos));
    CHECK(BigInt::DivisibleBy(large_neg, large_pos));
    CHECK(BigInt::DivisibleBy(large_pos, large_neg));
    CHECK(BigInt::DivisibleBy(small_pos, small_pos));
    CHECK(BigInt::DivisibleBy(small_pos, BigInt(1)));
    CHECK(BigInt::DivisibleBy(large_pos, BigInt(1)));
    CHECK(BigInt::DivisibleBy(large_neg, BigInt(1)));

    CHECK_IEQ(BigInt::Div(small_pos, large_pos),
              BigInt(0));
    CHECK_IEQ(BigInt::Div(small_pos, large_neg),
              BigInt(0));

    CHECK_IEQ(BigInt::Min(small_pos, large_pos), small_pos);
    CHECK_IEQ(BigInt::Min(small_pos, large_neg), large_neg);
    CHECK_IEQ(BigInt::Min(large_pos, large_neg), large_neg);
    CHECK_IEQ(BigInt::Min(large_pos, small_pos), small_pos);
    CHECK_IEQ(BigInt::Min(large_neg, small_pos), large_neg);
    CHECK_IEQ(BigInt::Min(large_neg, large_pos), large_neg);

    CHECK_IEQ(BigInt::Max(small_pos, large_pos), large_pos);
    CHECK_IEQ(BigInt::Max(small_pos, large_neg), small_pos);
    CHECK_IEQ(BigInt::Max(large_pos, large_neg), large_pos);
    CHECK_IEQ(BigInt::Max(large_pos, small_pos), large_pos);
    CHECK_IEQ(BigInt::Max(large_neg, small_pos), small_pos);
    CHECK_IEQ(BigInt::Max(large_neg, large_pos), large_pos);

  }

  {
    BigInt small_neg(-123);
    CHECK(BigInt::Sign(small_neg) == -1);
    CHECK(!BigInt::IsZero(small_neg));
    CHECK_IEQ(BigInt::Abs(small_neg), BigInt(123));
    CHECK_IEQ(BigInt::Negate(small_neg), BigInt(123));
    CHECK_IEQ(BigInt::Abs(std::move(small_neg)), BigInt(123));
  }

  // Most negative number is an annoying special case.
  {
    BigInt min_int64(std::numeric_limits<int64_t>::lowest());
    BigInt expected_abs("9223372036854775808");
    CHECK_IEQ(BigInt::Abs(min_int64), expected_abs);
    CHECK_IEQ(BigInt::Negate(min_int64), expected_abs);
    CHECK_IEQ(BigInt::Times(min_int64, BigInt{-1}), expected_abs);
    CHECK_IEQ(BigInt::Div(min_int64, BigInt{-1}), expected_abs);
  }

  // Mix of small and large bitwise.
  {
    BigInt large("123456789012345678901234567890345678901");
    BigInt small_minus_one(-1);
    BigInt small_mask(0xFFFFFFFF);

    // -1 is the identity for bitwise and.
    CHECK_IEQ(BigInt::BitwiseAnd(large, small_minus_one), large);

    // Should mask the low bits.
    CHECK_IEQ(BigInt::BitwiseAnd(large, small_mask), BigInt(0xbb785835));

    BigInt large_base("1000000000000000000000000000000000001");
    BigInt small_val(12345);

    CHECK_IEQ(BigInt::BitwiseOr(large_base, small_val),
              "1000000000000000000000000000000012345");

    CHECK_IEQ(BigInt::BitwiseXor(large_base, small_val),
              "1000000000000000000000000000000012344");
  }

  // Mix of small and large comparisons.
  {
    BigInt small(999);
    BigInt large("9999999999999999999999");
    CHECK(BigInt::Less(small, large));
    CHECK(BigInt::Greater(large, small));
    CHECK(!BigInt::Eq(small, large));
    CHECK(!BigInt::Greater(small, small));
    CHECK(!BigInt::Greater(large, large));
    CHECK(!BigInt::Less(small, small));
    CHECK(!BigInt::Less(large, large));
    CHECK(BigInt::GreaterEq(small, small));
    CHECK(BigInt::GreaterEq(large, large));
    CHECK(BigInt::LessEq(small, small));
    CHECK(BigInt::LessEq(large, large));

    // Test the int64 overloads.
    CHECK(BigInt::Less(small, 1000LL));
    CHECK(!BigInt::Less(small, 999LL));
    CHECK(BigInt::LessEq(small, 999LL));
    CHECK(BigInt::Greater(small, 998LL));
    CHECK(!BigInt::Greater(small, 999LL));
    CHECK(BigInt::GreaterEq(small, 999LL));
    CHECK(BigInt::Eq(small, 999LL));
    CHECK(!BigInt::Eq(small, 998LL));
    CHECK(!BigInt::Eq(small, 1000LL));
    CHECK(!BigInt::Eq(large, 1000LL));

    // Also compare a large number to an int64.
    CHECK(BigInt::Greater(large, 1000LL));
    CHECK(BigInt::GreaterEq(large, 1000LL));
    CHECK(!BigInt::Less(large, 1000LL));
    CHECK(!BigInt::LessEq(large, 1000LL));
  }
}

static void TestRatSmallAndLarge() {
  // Simple construction and canonicalization.
  CHECK_REQ(BigRat(31337), BigRat(31337, 1));
  CHECK_REQ(BigRat(), BigRat(0, 5));
  CHECK_REQ(BigRat(4, 8), BigRat(1, 2));
  CHECK_REQ(BigRat(-10, 2), BigRat(-5));
  CHECK_REQ(BigRat(-10, -20), BigRat(1, 2));

  const BigRat small_pos(17, 19);
  const BigRat small_neg(-2, 3);
  const BigRat small_int(5);

  const BigRat large_pos(BigInt("1234567890123456789012345"),
                         BigInt("9876543210987654321098765"));
  const BigRat large_neg = BigRat::Negate(large_pos);

  // Test mixing small and large operands.
  {
    // small + large
    CHECK_REQ(BigRat::Plus(small_pos, large_pos),
              BigRat(BigInt("38271604899827160489982712"),
                     BigInt("37530864201753086420175307")));
    CHECK_REQ(BigRat::Plus(large_pos, small_pos),
              BigRat(BigInt("38271604899827160489982712"),
                     BigInt("37530864201753086420175307")));

    // small * large
    CHECK_REQ(BigRat::Times(small_int, large_neg),
              BigRat(BigInt("-1234567890123456789012345"),
                     BigInt("1975308642197530864219753")));
    CHECK_REQ(BigRat::Times(large_neg, small_int),
              BigRat(BigInt("-1234567890123456789012345"),
                     BigInt("1975308642197530864219753")));

    // large / small
    CHECK_REQ(
        BigRat::Div(large_pos, small_pos),
        BigRat(
            BigInt("4691357982469135798246911"),
            BigInt("33580246917358024691735801")));

    CHECK_REQ(
        BigRat::Div(small_pos, large_pos),
        BigRat(
            BigInt("33580246917358024691735801"),
            BigInt("4691357982469135798246911")));
  }

  // Comparisons.
  {
    CHECK(BigRat::Less(small_neg, small_pos));
    CHECK(BigRat::Less(large_neg, small_pos));
    // Even though it is "large", the value of the rational
    // is not as big as the value of small_pos.
    CHECK(BigRat::Less(large_pos, small_pos));
    CHECK(BigRat::LessEq(large_pos, small_pos));
    CHECK(!BigRat::Greater(large_pos, small_pos));
    CHECK(BigRat::Less(small_neg, BigInt(0)));
    CHECK(BigRat::Greater(small_pos, BigInt(0)));
    CHECK(BigRat::Eq(small_int, 5LL));
    CHECK(BigRat::Eq(large_pos, large_pos));
  }


  // Assignment between small and large values.
  {
    BigRat a = small_pos;
    BigRat b = large_pos;

    // Promotion
    a = b;
    CHECK_REQ(a, large_pos);

    // Demotion
    b = small_neg;
    CHECK_REQ(b, small_neg);
  }

  // Move assignment.
  {
    BigRat a = small_pos;
    BigRat b = large_pos;
    BigRat c = small_neg;
    BigRat d = large_neg;

    a = std::move(b);
    CHECK_REQ(a, large_pos);
    c = std::move(d);
    CHECK_REQ(c, large_neg);

    a = small_pos;
    CHECK_REQ(a, small_pos);
    b = small_pos;
    CHECK_REQ(b, small_pos);
    c = small_pos;
    CHECK_REQ(c, small_pos);
    d = small_pos;
    CHECK_REQ(d, small_pos);
  }

  // Move construction.
  {
    BigRat a_s = small_pos;
    BigRat b_s(std::move(a_s));
    CHECK_REQ(b_s, small_pos);

    BigRat a_l = large_pos;
    BigRat b_l(std::move(a_l));
    CHECK_REQ(b_l, large_pos);
  }
}

static void TestRatDiv() {
  // Regression:
  // Make sure 0 / negative doesn't produce something broken.
  BigRat zero(0);
  BigRat neg_one(-1);
  BigRat result = BigRat::Div(zero, neg_one);

  CHECK_REQ(result, zero);

  CHECK_SEQ(result.ToString(), "0");
  CHECK(BigRat::Sign(result) == 0);


  BigRat neg_rat(-2, 3);
  BigRat result2 = BigRat::Div(zero, neg_rat);
  CHECK_REQ(result2, zero);
  CHECK_SEQ(result2.ToString(), "0");
  CHECK(BigRat::Sign(result2) == 0);
  Print("RatDiv OK\n");
}

static void TestNumBits() {
  BigInt z(0);
  CHECK(BigInt::NumBits(z) == 0);
  BigInt no(-1);
  CHECK(BigInt::NumBits(no) == 1);
  BigInt o(1);
  CHECK(BigInt::NumBits(o) == 1);

  BigInt m(std::numeric_limits<int64_t>::lowest());
  CHECK(BigInt::NumBits(m) == 64);
  CHECK(BigInt::NumBits(BigInt::Plus(m, o)) == 63);
  CHECK(BigInt::NumBits(BigInt::Minus(m, o)) == 64);

  // 2^128 - 159, the largest 128-bit prime
  BigInt p128("340282366920938463463374607431768211297");
  CHECK(BigInt::NumBits(p128) == 128);

  // 2^165 - 25
  BigInt p165("46768052394588893382517914646921056628989841375207");
  CHECK(BigInt::NumBits(p165) == 165);
  CHECK(BigInt::NumBits(BigInt::Negate(p165)) == 165);
}


int main(int argc, char **argv) {
  constexpr bool SLOW = true;

  ANSI::Init();
  Print("Start.\n");
  fflush(stdout);

  CopyAndAssign();
  TestToString();
  TestSign();
  TestToU64();
  TestFromU64();
  TestFromBigEndianBytes();
  BigEndianBytesRoundTrip();
  TestHex();

  TestSmallAndLarge();
  TestRatSmallAndLarge();

  TestCompare();
  TestRatCompare();

  TestRatString();
  TestRatFromDecimal();
  TestRatFromDouble();
  TestToDouble();
  TestRatToDouble();

  TestDiv();
  TestCMod();
  TestModRem();

  TestEq();
  HashCode();
  TestMod();
  TestToInt();
  TestGCD();
  TestLCM();

  TestLog();

  TestDivisibleBy();
  TestDivExact();
  TestDivFloor();

  TestShift();
  TestAnd();
  TestXor();
  TestOr();
  TestCtz();

  TestLeadingZero();

  TestPow();
  TestQuotRem();

  if (SLOW)
    TestPowMod();

  TestRatTruncate();
  TestRatNegate();

  if (SLOW)
    TestPrimeFactors();

  if (SLOW)
    TestPi();

  // Slow
  if (RUN_BENCHMARKS) {
    BenchDiv2();
  }

  TestSqrt();
  TestJacobi();
  TestInvert();
  TestNumBits();

  TestSwap();
  TestRatSwap();
  TestRatMove();
  TestRatParts();
  TestRatSqrt();
  TestRatSqrtBounds();
  TestRatCbrt();
  TestRatSign();
  TestRatFloorCeil();
  TestRatDiv();

  TestRatHashCode();

  TestRatElementaryBounds();
  TestSimplifyInterval();

  Print("OK\n");
  return 0;
}

