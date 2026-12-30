
#include "crypt/multi-rsa.h"

#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "ansi.h"
#include "base/print.h"
#include "base/logging.h"
#include "bignum/big.h"
#include "bignum/big-overloads.h"
#include "crypt/sha256.h"
#include "hexdump.h"
#include "timer.h"

#define CHECK_VEQ(a, b) do {                                \
    auto aa = std::vector<uint8_t>(a);                      \
    auto bb = std::vector<uint8_t>(b);                      \
    CHECK(aa == bb) << "Expected equal:\n" << #a <<         \
      "\nwhich is\n" << HexDump::Color(aa) <<               \
      "\nand\n" << #b <<                                    \
      "\nwhich is\n" << HexDump::Color(bb) << "\n";         \
  } while (0)


static void TestSerializationRoundTrip() {
  MultiRSA::Key key;
  key.n = BigInt("238402292925117127099162286134407962123");
  key.e = BigInt(65537);
  key.d = BigInt("7303389996357624649348554884502106553");

  MultiRSA::PrimeFactor p, q, r;
  p.p = BigInt("4116725966653");
  p.exp = BigInt("3104143416605");
  p.inv = BigInt(1);

  q.p = BigInt("8175276732047");
  q.exp = BigInt("4577316697525");
  q.inv = BigInt("5516585879127");

  r.p = BigInt("7083632256553");
  r.exp = BigInt("725257067633");
  r.inv = BigInt("3759599611372");

  key.factors = {std::move(p), std::move(q), std::move(r)};

  std::vector<uint8_t> pkcs1 = MultiRSA::EncodePKCS1(key);
  std::optional<MultiRSA::Key> key1 = MultiRSA::DecodePKCS1(pkcs1);
  CHECK(key1.has_value());
  CHECK(MultiRSA::KeyEq(key, key1.value()));

  std::vector<uint8_t> pkcs8 = MultiRSA::EncodePKCS8(key);
  std::optional<MultiRSA::Key> key8 = MultiRSA::DecodePKCS8(pkcs8);
  CHECK(key8.has_value());
  CHECK(MultiRSA::KeyEq(key, key8.value()));
}

void TestDecryptCRT() {
  std::optional<MultiRSA::Key> okey =
    MultiRSA::KeyFromPrimes(std::vector<BigInt>{
      BigInt("1452183499217746936988050278709957755003934074480911"),
      BigInt("2696423543995307208401026789711225014797731381216367"),
      BigInt("2465074989005639593525836528988016925392176901709149")});
  CHECK(okey.has_value());
  const MultiRSA::Key &key = okey.value();

  std::vector<uint8_t> block(MultiRSA::BlockSize(key));
  for (int i = 0; i < block.size(); i++) {
    block[i] = i;
  }
  CHECK(BigInt::FromBigEndianBytes(block) < key.n) << "The first whole byte "
    "of the block is zero, so this should be smaller than n.";

  std::vector<uint8_t> block2 = block;

  MultiRSA::RawDecryptInPlace(key, block);
  MultiRSA::RawDecryptInPlaceCRT(key, block2);

  CHECK_VEQ(block, block2);
}

void TestEncryptDecrypt() {
  std::optional<MultiRSA::Key> okey =
    MultiRSA::KeyFromPrimes(std::vector<BigInt>{
      BigInt("1452183499217746936988050278709957755003934074480911"),
      BigInt("2696423543995307208401026789711225014797731381216367"),
      BigInt("2465074989005639593525836528988016925392176901709149")});
  CHECK(okey.has_value());
  const MultiRSA::Key &key = okey.value();

  std::vector<uint8_t> block(MultiRSA::BlockSize(key));
  for (int i = 0; i < block.size(); i++) {
    block[i] = i;
  }
  CHECK(BigInt::FromBigEndianBytes(block) < key.n) << "The first whole byte "
    "of the block is zero, so this should be smaller than n.";

  std::vector<uint8_t> original = block;

  MultiRSA::RawEncryptInPlace(key.n, key.e, block);
  CHECK(block != original);
  MultiRSA::RawDecryptInPlace(key, block);
  CHECK(block == original);
}

static std::vector<uint8_t> ExpectedSHA256Padded(
    int blocksize, std::span<const uint8_t> hash) {
  CHECK(hash.size() == 32);
  // RFC 8017 Section 9.2 DER encoding of DigestInfo prefix for SHA-256.
  static constexpr uint8_t DIGEST_INFO_PREFIX[] = {
    0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86,
    0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05,
    0x00, 0x04, 0x20,
  };

  const int digest_info_len = (int)sizeof(DIGEST_INFO_PREFIX) + 32;
  CHECK(blocksize >= digest_info_len + 11);
  const int ps_len = blocksize - digest_info_len - 3;

  std::vector<uint8_t> expected;
  expected.reserve(blocksize);
  expected.push_back(0x00);
  expected.push_back(0x01);
  for (int i = 0; i < ps_len; i++) {
    expected.push_back(0xFF);
  }
  expected.push_back(0x00);
  for (uint8_t b : DIGEST_INFO_PREFIX) {
    expected.push_back(b);
  }
  expected.insert(expected.end(), hash.begin(), hash.end());
  CHECK((int)expected.size() == blocksize);
  return expected;
}

#define CHECK_SHA256_SIG(key, hash, sig) do {                           \
    const MultiRSA::Key &check_sig_k = (key);                           \
    std::span<const uint8_t> check_sig_h = (hash);                      \
    const std::vector<uint8_t> &check_sig_s = (sig);                    \
    const int check_sig_bs = MultiRSA::BlockSize(check_sig_k);          \
    CHECK((int)check_sig_s.size() == check_sig_bs);                     \
    CHECK(BigInt::FromBigEndianBytes(check_sig_s) < check_sig_k.n);     \
    std::vector<uint8_t> check_sig_recovered = check_sig_s;             \
    MultiRSA::RawEncryptInPlace(                                        \
        check_sig_k.n, check_sig_k.e, check_sig_recovered);             \
    std::vector<uint8_t> check_sig_expected =                           \
      ExpectedSHA256Padded(check_sig_bs, check_sig_h);                  \
    CHECK_VEQ(check_sig_recovered, check_sig_expected);                 \
  } while (0)

static void TestSignSHA256() {
  // Three-prime key (64 bytes).
  {
    std::optional<MultiRSA::Key> okey =
      MultiRSA::KeyFromPrimes(std::vector<BigInt>{
        BigInt("1452183499217746936988050278709957755003934074480911"),
        BigInt("2696423543995307208401026789711225014797731381216367"),
        BigInt("2465074989005639593525836528988016925392176901709149")});
    CHECK(okey.has_value());
    const MultiRSA::Key &key = okey.value();
    CHECK(MultiRSA::ValidateKey(key));
    CHECK(MultiRSA::BlockSize(key) == 64);

    const std::vector<uint8_t> hash = SHA256::HashStringView("hello world");
    const std::vector<uint8_t> sig = MultiRSA::SignSHA256(key, hash);
    CHECK_SHA256_SIG(key, hash, sig);

    // Signing is deterministic.
    const std::vector<uint8_t> sig2 = MultiRSA::SignSHA256(key, hash);
    CHECK_VEQ(sig, sig2);

    // Matches CRT decryption of the expected padded message.
    std::vector<uint8_t> crt_sig =
      ExpectedSHA256Padded(MultiRSA::BlockSize(key), hash);
    MultiRSA::RawDecryptInPlaceCRT(key, crt_sig);
    CHECK_VEQ(sig, crt_sig);

    // A modified signature should not verify.
    const BigInt s = BigInt::FromBigEndianBytes(sig);
    const BigInt bad_s = s > 0 ? s - 1 : BigInt(1);
    std::vector<uint8_t> bad_sig(MultiRSA::BlockSize(key));
    CHECK(BigInt::ToBigEndianBytes(bad_s, bad_sig));
    MultiRSA::RawEncryptInPlace(key.n, key.e, bad_sig);
    CHECK(bad_sig != ExpectedSHA256Padded(MultiRSA::BlockSize(key), hash));

    // Different messages produce distinct valid signatures.
    const std::vector<uint8_t> other_hash =
      SHA256::HashString("hello world!");
    const std::vector<uint8_t> other_sig =
      MultiRSA::SignSHA256(key, other_hash);
    CHECK_SHA256_SIG(key, other_hash, other_sig);
    CHECK(other_sig != sig);

    // Empty message and extreme hash values.
    const std::vector<uint8_t> empty_hash = SHA256::HashString("");
    CHECK_SHA256_SIG(key, empty_hash, MultiRSA::SignSHA256(key, empty_hash));

    const std::vector<uint8_t> zero_hash(32, 0x00);
    CHECK_SHA256_SIG(key, zero_hash, MultiRSA::SignSHA256(key, zero_hash));

    const std::vector<uint8_t> ff_hash(32, 0xFF);
    CHECK_SHA256_SIG(key, ff_hash, MultiRSA::SignSHA256(key, ff_hash));
  }

  // Standard two-prime RSA key (65 bytes, modulus has small top byte so
  // signatures often have leading zero bytes).
  {
    std::optional<MultiRSA::Key> okey =
      MultiRSA::KeyFromPrimes(std::vector<BigInt>{
        BigInt("2205799970802015286798663898060105260183"
               "28171628748766160655660624723379952863"),
        BigInt("1099254134838316021301825581065719636019"
               "83168935027100919610231432894866318593")});
    CHECK(okey.has_value());
    const MultiRSA::Key &key = okey.value();
    CHECK(MultiRSA::ValidateKey(key));
    CHECK(MultiRSA::BlockSize(key) == 65);

    bool saw_leading_zero = false;
    for (int i = 0; i < 32; i++) {
      const std::vector<uint8_t> hash =
        SHA256::HashString(std::format("message {}", i));
      const std::vector<uint8_t> sig = MultiRSA::SignSHA256(key, hash);
      CHECK_SHA256_SIG(key, hash, sig);
      if (sig[0] == 0x00) saw_leading_zero = true;
    }
    CHECK(saw_leading_zero);
  }

  // Minimum supported key size (62 bytes, 8 bytes of 0xFF padding).
  {
    std::optional<MultiRSA::Key> okey =
      MultiRSA::KeyFromPrimes(std::vector<BigInt>{
        BigInt("9550857430758422906267355475247189622053"
               "8652278792545264727647458688569715287"),
        BigInt("1452183499217746936988050278709957755003934074480911"),
        BigInt("2305843009213693951"),
        BigInt(127)});
    CHECK(okey.has_value());
    const MultiRSA::Key &key = okey.value();
    CHECK(MultiRSA::ValidateKey(key));
    CHECK(MultiRSA::BlockSize(key) == 62);

    const std::vector<uint8_t> hash = SHA256::HashString("minimum key");
    const std::vector<uint8_t> sig = MultiRSA::SignSHA256(key, hash);
    CHECK_SHA256_SIG(key, hash, sig);
  }
}

void BenchDecrypt() {
  Print("Benchmarking decryption:\n");
  std::vector<BigInt> primes = {
  BigInt("220579997080201528679866389806010526018328171628748766160655660624723379952863"),
  BigInt("109925413483831602130182558106571963601983168935027100919610231432894866318593"),
  BigInt("105764244831800584366724882221227090875239012149228762943276725732291963037231"),
  BigInt("108421224043368668936672329236966942599746285337730584068331659584461609397127"),
  BigInt("106811015729839965900255639060621431503323480093428287608240449406834314769787"),
  BigInt("111958605507637259539652364018671121400555494420239282827410612888183902437289"),
  BigInt("111143530731000225172829218289379033511522931754509903417941101791766477527489"),
  BigInt("98108886666290271043620148700873881874702736772631693860464300807262807270181"),
  BigInt("106566327889341021190816958103532436080037456414016884599397503046281237823449"),
  BigInt("114295451891117855604903394532382400617222186837415799285779633756915057757983"),
  BigInt("95508574307584229062673554752471896220538652278792545264727647458688569715287"),
  BigInt("113570123542589104007016447691992534673838348848799751612728553367905426302197"),
  BigInt("97925785184069643431919720658906180649276544977837373164852667100005303734263"),
  BigInt("113682567771407355370301830569735975748688021997815000985784536143889990020339"),
  BigInt("108886500838026429825905236974757020084397749485796461776037676573843273676729"),
  BigInt("113585662962116035544088218437023333762581812810738982849705368122701001474173"),
  };

  std::optional<MultiRSA::Key> okey = MultiRSA::KeyFromPrimes(primes);
  CHECK(okey.has_value());
  const MultiRSA::Key &key = okey.value();

  std::vector<uint8_t> block(MultiRSA::BlockSize(key));
  for (size_t i = 0; i < block.size(); i++) {
    block[i] = i;
  }
  CHECK(BigInt::FromBigEndianBytes(block) < key.n) << "The first whole byte "
    "of the block is zero, so this should be smaller than n.";

  constexpr int ROUNDS = 1024;

  {
    std::vector<uint8_t> test_block = block;
    Timer timer;
    for (int i = 0; i < ROUNDS; i++) {
      MultiRSA::RawDecryptInPlace(key, test_block);
    }
    double sec = timer.Seconds();
    Print("[{} in {}] Standard: {} ea.\n", ROUNDS,
          ANSI::Time(sec), ANSI::Time(sec / ROUNDS));
  }

  {
    std::vector<uint8_t> test_block = block;
    Timer timer;
    for (int i = 0; i < ROUNDS; i++) {
      MultiRSA::RawDecryptInPlaceCRT(key, test_block);
    }
    double sec = timer.Seconds();
    Print("[{} in {}] CRT: {} ea.\n", ROUNDS,
          ANSI::Time(sec), ANSI::Time(sec / ROUNDS));
  }
}

int main(int argc, char **argv) {
  ANSI::Init();

  TestSerializationRoundTrip();
  TestEncryptDecrypt();
  TestDecryptCRT();
  TestSignSHA256();

  // BenchDecrypt();

  Print("OK\n");
  return 0;
}
