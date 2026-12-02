#include "DaybookLock.h"

#include <cstdio>
#include <cstdlib>

namespace daybook {
namespace lock {

namespace {

constexpr char kMagic[] = "DBX1";
constexpr char kVerifierText[] = "daybook-lock-ok";

uint32_t next(uint32_t& state) {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

uint32_t seedFor(const int key, const uint32_t nonce) {
  uint32_t s = (static_cast<uint32_t>(key) + 1u) * 2654435761u ^ nonce ^ 0x9E3779B9u;
  return s == 0 ? 0x1234567u : s;
}

uint16_t check(const std::string& plain) {
  uint32_t h = 2166136261u;
  for (const char c : plain) {
    h ^= static_cast<uint8_t>(c);
    h *= 16777619u;
  }
  return static_cast<uint16_t>((h >> 16) ^ h);
}

int hexVal(const char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

bool hexU32(const std::string& s, const size_t at, const size_t digits, uint32_t& out) {
  if (s.size() < at + digits) return false;
  out = 0;
  for (size_t i = 0; i < digits; ++i) {
    const int v = hexVal(s[at + i]);
    if (v < 0) return false;
    out = (out << 4) | static_cast<uint32_t>(v);
  }
  return true;
}

}  // namespace

bool isSealed(const std::string& data) { return data.compare(0, 4, kMagic) == 0; }

std::string seal(const std::string& plain, const int key, const uint32_t nonce) {
  char head[32];
  std::snprintf(head, sizeof head, "%s %08x %04x\n", kMagic, static_cast<unsigned>(nonce),
                static_cast<unsigned>(check(plain)));
  std::string out = head;
  out.reserve(out.size() + plain.size() * 2);
  uint32_t state = seedFor(key, nonce);
  static const char* hex = "0123456789abcdef";
  for (const char c : plain) {
    const uint8_t b = static_cast<uint8_t>(c) ^ static_cast<uint8_t>(next(state) >> 16);
    out.push_back(hex[b >> 4]);
    out.push_back(hex[b & 15]);
  }
  return out;
}

bool open(const std::string& sealed, const int key, std::string& plain) {
  plain.clear();
  // "DBX1 " + 8 + " " + 4 + "\n" = 19 characters of header
  if (!isSealed(sealed) || sealed.size() < 19 || sealed[4] != ' ' || sealed[13] != ' ' || sealed[18] != '\n')
    return false;
  uint32_t nonce = 0, want = 0;
  if (!hexU32(sealed, 5, 8, nonce) || !hexU32(sealed, 14, 4, want)) return false;
  size_t end = sealed.size();
  while (end > 19 && (sealed[end - 1] == '\n' || sealed[end - 1] == '\r')) --end;
  if ((end - 19) % 2 != 0) return false;
  uint32_t state = seedFor(key, nonce);
  std::string out;
  out.reserve((end - 19) / 2);
  for (size_t i = 19; i < end; i += 2) {
    const int hi = hexVal(sealed[i]);
    const int lo = hexVal(sealed[i + 1]);
    if (hi < 0 || lo < 0) return false;
    out.push_back(static_cast<char>(((hi << 4) | lo) ^ static_cast<uint8_t>(next(state) >> 16)));
  }
  if (check(out) != static_cast<uint16_t>(want)) return false;
  plain = out;
  return true;
}

std::string makeVerifier(const int key, const uint32_t nonce) { return seal(kVerifierText, key, nonce); }

int findKey(const std::string& verifier) {
  std::string plain;
  for (int key = 0; key < 100; ++key) {
    if (open(verifier, key, plain) && plain == kVerifierText) return key;
  }
  return kNoKey;
}

bool parseCode(const std::string& text, int& key) {
  if (text.size() != 2 || text[0] < '0' || text[0] > '9' || text[1] < '0' || text[1] > '9') return false;
  key = (text[0] - '0') * 10 + (text[1] - '0');
  return true;
}

std::string codeText(const int key) {
  char buf[8];
  std::snprintf(buf, sizeof buf, "%02d", key < 0 ? 0 : key % 100);
  return buf;
}

void makeGrid(const int key, const uint32_t seed, int out[kGridCells]) {
  uint32_t state = seed == 0 ? 0xA5A5A5u : seed;
  int pool[100];
  for (int i = 0; i < 100; ++i) pool[i] = i;
  // 24 other numbers: a partial shuffle that leaves the key out of the draw.
  pool[key % 100] = pool[99];
  int n = 99;
  for (int i = 0; i < kGridCells - 1; ++i, --n) {
    const int pick = static_cast<int>(next(state) % static_cast<uint32_t>(n));
    out[i] = pool[pick];
    pool[pick] = pool[n - 1];
  }
  const int slot = static_cast<int>(next(state) % kGridCells);
  out[kGridCells - 1] = out[slot];
  out[slot] = key % 100;
  for (int i = kGridCells - 1; i > 0; --i) {  // and a final shuffle, so the key's slot is no clue
    const int j = static_cast<int>(next(state) % static_cast<uint32_t>(i + 1));
    const int t = out[i];
    out[i] = out[j];
    out[j] = t;
  }
}

}  // namespace lock
}  // namespace daybook
