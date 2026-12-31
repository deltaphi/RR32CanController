#ifndef __APPLICATION__CONTROLLER__SERIALBRIDGE_H__
#define __APPLICATION__CONTROLLER__SERIALBRIDGE_H__

#include <array>
#include <cstddef>
#include <mutex>

#include <RR32Can/Locomotive.h>
#include <RR32CanEngineDb/LoklisteConsumer.h>
#include <RR32CanEngineDb/util/ConfigDataStreamParser.h>

namespace application {
namespace controller {

class MasterControl;

/*
 * \brief Bridges serial-originated requests into main-loop controller work.
 *
 * Requests are copied from the console task into a bounded queue. They are
 * executed by loop() on the Arduino main task, and results are made available
 * to the console's output task through a bounded reply queue.
 */
class SerialBridge : public RR32Can::LokListeConsumerCallback {
 public:
  enum class Operation { List, Select };

  struct Request {
    Operation operation = Operation::List;
    char name[RR32Can::kEngineNameLength + 1]{};
  };

  bool submit(const Request& request);
  void loop(MasterControl& control);
  bool takeReply(char* text, size_t size);

  RR32Can::LocomotiveShortInfo* getLokInfoShort(uint32_t index) override;

 private:
  static constexpr size_t kRequestQueueSize = 8;
  static constexpr size_t kReplyQueueSize = 64;
  static constexpr size_t kReplySize = 160;

  bool hasReplySpace(size_t count);
  bool queueReply(const char* text);
  bool queueReplyf(const char* format, ...);
  bool popRequest(Request& request);

  void beginList(MasterControl& control);
  void serviceList(MasterControl& control);
  void emitCurrent();
  void serviceSelection(MasterControl& control);

  std::mutex queueMutex;
  std::array<Request, kRequestQueueSize> requests{};
  size_t requestHead = 0;
  size_t requestTail = 0;
  size_t requestCount = 0;
  std::array<std::array<char, kReplySize>, kReplyQueueSize> replies{};
  size_t replyHead = 0;
  size_t replyTail = 0;
  size_t replyCount = 0;

  RR32Can::LocomotiveShortInfo current;
  RR32Can::LoklisteConsumer consumer{*this};
  RR32Can::ConfigDataStreamParser parser{};
  uint32_t currentIndex = 0;
  uint32_t emitted = 0;
  unsigned long listStarted = 0;
  bool listActive = false;
  bool listDownloading = false;
  bool listSucceeded = false;
  bool listOutputFailed = false;
  bool selectionPending = false;
};

}  // namespace controller
}  // namespace application

#endif  // __APPLICATION__CONTROLLER__SERIALBRIDGE_H__
