#include <HardwareSerial.h>
#include "BluetoothSerial.h"   // Bluetooth Classic for ESP32

HardwareSerial DwinSerial(1);
BluetoothSerial BT;  // Bluetooth object

// ---- SETTINGS ----
bool simulateData = true; // Set to false when connecting to inverter

// Mapping ADC pins to DWIN VP addresses
struct SensorMap {
  uint8_t adcPin;
  uint16_t vpAddr;
  uint16_t minVal;
  uint16_t maxVal;
  const char* name;
};

SensorMap sensors[] = {
  {34, 0x1004, 180, 240, "AC_in_V"},  
  {35, 0x1008, 45, 55,   "AC_freq"},  
  {32, 0x1006, 40, 60,   "Batt_V"},   
  {33, 0x1010, 180, 240, "AC_out_V"}, 
  {25, 0x1012, 45, 55,   "Out_freq"},
  {26, 0x1014, 80, 150,  "PV_V"},     
  {27, 0x1018, 100, 2000,"Watt"},     
  {14, 0x1024, 0, 100,   "Load_%"},  
  {12, 0x1016, 0, 50,    "Charge_A"} 
};

// ---- SEND TO DWIN ----
void sendToDwin(uint16_t address, uint16_t value) {
  uint8_t frame[8];
  frame[0] = 0x5A;
  frame[1] = 0xA5;
  frame[2] = 0x05;
  frame[3] = 0x82;
  frame[4] = address >> 8;
  frame[5] = address & 0xFF;
  frame[6] = value >> 8;
  frame[7] = value & 0xFF;
  
  DwinSerial.write(frame, sizeof(frame));

  Serial.print("Sent ");
  Serial.print(value);
  Serial.print(" to VP 0x");
  Serial.println(address, HEX);
}

// ---- READ FROM DWIN ----
uint16_t readFromDwin(uint16_t address) {
  uint8_t frame[7];
  frame[0] = 0x5A;
  frame[1] = 0xA5;
  frame[2] = 0x04;
  frame[3] = 0x83;
  frame[4] = address >> 8;
  frame[5] = address & 0xFF;
  frame[6] = 0x01; // Read 1 register
  
  DwinSerial.write(frame, sizeof(frame));

  // Wait for response
  delay(50);
  if (DwinSerial.available() >= 8) {
    uint8_t resp[8];
    DwinSerial.readBytes(resp, 8);
    uint16_t val = (resp[6] << 8) | resp[7];
    return val;
  }
  return 0xFFFF; // Error code
}

bool inverterOn = true; // Track inverter state

void setup() {
  Serial.begin(115200);
  DwinSerial.begin(115200, SERIAL_8N1, 16, 17); // RX=16, TX=17
  delay(1000);

  // Init pins
  for (int i = 0; i < sizeof(sensors) / sizeof(sensors[0]); i++) {
    pinMode(sensors[i].adcPin, INPUT);
  }

  // Bluetooth Init
  if (!BT.begin("ESP32_Inverter")) {  
    Serial.println("BT init failed!");
  } else {
    Serial.println("Bluetooth started: ESP32_Inverter");
  }

  // Example: Set ON at startup
  sendToDwin(0x1002, 1);
}

void loop() {
  String jsonData = "{";

  // Update all sensors
  for (int i = 0; i < sizeof(sensors) / sizeof(sensors[0]); i++) {
    uint16_t value;
    if (simulateData) {
      // Generate random within range
      value = random(sensors[i].minVal, sensors[i].maxVal + 1);
    } else {
      // Read actual ADC value (scaled)
      int raw = analogRead(sensors[i].adcPin);
      value = map(raw, 0, 4095, sensors[i].minVal, sensors[i].maxVal);
    }
    sendToDwin(sensors[i].vpAddr, value);

    // Add to JSON string
    jsonData += "\"" + String(sensors[i].name) + "\":" + String(value);
    if (i < (sizeof(sensors) / sizeof(sensors[0]) - 1)) jsonData += ",";
  }
  jsonData += "}";

  // Send JSON to Serial and Bluetooth
  Serial.println(jsonData);
  BT.println(jsonData);

  // Read ON/OFF status from VP 0x2000
  uint16_t onOff = readFromDwin(0x2000);
  if (onOff != 0xFFFF) {
    Serial.print("ON/OFF status: ");
    Serial.println(onOff);
    BT.print("ON_OFF:");
    BT.println(onOff);
  }

  // --- Handle incoming Bluetooth commands ---
  if (BT.available()) {
    String cmd = BT.readStringUntil('\n');
    cmd.trim();
    if (cmd == "TURN_ON") {
      inverterOn = true;
      sendToDwin(0x1002, 1); // Example: set ON
      BT.println("ON_OFF:1");
    } else if (cmd == "TURN_OFF") {
      inverterOn = false;
      sendToDwin(0x1002, 0); // Example: set OFF
      BT.println("ON_OFF:0");
    }
  }

  delay(1000); // Update every 1s
}
