#include "DaybookStore.h"

#include <HalStorage.h>

#include <chrono>

#include "DaybookLock.h"

namespace daybook {
namespace store {

namespace {

constexpr const char* kTag = "DBK";
constexpr const char* kDir = "/.crosspoint/daybook";
constexpr const char* kLockPath = "/.crosspoint/daybook/lock.txt";

bool lockLoaded = false;
int lockKey = lock::kNoKey;
bool lockFilePresent = false;

bool rawRead(const char* path, const size_t maxBytes, std::string& out) {
  out.clear();
  if (Storage.exists(path)) return Storage.readFileToString(kTag, path, maxBytes, out);
  const std::string tmp = std::string(path) + ".tmp";
  return Storage.exists(tmp.c_str()) && Storage.readFileToString(kTag, tmp, maxBytes, out);
}

bool rawWrite(const char* path, const std::string& text) {
  Storage.ensureDirectoryExists(kDir);
  const std::string tmp = std::string(path) + ".tmp";
  {
    HalFile file;
    if (!Storage.openFileForWrite(kTag, tmp.c_str(), file)) return false;
    if (file.write(text.data(), text.size()) != text.size()) {
      file.close();
      Storage.remove(tmp.c_str());
      return false;
    }
    file.flush();
  }
  if (!Storage.replaceFile(tmp.c_str(), path)) {
    if (Storage.exists(path)) Storage.remove(tmp.c_str());
    return false;
  }
  return true;
}

}  // namespace

uint32_t randomNumber() {
  static uint32_t counter = 0;
  const uint64_t t = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
  uint32_t x = static_cast<uint32_t>(t ^ (t >> 32)) + 0x9E3779B9u * ++counter;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  return x;
}

void refresh() {
  lockLoaded = true;
  lockKey = lock::kNoKey;
  lockFilePresent = false;
  std::string text;
  if (rawRead(kLockPath, 4096, text) && !text.empty()) {
    lockFilePresent = true;
    lockKey = lock::findKey(text);
  }
}

bool locked() {
  if (!lockLoaded) refresh();
  return lockFilePresent;
}

int key() {
  if (!lockLoaded) refresh();
  return lockKey;
}

bool read(const char* path, const size_t maxBytes, std::string& out, const bool scramble) {
  if (!scramble) return rawRead(path, maxBytes, out);
  std::string raw;
  if (!rawRead(path, maxBytes * 2 + 64, raw)) {
    out.clear();
    return false;
  }
  if (!lock::isSealed(raw)) {  // written before the lock was turned on
    out = raw;
    return raw.size() <= maxBytes;
  }
  if (key() == lock::kNoKey || !lock::open(raw, lockKey, out)) {
    out.clear();
    return false;
  }
  return true;
}

bool write(const char* path, const std::string& text, const bool scramble) {
  if (scramble && locked() && key() != lock::kNoKey) return rawWrite(path, lock::seal(text, lockKey, randomNumber()));
  return rawWrite(path, text);
}

bool lockOn(const int newKey) {
  if (!rawWrite(kLockPath, lock::makeVerifier(newKey, randomNumber()))) return false;
  lockLoaded = true;
  lockKey = newKey;
  lockFilePresent = true;
  return true;
}

bool lockOff() {
  Storage.remove(kLockPath);
  lockLoaded = true;
  lockKey = lock::kNoKey;
  lockFilePresent = false;
  return !Storage.exists(kLockPath);
}

}  // namespace store
}  // namespace daybook
