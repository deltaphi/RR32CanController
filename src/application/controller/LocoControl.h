#ifndef __APPLICATION__CONTROLLER__LOCOCONTROL_H__
#define __APPLICATION__CONTROLLER__LOCOCONTROL_H__

#include <RR32Can/Locomotive.h>
#include <RR32CanEngineDb/LocoConsumer.h>
#include <RR32CanEngineDb/util/ConfigDataStreamParser.h>
#include "application/model/DisplayModel.h"
#include "application/model/InputState.h"

#include <cstring>

namespace application {
namespace controller {

class MasterControl;

/*
 * \brief Class LocoControl
 */
class LocoControl {
 public:
  void begin();
  void loop(application::model::InputState& inputState, MasterControl& masterControl);
  void reset();

  /**
   * \brief Set the contained loco info to the given loco.
   *
   * Checks whether the name of the engine is different.
   * If the name is not different, no change is made.
   *
   * \return true if the loco was updated, false otherwise.
   */
  bool setLocoInfo(const RR32Can::LocomotiveShortInfo& locoInfo);

  /**
   * \brief Given the name is known, request the "lokomotive" information from
   * the master.
   */
  void requestLocoFile();
  bool isDownloading() const { return locoDataParser.isProcessing(); }

  /**
   * \brief Given the UID is known, request control status info (speed,
   * direction, functions) from the master.
   */
  void requestLocoData();

  bool hasValidEngine() const { return loco.isFullDetailsKnown(); }

  void enterLocoControl(application::model::InputState& inputState) {
    inputState.loadEncoderPosition(loco.getVelocity());
  }

  // Update the display text on a state change
  void updateDisplayOnce(application::model::DisplayModel& displayManager);

  // Update loco-related non-text display assets
  void updateDisplayLoop(application::model::DisplayModel& displayManager);

  // Update the engine velocity and set the encoder appropriately.
  void setReceivedVelocity(RR32Can::Velocity_t velocity, MasterControl& uiControl);

  // Get outside access to the engine. Don't set the velocity this way!
  RR32Can::Locomotive& getLoco() { return loco; }

 private:
  void checkEncoder(application::model::InputState& inputState);

  RR32Can::Locomotive loco;

  class LocoDataConsumer : public RR32Can::LocoConsumer {
   public:
    void setEngine(RR32Can::Locomotive* engine) {
      invalid = false;
      RR32Can::LocoConsumer::setEngine(engine);
    }
    void consumeConfigData(RR32Can::BufferManager& section, RR32Can::BufferManager& key,
                           RR32Can::BufferManager& value) override {
      if (section.length() == 5 && memcmp(section.data(), "ERROR", 5) == 0) {
        invalid = true;
      }
      RR32Can::LocoConsumer::consumeConfigData(section, key, value);
      if (getEngine() != nullptr && key.length() == 3 && memcmp(key.data(), "typ", 3) == 0) {
        // Config values are length-delimited; make sure the protocol string is
        // null-terminated and contains no trailing buffer garbage.
        char protocol[RR32Can::Locomotive::kProtocolNameMaxLength] = {};
        const size_t maxLen = sizeof(protocol) - 1;
        const size_t len = value.length() < maxLen ? value.length() : maxLen;
        for (size_t i = 0; i < len; ++i) {
          const unsigned char c = static_cast<unsigned char>(value.data()[i]);
          const bool alnum = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                             (c >= 'a' && c <= 'z');
          if (!alnum) {
            break;
          }
          protocol[i] = static_cast<char>(c);
        }
        getEngine()->setProtocolString(protocol);
      }
    }
    void setStreamComplete() override {
      if (!invalid && getEngine()) {
        RR32Can::LocoConsumer::setStreamComplete();
      } else {
        setStreamAborted();
      }
    }

   private:
    bool invalid = false;
  };
  LocoDataConsumer locoDataConsumer{};
  RR32Can::ConfigDataStreamParser locoDataParser{};
};

}  // namespace controller
}  // namespace application

#endif  // __APPLICATION__CONTROLLER__LOCOCONTROL_H__
