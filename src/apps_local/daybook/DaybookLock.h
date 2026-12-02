#pragma once

// A light lock for the calendar files: a two-digit number scrambles them on the
// card, and a grid of numbers asks for it when the app opens.
//
// This is a curtain, not a safe. Two digits are a hundred possibilities, so
// anyone who can read the card and knows the format can open the files in
// seconds; it keeps out a casual look at the card or a borrowed reader, nothing
// more. For the same reason the number is not stored: the lock file holds a
// short check text, and the key is found by trying all hundred. That is also how
// the sleep-screen agenda reads the events without anyone typing a number.

#include <cstdint>
#include <string>

namespace daybook {
namespace lock {

constexpr int kNoKey = -1;
constexpr int kGridCells = 25;  // 5 x 5

// Scrambled text is plain text too (hex), so it passes through the card code like any file:
//   "DBX1 <nonce, 8 hex> <check, 4 hex>\n<hex of the scrambled bytes>"
bool isSealed(const std::string& data);
std::string seal(const std::string& plain, int key, uint32_t nonce);
bool open(const std::string& sealed, int key, std::string& plain);  // false: not sealed, or the key is wrong

// The lock file: a sealed known text. Present means the app is locked.
std::string makeVerifier(int key, uint32_t nonce);
int findKey(const std::string& verifier);  // kNoKey when none of the hundred opens it

// "07" -> 7. Exactly two digits.
bool parseCode(const std::string& text, int& key);
std::string codeText(int key);  // 7 -> "07"

// 25 different two-digit numbers, the key in one place chosen by `seed`.
void makeGrid(int key, uint32_t seed, int out[kGridCells]);

}  // namespace lock
}  // namespace daybook
