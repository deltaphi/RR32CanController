#ifndef TEST_PREFERENCES_H
#define TEST_PREFERENCES_H

#include <cstring>
#include <map>
#include <string>

// Host-side NVS substitute: independent handles share committed values, and
// failed writes leave the previous record intact.
class Preferences {
 public:
  inline static std::map<std::string, std::string> values;
  inline static bool fail = false;
  bool begin(const char* name, bool) { prefix = name; return !fail; }
  bool isKey(const char* key) { return values.count(prefix + "/" + key); }
  size_t getStringLength(const char* key) {
    return isKey(key) ? values[prefix + "/" + key].size() + 1 : 0;
  }
  size_t getString(const char* key, char* output, size_t capacity) {
    if (fail || !isKey(key)) return 0;
    const auto& value = values[prefix + "/" + key];
    if (value.size() + 1 > capacity) return 0;
    memcpy(output, value.c_str(), value.size() + 1);
    return value.size() + 1;
  }
  size_t putString(const char* key, const char* value) {
    if (fail) return 0;
    values[prefix + "/" + key] = value;
    return strlen(value);
  }
  bool remove(const char* key) {
    return !fail && values.erase(prefix + "/" + key) != 0;
  }
 private:
  std::string prefix;
};
#endif
