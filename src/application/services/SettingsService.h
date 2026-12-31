#ifndef __APPLICATION__SERVICES__SETTINGSSERVICE_H__
#define __APPLICATION__SERVICES__SETTINGSSERVICE_H__

#include "application/model/Settings.h"
#include "application/ports/Storage.h"

namespace application {
namespace services {

/*
 * \brief Owns the user settings and persistence policy.
 */
class SettingsService {
 public:
  using Channel = application::model::Settings::CommunicationChannel_t;

  explicit SettingsService(application::ports::SettingsStore& store);

  void begin();

  const application::model::Settings& get() const { return settings; }
  Channel channel() const { return settings.communicationChannel; }
  void setChannel(Channel channel) { settings.communicationChannel = channel; }

  /// Persist the current settings through the storage port.
  void save();

  /// Mutable access for the settings editor screen only.
  application::model::Settings& editable() { return settings; }

 private:
  application::ports::SettingsStore& store;
  application::model::Settings settings;
};

}  // namespace services
}  // namespace application

#endif  // __APPLICATION__SERVICES__SETTINGSSERVICE_H__
