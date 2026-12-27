#include "application/controller/SerialLocoList.h"

#include <Arduino.h>
#include <RR32Can/RR32Can.h>

namespace application {
namespace controller {

void SerialLocoList::begin(Sink output) {
  RR32Can::RR32Can.AbortCurrentConfigRequest();
  parser.reset();
  consumer.setStreamAborted();
  current.reset();
  sink = output;
  emitted = 0;
  complete = outputFailed = false;
  downloading = true;
  started = millis();
  parser.startStream(&consumer);
  RR32Can::RR32Can.RequestLokliste(&parser);
}

void SerialLocoList::emit() {
  if (current.isNameKnown()) {
    if (!sink || !sink(currentIndex, current.getName())) outputFailed = true;
    ++emitted;
    current.reset();
  }
}

RR32Can::LocomotiveShortInfo* SerialLocoList::getLokInfoShort(uint32_t index) {
  emit();
  currentIndex = index;
  return &current;
}

void SerialLocoList::loop() {
  if (!downloading) return;
  const bool timedOut = millis() - started >= 15000;
  if (timedOut || !parser.isProcessing()) {
    if (!timedOut && consumer.isStreamComplete()) emit();
    complete = !timedOut && consumer.isStreamComplete() && !outputFailed;
    RR32Can::RR32Can.FinishCurrentConfigRequest();
    downloading = false;
  }
}

}  // namespace controller
}  // namespace application
