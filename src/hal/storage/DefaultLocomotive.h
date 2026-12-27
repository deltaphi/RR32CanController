#ifndef HAL_STORAGE_DEFAULTLOCOMOTIVE_H
#define HAL_STORAGE_DEFAULTLOCOMOTIVE_H

#include <Preferences.h>
#include <RR32Can/Constants.h>
#include <cstring>

namespace hal {
namespace storage {

// NVS commits each replacement as a single string value. Version the key rather
// than serializing compiler-dependent structs. No speed or direction is saved.
class DefaultLocomotive {
 public:
  bool begin() { return available = preferences.begin("rr32-controller", false); }
  bool load(char (&name)[RR32Can::kEngineNameLength + 1]) {
    name[0] = '\0';
    if (!available) return false;
    if (!preferences.isKey("loco-v1")) return true;
    const size_t size = preferences.getStringLength("loco-v1");
    if (size < 2 || size > sizeof(name)) return false;
    return preferences.getString("loco-v1", name, sizeof(name)) != 0;
  }
  bool save(const char* name) {
    const size_t length = strlen(name);
    return available && length > 0 && length <= RR32Can::kEngineNameLength &&
           preferences.putString("loco-v1", name) == length;
  }
  bool forget() {
    return available && (!preferences.isKey("loco-v1") || preferences.remove("loco-v1"));
  }

 private:
  Preferences preferences;
  bool available = false;
};

}  // namespace storage
}  // namespace hal
#endif
