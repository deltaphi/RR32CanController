#include "hal/LocoConsole.h"

#include <RR32Can/RR32Can.h>
#include <esp_console.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <cstdlib>
#include <cstring>

namespace hal {
namespace {
enum class Operation { List, Select, Save, Forget, Default, Stop, Direction, Function,
                       TrackGo, TrackStop, Status, Feedback };
struct Request {
  Operation operation;
  char name[RR32Can::kEngineNameLength + 1]{};
  unsigned int value = 0;
  bool on = false;
};
struct Reply { char text[160]; };
QueueHandle_t requests = nullptr;
QueueHandle_t replies = nullptr;

bool reply(const char* text) {
  Reply message{};
  snprintf(message.text, sizeof(message.text), "%s", text);
  return xQueueSend(replies, &message, 0) == pdTRUE;
}

void outputTask(void*) {
  Reply message;
  while (true) {
    if (xQueueReceive(replies, &message, portMAX_DELAY) == pdTRUE) puts(message.text);
  }
}

bool listEntry(uint32_t index, const char* name) {
  char text[160];
  snprintf(text, sizeof(text), "loco %lu \"%s\"", static_cast<unsigned long>(index), name);
  return reply(text);
}

int command(int argc, char** argv) {
  Request request{};
  bool valid = true;
  if (!strcmp(argv[0], "loco")) {
    if (argc == 2 && !strcmp(argv[1], "list")) request.operation = Operation::List;
    else if (argc == 2 && !strcmp(argv[1], "save")) request.operation = Operation::Save;
    else if (argc == 2 && !strcmp(argv[1], "forget")) request.operation = Operation::Forget;
    else if (argc == 2 && !strcmp(argv[1], "default")) request.operation = Operation::Default;
    else if (argc == 2 && !strcmp(argv[1], "stop")) request.operation = Operation::Stop;
    else if (argc == 3 && !strcmp(argv[1], "select") && strlen(argv[2]) > 0 &&
             strlen(argv[2]) <= RR32Can::kEngineNameLength) {
      request.operation = Operation::Select;
      strcpy(request.name, argv[2]);
    } else if (argc == 3 && !strcmp(argv[1], "direction") &&
               (!strcmp(argv[2], "forward") || !strcmp(argv[2], "reverse"))) {
      request.operation = Operation::Direction;
      request.on = !strcmp(argv[2], "forward");
    } else if (argc == 4 && !strcmp(argv[1], "function") &&
               (!strcmp(argv[3], "on") || !strcmp(argv[3], "off"))) {
      char* end;
      const unsigned long value = strtoul(argv[2], &end, 10);
      valid = *argv[2] && !*end && value < sizeof(RR32Can::FunctionBits_t) * 8;
      request.operation = Operation::Function;
      request.value = value;
      request.on = !strcmp(argv[3], "on");
    } else valid = false;
  } else if (!strcmp(argv[0], "track") && argc == 2 &&
             (!strcmp(argv[1], "go") || !strcmp(argv[1], "stop"))) {
    request.operation = !strcmp(argv[1], "go") ? Operation::TrackGo : Operation::TrackStop;
  } else if (!strcmp(argv[0], "status") && argc == 1) {
    request.operation = Operation::Status;
  } else if (!strcmp(argv[0], "feedback") && argc == 2 &&
             (!strcmp(argv[1], "off") || !strcmp(argv[1], "changes"))) {
    request.operation = Operation::Feedback;
    request.on = !strcmp(argv[1], "changes");
  } else valid = false;
  if (!valid) {
    puts("Usage: loco list|select \"Name\"|save|forget|default|stop|direction forward|reverse|function N on|off");
    puts("       track go|stop; status; feedback off|changes");
    return ESP_ERR_INVALID_ARG;
  }
  if (xQueueSend(requests, &request, 0) != pdTRUE) {
    puts("Command queue full; retry.");
    return ESP_FAIL;
  }
  puts("Queued (results follow asynchronously).");
  return ESP_OK;
}
}  // namespace

void LocoConsole::begin(application::controller::MasterControl& master) {
  control = &master;
  requests = xQueueCreate(8, sizeof(Request));
  replies = xQueueCreate(64, sizeof(Reply));
  ESP_ERROR_CHECK(requests && replies ? ESP_OK : ESP_ERR_NO_MEM);
  ESP_ERROR_CHECK(xTaskCreate(outputTask, "LocoOutput", 4096, nullptr, 1, nullptr) == pdPASS
                      ? ESP_OK : ESP_ERR_NO_MEM);
  for (const char* name : {"loco", "track", "status", "feedback"}) {
    esp_console_cmd_t cmd{};
    cmd.command = name;
    cmd.help = "Locomotive control: loco list/select/save/forget/default/stop/direction/function; "
               "track go/stop; status; feedback off/changes";
    cmd.func = command;
    ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
  }
  char name[RR32Can::kEngineNameLength + 1];
  if (!storage.begin() || !storage.load(name)) {
    reply("Cannot load startup default (storage unavailable or invalid record).");
  } else if (*name) {
    selectionPending = control->selectLocomotive(name);
    reply("Resolving stored startup locomotive.");
  }
}

void LocoConsole::status(char* text, size_t size) {
  auto* loco = control->activeLocomotive();
  if (!loco) {
    snprintf(text, size, "state=%s track=%s",
             control->getUIMode() == application::controller::MasterControl::UIMode::LOCODOWNLOAD
                 ? "loading" : "idle",
             control->getDisplayModel().getSystemOn() ? "on" : "off");
  } else {
    snprintf(text, size, "loco=\"%s\" speed=%u direction=%u functions=0x%lx track=%s",
             loco->getName(), static_cast<unsigned>(loco->getVelocity()),
             static_cast<unsigned>(loco->getDirection()),
             static_cast<unsigned long>(loco->getFunctionBits()),
             control->getDisplayModel().getSystemOn() ? "on" : "off");
  }
}

void LocoConsole::loop() {
  list.loop();
  if (listing && !list.busy()) {
    char text[160];
    snprintf(text, sizeof(text), "loco list %s: %lu entries%s",
             list.succeeded() ? "complete" : "INCOMPLETE",
             static_cast<unsigned long>(list.count()),
             list.succeeded() ? "" : " (timeout, stream error or serial output overflow; retry)");
    if (reply(text)) {
      listing = false;
      control->setExternalConfigBusy(false);
    }
  }
  if (selectionPending &&
      control->getUIMode() != application::controller::MasterControl::UIMode::LOCODOWNLOAD) {
    if (reply(control->activeLocomotive() ? "Locomotive selected and synchronized."
                                        : "Selection failed; saved default retained.")) {
      selectionPending = false;
    }
  }

  // Reserve output space before taking a command; never block encoder polling.
  Request request;
  if (uxQueueSpacesAvailable(replies) >= 2 && xQueueReceive(requests, &request, 0) == pdTRUE) {
    char text[160]{};
    char name[RR32Can::kEngineNameLength + 1]{};
    bool ok = false;
    switch (request.operation) {
      case Operation::List:
        if (control->configBusy()) reply("Busy downloading configuration; retry.");
        else {
          control->setExternalConfigBusy(true);
          listing = true;
          reply("Downloading complete locomotive list (entries provisional until completion).");
          list.begin(listEntry);
        }
        break;
      case Operation::Select:
        ok = control->selectLocomotive(request.name);
        if (ok) selectionPending = true;
        reply(ok ? "Downloading locomotive." : "Cannot select: configuration download busy.");
        break;
      case Operation::Save:
        if (auto* loco = control->activeLocomotive()) ok = storage.save(loco->getName());
        reply(ok ? "Startup default saved." : "Save failed: select a locomotive first or check storage.");
        break;
      case Operation::Forget:
        reply(storage.forget() ? "Startup default deleted; active selection unchanged."
                               : "Delete failed; check storage.");
        break;
      case Operation::Default:
        if (!storage.load(name)) reply("Cannot read startup default.");
        else {
          snprintf(text, sizeof(text), "Startup default: %s", *name ? name : "(none)");
          reply(text);
        }
        break;
      case Operation::Stop:
        reply(control->stopLocomotive() ? "Stop sent." : "No active locomotive.");
        break;
      case Operation::Direction:
        ok = control->setDirection(request.on ? RR32Can::EngineDirection::FORWARD
                                             : RR32Can::EngineDirection::REVERSE);
        reply(ok ? "Stop and direction commands sent." : "No active locomotive.");
        break;
      case Operation::Function:
        ok = control->setFunction(request.value, request.on);
        reply(ok ? "Function command sent." : "No active locomotive.");
        break;
      case Operation::TrackGo:
        RR32Can::RR32Can.SendSystemGo();
        reply("Track go sent.");
        break;
      case Operation::TrackStop:
        RR32Can::RR32Can.SendSystemStop();
        reply("Track stop sent.");
        break;
      case Operation::Status:
        status(text, sizeof(text));
        reply(text);
        break;
      case Operation::Feedback:
        feedback = request.on;
        previousStatus[0] = '\0';
        reply(feedback ? "Change feedback enabled." : "Change feedback disabled.");
        break;
    }
  }
  if (feedback && millis() - lastFeedback >= 250) {
    char text[160];
    status(text, sizeof(text));
    if (strcmp(text, previousStatus) && reply(text)) strcpy(previousStatus, text);
    lastFeedback = millis();
  }
}

}  // namespace hal
