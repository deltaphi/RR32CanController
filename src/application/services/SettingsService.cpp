#include "application/services/SettingsService.h"

namespace application {
namespace services {

SettingsService::SettingsService(application::ports::SettingsStore& store) : store(store) {}

void SettingsService::begin() { store.load(&settings); }

void SettingsService::save() { store.store(&settings); }

}  // namespace services
}  // namespace application
