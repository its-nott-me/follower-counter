/*
 * ESP8266 MASTER – with SoftwareSerial for STM32 communication
 * Pins:
 *   D1 (GPIO5) -> TX to STM32 RX (PA10)
 *   D2 (GPIO4) -> RX from STM32 TX (PA9)
 *   D3 (GPIO0) -> LED (LOW=ON)
 * Debug output via USB Serial (Serial)
 */

#include <SoftwareSerial.h>

// ==================== PIN DEFINITIONS ====================
#define PIN_LED         0       // GPIO0 (D3)
#define PIN_STM32_TX    5       // GPIO5 (D1) – connect to STM32 RX
#define PIN_STM32_RX    4       // GPIO4 (D2) – connect to STM32 TX

SoftwareSerial stm32Serial(PIN_STM32_RX, PIN_STM32_TX); // RX, TX

// ==================== COMMANDS ====================
#define CMD_DISCOVER     0x01
#define CMD_SET_DIGIT    0x02
#define CMD_GET_STATUS   0x03
#define CMD_HOME         0x04
#define CMD_CALIBRATE    0x05
#define CMD_ASSIGN_POS   0x06

#define PKT_START        0xAA
#define PKT_END          0x55
#define ACK              0x06
#define NACK             0x15

// ==================== STRUCTURES ====================
struct SlaveInfo {
  uint8_t address;
  uint8_t position;
  uint8_t currentDigit;
  bool active;
};

SlaveInfo slaves[16];
int slaveCount = 0;
bool systemReady = false;
String userInput = "";

// ==================== SETUP ====================
void setup() {
  Serial.begin(115200);          // Debug only
  stm32Serial.begin(115200);     // Communication with STM32s
  
  delay(1000);
  printHeader();
  
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  
  discoverSlaves();
  
  if (slaveCount > 0) {
    for (int i = 0; i < slaveCount; i++) {
      sendCommand(slaves[i].address, CMD_CALIBRATE, 0);
      delay(500);
      sendCommand(slaves[i].address, CMD_HOME, 0);
      delay(500);
      sendCommand(slaves[i].address, CMD_ASSIGN_POS, i + 1);
      delay(100);
    }
    systemReady = true;
    printReadyMessage();
  } else {
    Serial.println(F("\n❌ ERROR: No STM32 slaves found!"));
    blinkError(10, 200);
  }
}

// ==================== LOOP ====================
void loop() {
  if (systemReady && Serial.available()) {
    userInput = Serial.readStringUntil('\n');
    userInput.trim();
    if (userInput.length() > 0) {
      processInput(userInput);
    }
  }
  delay(50);
}

// ==================== DISCOVERY ====================
void discoverSlaves() {
  Serial.println(F("\n🔍 Discovering STM32 slaves..."));
  slaveCount = 0;
  
  // Flush any pending data
  while (stm32Serial.available()) stm32Serial.read();
  
  // Send discovery packet
  sendPacket(CMD_DISCOVER, 0, 0);
  
  // Wait for responses
  delay(1500);
  
  uint8_t found[16];
  int foundCount = 0;
  
  while (stm32Serial.available()) {
    uint8_t response = stm32Serial.read();
    if (response >= 0x10 && response <= 0x1F) {
      found[foundCount++] = response;
      Serial.print(F("   ✅ Found at 0x"));
      if (response < 0x10) Serial.print("0");
      Serial.println(response, HEX);
    }
  }
  
  for (int i = 0; i < foundCount && i < 16; i++) {
    slaves[slaveCount].address = found[i];
    slaves[slaveCount].position = i + 1;
    slaves[slaveCount].currentDigit = 0;
    slaves[slaveCount].active = true;
    slaveCount++;
  }
  
  Serial.print(F("\n📊 Total found: "));
  Serial.println(slaveCount);
}

// ==================== COMMUNICATION ====================
void sendPacket(uint8_t cmd, uint8_t addr, uint8_t data) {
  stm32Serial.write(PKT_START);
  stm32Serial.write(cmd);
  stm32Serial.write(addr);
  stm32Serial.write(data);
  stm32Serial.write(PKT_END);
}

bool sendCommand(uint8_t addr, uint8_t cmd, uint8_t data) {
  sendPacket(cmd, addr, data);
  unsigned long timeout = millis() + 1000;
  while (millis() < timeout) {
    if (stm32Serial.available()) {
      uint8_t response = stm32Serial.read();
      if (response == ACK) return true;
    }
    delay(10);
  }
  return false;
}

// ==================== INPUT PROCESSING (unchanged) ====================
void processInput(String input) {
  for (int i = 0; i < input.length(); i++) {
    if (!isDigit(input.charAt(i))) {
      Serial.println(F("❌ Error: Only digits 0-9 allowed"));
      blinkError(3, 200);
      return;
    }
  }
  if (input.length() > slaveCount) {
    Serial.print(F("❌ Error: ")); Serial.print(input.length());
    Serial.print(F(" digits need ")); Serial.print(slaveCount);
    Serial.println(F(" slaves"));
    blinkError(15, 150);
    return;
  }
  
  Serial.println(F("\n┌─────────────────────────────────────────────────────┐"));
  Serial.print(F("│ Display: "));
  for (int i = 0; i < input.length(); i++) {
    Serial.print(input.charAt(i));
    if (i < input.length() - 1) Serial.print(" ");
  }
  Serial.println(F("                              │"));
  Serial.println(F("├──────────┬───────────┬───────────┬─────────────────┤"));
  Serial.println(F("│ Position │  Digit    │  Angle    │  Address        │"));
  Serial.println(F("├──────────┼───────────┼───────────┼─────────────────┤"));
  
  for (int i = 0; i < input.length(); i++) {
    int posIndex = input.length() - i - 1;
    uint8_t digit = input.charAt(i) - '0';
    int angle = digit * 36;
    int slaveIdx = -1;
    for (int j = 0; j < slaveCount; j++) {
      if (slaves[j].position == posIndex + 1) {
        slaveIdx = j;
        break;
      }
    }
    if (slaveIdx >= 0) {
      sendCommand(slaves[slaveIdx].address, CMD_SET_DIGIT, digit);
      slaves[slaveIdx].currentDigit = digit;
      Serial.print(F("│   "));
      printPositionName(posIndex + 1);
      Serial.print(F(" │     "));
      Serial.print(digit);
      Serial.print(F("     │   "));
      if (angle < 100) Serial.print(" ");
      if (angle < 10) Serial.print(" ");
      Serial.print(angle);
      Serial.print(F("°   │   0x"));
      if (slaves[slaveIdx].address < 0x10) Serial.print("0");
      Serial.print(slaves[slaveIdx].address, HEX);
      Serial.println(F("       │"));
      delay(600);
    }
  }
  
  for (int i = 0; i < slaveCount; i++) {
    bool used = false;
    for (int j = 0; j < input.length(); j++) {
      if (slaves[i].position == j + 1) { used = true; break; }
    }
    if (!used) {
      sendCommand(slaves[i].address, CMD_HOME, 0);
      slaves[i].currentDigit = 0;
      Serial.print(F("│   "));
      printPositionName(slaves[i].position);
      Serial.print(F(" │  HOME   │   0°   │   0x"));
      if (slaves[i].address < 0x10) Serial.print("0");
      Serial.print(slaves[i].address, HEX);
      Serial.println(F("       │"));
      delay(300);
    }
  }
  
  Serial.println(F("└──────────┴───────────┴───────────┴─────────────────┘"));
  digitalWrite(PIN_LED, LOW);
  delay(300);
  digitalWrite(PIN_LED, HIGH);
  Serial.println(F("✅ Display updated!"));
  Serial.println();
}

// ==================== HELPERS ====================
void printPositionName(int pos) {
  switch(pos) {
    case 1:  Serial.print("Units   "); break;
    case 2:  Serial.print("Tens    "); break;
    case 3:  Serial.print("Hundreds"); break;
    case 4:  Serial.print("Thousands"); break;
    case 5:  Serial.print("T.Thousands"); break;
    case 6:  Serial.print("H.Thousands"); break;
    default: Serial.print("Pos "); Serial.print(pos); break;
  }
}

void blinkError(int times, int delayMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(PIN_LED, LOW);
    delay(delayMs);
    digitalWrite(PIN_LED, HIGH);
    if (i < times - 1) delay(delayMs);
  }
}

void printHeader() {
  Serial.println(F("\n╔═══════════════════════════════════════════════════════╗"));
  Serial.println(F("║       SPLIT FLIP DISPLAY - DAISY CHAIN              ║"));
  Serial.println(F("║       Auto-Discover & Auto-Assign Positions          ║"));
  Serial.println(F("║       36° per digit - Clockwise Only                 ║"));
  Serial.println(F("╚═══════════════════════════════════════════════════════╝"));
}

void printReadyMessage() {
  Serial.println(F("\n✅ System Ready!"));
  Serial.print(F("   Slaves: "));
  for (int i = 0; i < slaveCount; i++) {
    Serial.print("0x");
    if (slaves[i].address < 0x10) Serial.print("0");
    Serial.print(slaves[i].address, HEX);
    Serial.print(" → ");
    printPositionName(slaves[i].position);
    if (i < slaveCount - 1) Serial.print(", ");
  }
  Serial.println();
  Serial.println(F("   Each digit = 36° clockwise"));
  Serial.println(F("\n💡 Enter a number:"));
}