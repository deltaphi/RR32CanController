#include "application/controller/SerialBridge.h"

#include <Arduino.h>
#include <RR32Can/RR32Can.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "application/controller/MasterControl.h"

namespace application {
namespace controller {

bool SerialBridge::submit(const Request& request) {
  std::lock_guard<std::mutex> lock(queueMutex);
  if (requestCount >= kRequestQueueSize) {
    return false;
  }
  requests[requestTail] = request;
  requestTail = (requestTail + 1) % kRequestQueueSize;
  ++requestCount;
  return true;
}

bool SerialBridge::takeReply(char* text, size_t size) {
  if (text == nullptr || size == 0) {
    return false;
  }
  std::lock_guard<std::mutex> lock(queueMutex);
  if (replyCount == 0) {
    return false;
  }
  snprintf(text, size, "%s", replies[replyHead].data());
  replyHead = (replyHead + 1) % kReplyQueueSize;
  --replyCount;
  return true;
}

bool SerialBridge::hasReplySpace(size_t count) {
  std::lock_guard<std::mutex> lock(queueMutex);
  return replyCount + count <= kReplyQueueSize;
}

bool SerialBridge::queueReply(const char* text) {
  std::lock_guard<std::mutex> lock(queueMutex);
  if (replyCount >= kReplyQueueSize) {
    return false;
  }
  snprintf(replies[replyTail].data(), kReplySize, "%s", text);
  replyTail = (replyTail + 1) % kReplyQueueSize;
  ++replyCount;
  return true;
}

bool SerialBridge::queueReplyf(const char* format, ...) {
  char text[kReplySize];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  return queueReply(text);
}

bool SerialBridge::popRequest(Request& request) {
  std::lock_guard<std::mutex> lock(queueMutex);
  if (requestCount == 0) {
    return false;
  }
  request = requests[requestHead];
  requestHead = (requestHead + 1) % kRequestQueueSize;
  --requestCount;
  return true;
}

void SerialBridge::emitCurrent() {
  if (current.isNameKnown()) {
    if (!queueReplyf("loco %lu \"%s\"", static_cast<unsigned long>(currentIndex),
                     current.getName())) {
      listOutputFailed = true;
    }
    ++emitted;
    current.reset();
  }
}

RR32Can::LocomotiveShortInfo* SerialBridge::getLokInfoShort(uint32_t index) {
  emitCurrent();
  currentIndex = index;
  return &current;
}

void SerialBridge::beginList(MasterControl& control) {
  control.setExternalConfigBusy(true);
  RR32Can::RR32Can.AbortCurrentConfigRequest();
  parser.reset();
  consumer.setStreamAborted();
  current.reset();
  emitted = 0;
  listSucceeded = false;
  listOutputFailed = false;
  listDownloading = true;
  listActive = true;
  listStarted = millis();
  parser.startStream(&consumer);
  RR32Can::RR32Can.RequestLokliste(&parser);
}

void SerialBridge::serviceList(MasterControl& control) {
  if (!listActive) {
    return;
  }
  if (listDownloading) {
    const bool timedOut = millis() - listStarted >= 15000;
    if (timedOut || !parser.isProcessing()) {
      if (!timedOut && consumer.isStreamComplete()) {
        emitCurrent();
      }
      listSucceeded = !timedOut && consumer.isStreamComplete() && !listOutputFailed;
      RR32Can::RR32Can.FinishCurrentConfigRequest();
      listDownloading = false;
    }
  }
  if (!listDownloading) {
    if (queueReplyf(
            "loco list %s: %lu entries%s", listSucceeded ? "complete" : "INCOMPLETE",
            static_cast<unsigned long>(emitted),
            listSucceeded ? "" : " (timeout, stream error or serial output overflow; retry)")) {
      listActive = false;
      control.setExternalConfigBusy(false);
    }
  }
}

void SerialBridge::serviceSelection(MasterControl& control) {
  if (selectionPending && control.getUIMode() != MasterControl::UIMode::LOCODOWNLOAD) {
    if (queueReply(control.activeLocomotive() != nullptr
                       ? "Locomotive selected and synchronized."
                       : "Selection failed; no locomotive selected.")) {
      selectionPending = false;
    }
  }
}

void SerialBridge::loop(MasterControl& control) {
  serviceList(control);
  serviceSelection(control);

  // Reserve output space before taking a command; never block encoder polling.
  if (!hasReplySpace(2)) {
    return;
  }
  Request request;
  if (!popRequest(request)) {
    return;
  }

  switch (request.operation) {
    case Operation::List:
      if (control.configBusy()) {
        queueReply("Busy downloading configuration; retry.");
      } else {
        queueReply("Downloading complete locomotive list (entries provisional until completion).");
        beginList(control);
      }
      break;
    case Operation::Select:
      if (control.configBusy()) {
        queueReply("Cannot select: configuration download busy.");
      } else if (control.selectLocomotive(request.name)) {
        selectionPending = true;
        queueReply("Downloading locomotive.");
      } else {
        queueReply("Cannot select locomotive.");
      }
      break;
  }
}

}  // namespace controller
}  // namespace application
