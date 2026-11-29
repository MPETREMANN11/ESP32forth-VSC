#include <Arduino.h>

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("Flash: %u octets, heap libre: %u, plus gros bloc: %u\n",
                ESP.getFlashChipSize(), ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void loop() {
  Serial.println("tick");
  delay(1000);
}
