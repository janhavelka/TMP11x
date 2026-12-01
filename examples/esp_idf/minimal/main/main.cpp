#include <TMP11x/Version.h>
#include "FirmwareRevision.h"

#include <cstdio>

extern "C" void app_main() {
  std::printf("TMP11x %s source=%s\n", TMP11x::version(), TMP11X_SOURCE_REVISION);
}
