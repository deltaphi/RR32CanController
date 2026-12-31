#ifndef __APPLICATION__PORTS__STORAGE_H__
#define __APPLICATION__PORTS__STORAGE_H__

#include "application/model/ActionListModel.h"
#include "application/model/Settings.h"
#include "application/model/TurnoutMap.h"

namespace application {
namespace ports {

/*
 * \brief Persistence ports.
 *
 * The application only depends on these interfaces. SPIFFS/NVS/JSON/file
 * details live in adapters and can be replaced in tests by in-memory fakes.
 */
class SettingsStore {
 public:
  virtual ~SettingsStore() = default;
  virtual void store(const application::model::Settings* const data) = 0;
  virtual bool load(application::model::Settings* data) = 0;
  virtual size_t loadData(application::model::Settings* data) = 0;
};

class TurnoutMapStore {
 public:
  virtual ~TurnoutMapStore() = default;
  virtual bool load(application::model::TurnoutMap& turnoutMap) = 0;
  virtual void store(const application::model::TurnoutMap& turnoutMap) = 0;
};

class ActionListStore {
 public:
  virtual ~ActionListStore() = default;
  virtual bool load(application::model::ActionListModel::DB_t& db) = 0;
  virtual void store(const application::model::ActionListModel::DB_t& db) = 0;
};

}  // namespace ports
}  // namespace application

#endif  // __APPLICATION__PORTS__STORAGE_H__
