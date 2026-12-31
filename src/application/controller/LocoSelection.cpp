#include "application/controller/LocoSelection.h"

#include <Arduino.h>
#include <RR32Can/RR32Can.h>

#include "application/controller/LocoControl.h"

namespace application {
namespace controller {

void LocoSelection::reset() {
  phase = Phase::Idle;
  velocityKnown = false;
  directionKnown = false;
}

LocoSelection::StartResult LocoSelection::start(const RR32Can::LocomotiveShortInfo& locoInfo,
                                                LocoControl& locoControl) {
  if (!locoControl.setLocoInfo(locoInfo)) {
    if (locoControl.hasValidEngine()) {
      reset();
      return StartResult::AlreadySelected;
    }
    locoControl.reset();
    if (!locoControl.setLocoInfo(locoInfo)) {
      reset();
      return StartResult::Failed;
    }
  }

  phase = Phase::DownloadingFile;
  velocityKnown = false;
  directionKnown = false;
  started = millis();
  locoControl.requestLocoFile();
  return StartResult::Downloading;
}

void LocoSelection::noteVelocityReceived() {
  if (phase == Phase::SynchronizingState) {
    velocityKnown = true;
  }
}

void LocoSelection::noteDirectionReceived() {
  if (phase == Phase::SynchronizingState) {
    directionKnown = true;
  }
}

LocoSelection::LoopResult LocoSelection::loop(LocoControl& locoControl,
                                              application::model::InputState& inputState) {
  if (phase == Phase::Idle) {
    return LoopResult::Pending;
  }

  inputState.consumeEncoderPosition();
  inputState.resetAllEdges();

  const bool timedOut = millis() - started >= 15000;
  if (phase == Phase::DownloadingFile) {
    if (timedOut || (!locoControl.isDownloading() && !locoControl.hasValidEngine())) {
      RR32Can::RR32Can.AbortCurrentConfigRequest();
      locoControl.reset();
      reset();
      return LoopResult::Failed;
    }
    if (!locoControl.isDownloading() && locoControl.hasValidEngine()) {
      RR32Can::RR32Can.FinishCurrentConfigRequest();
      phase = Phase::SynchronizingState;
      lastRequest = millis();
      locoControl.requestLocoData();
    }
    return LoopResult::Pending;
  }

  if (timedOut) {
    RR32Can::RR32Can.AbortCurrentConfigRequest();
    locoControl.reset();
    reset();
    return LoopResult::Failed;
  }

  if (velocityKnown && directionKnown) {
    reset();
    return LoopResult::Succeeded;
  }

  // Re-request the state periodically in case a reply was lost on the bus.
  if (millis() - lastRequest >= 1000) {
    lastRequest = millis();
    locoControl.requestLocoData();
  }
  return LoopResult::Pending;
}

}  // namespace controller
}  // namespace application
