#include <Arduino.h>
#include <TMP11x/TMP11x.h>
#include <TMP11x/Version.h>

// Inspect the linked library and the selected BOM model without a sensor.
void setup() {
  Serial.begin(115200);
  TMP11x::Capabilities caps{};
  if (TMP11x::getCapabilities(TMP11x::Model::TMP117, caps).ok()) {
    Serial.printf("TMP11x %s, TMP117 EEPROM words %u\n", TMP11x::version(),
                  static_cast<unsigned>(caps.eepromWordCount));
  }
}

void loop() {}
