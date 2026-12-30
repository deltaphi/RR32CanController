#include "application/ConsoleApplications/loco.h"

#include "esp_console.h"

#include <cstdio>
#include <cstring>

#include "RR32Can/Constants.h"

namespace application {
namespace ConsoleApplications {
namespace Loco {

static application::controller::SerialBridge* serialBridge;

static const char* programName = "loco";

void Setup(application::controller::SerialBridge& bridge) {
  serialBridge = &bridge;

  esp_console_cmd_t locoCommand{
    command : programName,
    help : "Inspect or select locomotives",
    hint : nullptr,
    func : LocoMain,
    argtable : nullptr
  };
  ESP_ERROR_CHECK(esp_console_cmd_register(&locoCommand));
}

int LocoMain(int argc, char** argv) {
  application::controller::SerialBridge::Request request{};
  bool valid = false;

  if (argc == 2 && strcmp(argv[1], "list") == 0) {
    request.operation = application::controller::SerialBridge::Operation::List;
    valid = true;
  } else if (argc == 3 && strcmp(argv[1], "select") == 0 && argv[2] != nullptr &&
             strlen(argv[2]) > 0 && strlen(argv[2]) <= RR32Can::kEngineNameLength) {
    request.operation = application::controller::SerialBridge::Operation::Select;
    strncpy(request.name, argv[2], RR32Can::kEngineNameLength);
    request.name[RR32Can::kEngineNameLength] = '\0';
    valid = true;
  }

  if (!valid) {
    printf("Usage: loco list | loco select \"Engine name\"\n");
    return -1;
  }

  if (!serialBridge->submit(request)) {
    printf("Command queue full; retry.\n");
    return 1;
  }
  printf("Queued (results follow asynchronously).\n");
  return 0;
}

}  // namespace Loco
}  // namespace ConsoleApplications
}  // namespace application
