#ifndef __APPLICATION__CONTROLLER__LOCOSELECTION_H__
#define __APPLICATION__CONTROLLER__LOCOSELECTION_H__

#include <RR32Can/Locomotive.h>

#include "application/model/InputState.h"

namespace application {
namespace controller {

class LocoControl;

/*
 * \brief State machine for downloading and synchronizing a selected locomotive.
 */
class LocoSelection {
 public:
  enum class StartResult { Downloading, AlreadySelected, Failed };
  enum class LoopResult { Pending, Succeeded, Failed };

  StartResult start(const RR32Can::LocomotiveShortInfo& locoInfo, LocoControl& locoControl);
  LoopResult loop(LocoControl& locoControl, application::model::InputState& inputState);
  void reset();

  void noteVelocityReceived();
  void noteDirectionReceived();

 private:
  enum class Phase { Idle, DownloadingFile, SynchronizingState };

  Phase phase = Phase::Idle;
  bool velocityKnown = false;
  bool directionKnown = false;
  unsigned long started = 0;
  unsigned long lastRequest = 0;
};

}  // namespace controller
}  // namespace application

#endif  // __APPLICATION__CONTROLLER__LOCOSELECTION_H__
