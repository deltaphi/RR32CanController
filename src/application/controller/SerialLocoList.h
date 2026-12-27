#ifndef APPLICATION_CONTROLLER_SERIALLOCOLIST_H
#define APPLICATION_CONTROLLER_SERIALLOCOLIST_H

#include <RR32CanEngineDb/LoklisteConsumer.h>
#include <RR32CanEngineDb/util/ConfigDataStreamParser.h>

namespace application {
namespace controller {

// Streams names without a fixed locomotive-count limit or sparse-index allocation.
// The sink must be nonblocking and report output backpressure.
class SerialLocoList : public RR32Can::LokListeConsumerCallback {
 public:
  using Sink = bool (*)(uint32_t index, const char* name);
  void begin(Sink sink);
  void loop();
  bool busy() const { return downloading; }
  bool succeeded() const { return complete; }
  uint32_t count() const { return emitted; }
  RR32Can::LocomotiveShortInfo* getLokInfoShort(uint32_t index) override;

 private:
  void emit();
  RR32Can::LocomotiveShortInfo current;
  RR32Can::LoklisteConsumer consumer{*this};
  RR32Can::ConfigDataStreamParser parser{};
  Sink sink = nullptr;
  uint32_t currentIndex = 0;
  uint32_t emitted = 0;
  unsigned long started = 0;
  bool downloading = false;
  bool complete = false;
  bool outputFailed = false;
};

}  // namespace controller
}  // namespace application
#endif
