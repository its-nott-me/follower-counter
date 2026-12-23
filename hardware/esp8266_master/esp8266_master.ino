/*
 * ============================================================
 *  SPLIT-FLAP DISPLAY — ESP8266 MASTER
 *
 *  PIN MAP
 *  -------
 *  D1 (GPIO5) -> STM32 #1 RX1 (PA10)     [chain TX]
 *  D2 (GPIO4) <- STM32 #1 TX1 (PA9)      [chain RX]
 *  D3 (GPIO0) -> onboard/status LED
 *
 *  IMPORTANT: the chain uses SoftwareSerial on D1/D2, NOT the hardware
 *  Serial (GPIO1/GPIO3). Hardware Serial is the same wire as the USB
 *  debug console — sharing it with the STM32 link means every debug
 *  print also gets shoved down the wire to STM32 #1 and corrupts its
 *  packet parser. Keep them separate.
 *
 *  Auto-discovers however many STM32 boards are chained (no need to
 *  hardcode a board count — works the same whether you have 2 or 10).
 *  Clockwise-only rotation, 36 degrees per digit.
 * ============================================================
 */

#include <Arduino.h>
#include <SoftwareSerial.h>

// ==================== PIN DEFINITIONS ====================
#define CHAIN_RX_PIN     4      // D2 <- STM32 #1 TX
#define CHAIN_TX_PIN     5      // D1 -> STM32 #1 RX
#define PIN_LED          0      // D3 (LOW = ON, HIGH = OFF on most boards)

#define CHAIN_BAUD       9600   // must match every STM32 board

SoftwareSerial chain(CHAIN_RX_PIN, CHAIN_TX_PIN);

// ==================== COMMANDS ====================
#define CMD_DISCOVER     0x01
#define CMD_SET_DIGIT    0x02
#define CMD_GET_STATUS   0x03
#define CMD_HOME         0x04
#define CMD_CALIBRATE    0x05
#define CMD_ASSIGN_POS   0x06

// ==================== PACKET STRUCTURE ====================
#define PKT_START        0xAA
#define PKT_END          0x55
#define ACK              0xF6   // must NOT overlap 0x10-0x1F address range
#define NACK             0xF5

// ==================== DISCOVERY TIMING ====================
// Instead of one fixed delay (which has to be re-tuned every time you add
// boards), we listen until the line's been quiet for IDLE_GAP_MS, up to
// an overall cap. This scales automatically from 2 boards to 10+.
#define DISCOVERY_IDLE_GAP_MS   300
#define DISCOVERY_MAX_WAIT_MS   6000
#define CMD_ACK_TIMEOUT_MS      1500

// ==================== STRUCTURES ====================
struct SlaveInfo {
  uint8_t address;
  uint8_t position;
  uint8_t currentDigit;
};

// ==================== GLOBAL VARIABLES ====================
#define MAX_SLAVES 16
SlaveInfo slaves[MAX_SLAVES];
int slaveCount = 0;
bool systemReady = false;
String userInput = "";

// ==================== SETUP ====================
void setup() {
  Serial.begin(115200);   // USB debug console only
  delay(1000);

  chain.begin(CHAIN_BAUD); // STM32 daisy-chain link only

  printHeader();

  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);

  discoverSlaves();

  if (slaveCount > 0) {
    for (int i = 0; i < slaveCount; i++) {
      sendCommand(slaves[i].address, CMD_CALIBRATE, 0);
      delay(300);
      sendCommand(slaves[i].address, CMD_HOME, 0);
      delay(300);
      sendCommand(slaves[i].address, CMD_ASSIGN_POS, i + 1);
      delay(100);
    }

    systemReady = true;
    printReadyMessage();
  } else {
    Serial.println(F("\nERROR: No STM32 slaves found!"));
    Serial.println(F("  Check:"));
    Serial.println(F("  1. STM32 power (onboard LED blinking 3x on boot?)"));
    Serial.println(F("  2. Chain wiring: D1(TX)->board1 RX, D2(RX)<-board1 TX"));
    Serial.println(F("  3. Common GND between ESP and every STM32"));
    Serial.println(F("  4. Each STM32 has a unique MY_ADDRESS"));
    Serial.println(F("  5. Only the LAST board has IS_LAST_DEVICE = true"));
    blinkError(10, 200);
  }
}

// ==================== MAIN LOOP ====================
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
  Serial.println(F("\nDiscovering STM32 slaves..."));
  slaveCount = 0;

  while (chain.available()) chain.read();   // clear stale bytes

  sendPacket(CMD_DISCOVER, 0, 0);

  uint8_t found[MAX_SLAVES];
  int foundCount = 0;

  unsigned long start = millis();
  unsigned long lastByte = millis();

  while (millis() - lastByte < DISCOVERY_IDLE_GAP_MS &&
         millis() - start < DISCOVERY_MAX_WAIT_MS) {
    while (chain.available()) {
      uint8_t response = chain.read();
      lastByte = millis();

      if (response >= 0x10 && response <= 0x1F && foundCount < MAX_SLAVES) {
        // avoid double-counting if a byte gets echoed/retried
        bool dup = false;
        for (int i = 0; i < foundCount; i++) {
          if (found[i] == response) { dup = true; break; }
        }
        if (!dup) {
          found[foundCount++] = response;
          Serial.print(F("  Found at 0x"));
          if (response < 0x10) Serial.print("0");
          Serial.println(response, HEX);
        }
      }
    }
  }

  for (int i = 0; i < foundCount; i++) {
    slaves[slaveCount].address = found[i];
    slaves[slaveCount].position = i + 1;
    slaves[slaveCount].currentDigit = 0;
    slaveCount++;
  }

  Serial.print(F("\nTotal found: "));
  Serial.println(slaveCount);
}

// ==================== COMMUNICATION ====================
void sendPacket(uint8_t cmd, uint8_t addr, uint8_t data) {
  chain.write(PKT_START);
  chain.write(cmd);
  chain.write(addr);
  chain.write(data);
  chain.write(PKT_END);
}

bool sendCommand(uint8_t addr, uint8_t cmd, uint8_t data) {
  sendPacket(cmd, addr, data);

  unsigned long timeout = millis() + CMD_ACK_TIMEOUT_MS;
  while (millis() < timeout) {
    if (chain.available()) {
      uint8_t response = chain.read();
      if (response == ACK) return true;
      if (response == NACK) return false;
    }
    delay(5);
  }
  return false;   // timed out
}

// ==================== INPUT PROCESSING ====================
void processInput(String input) {
  for (int i = 0; i < input.length(); i++) {
    if (!isDigit(input.charAt(i))) {
      Serial.println(F("Error: Only digits 0-9 allowed"));
      blinkError(3, 200);
      return;
    }
  }

  if (input.length() > slaveCount) {
    Serial.print(F("Error: "));
    Serial.print(input.length());
    Serial.print(F(" digits need "));
    Serial.print(slaveCount);
    Serial.println(F(" slaves"));
    blinkError(15, 150);
    return;
  }

  Serial.print(F("\nDisplay: "));
  Serial.println(input);
  Serial.println(F("Position   Digit   Angle   Address"));

  // Rightmost input character = units = position 1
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
      bool ok = sendCommand(slaves[slaveIdx].address, CMD_SET_DIGIT, digit);
      slaves[slaveIdx].currentDigit = digit;

      printPositionName(posIndex + 1);
      Serial.print(F("   "));
      Serial.print(digit);
      Serial.print(F("     "));
      Serial.print(angle);
      Serial.print(F("deg   0x"));
      if (slaves[slaveIdx].address < 0x10) Serial.print("0");
      Serial.print(slaves[slaveIdx].address, HEX);
      Serial.println(ok ? "" : "   (no ACK!)");
    }
  }

  // Home any slaves not used by this input
  for (int i = 0; i < slaveCount; i++) {
    bool used = slaves[i].position <= (int)input.length();
    if (!used) {
      sendCommand(slaves[i].address, CMD_HOME, 0);
      slaves[i].currentDigit = 0;
    }
  }

  digitalWrite(PIN_LED, LOW);
  delay(300);
  digitalWrite(PIN_LED, HIGH);
  Serial.println(F("Display updated."));
}

// ==================== HELPERS ====================
void printPositionName(int pos) {
  switch (pos) {
    case 1: Serial.print(F("Units")); break;
    case 2: Serial.print(F("Tens")); break;
    case 3: Serial.print(F("Hundreds")); break;
    case 4: Serial.print(F("Thousands")); break;
    case 5: Serial.print(F("TenThousands")); break;
    case 6: Serial.print(F("HundredThousands")); break;
    default:
      Serial.print(F("Pos"));
      Serial.print(pos);
      break;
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
  Serial.println(F("\n=========================================="));
  Serial.println(F(" SPLIT-FLAP DISPLAY - DAISY CHAIN"));
  Serial.println(F(" Auto-Discover & Auto-Assign Positions"));
  Serial.println(F(" 36 deg/digit, clockwise-only"));
  Serial.println(F("=========================================="));
}

void printReadyMessage() {
  Serial.println(F("\nSystem Ready!"));
  Serial.print(F("  Slaves: "));
  for (int i = 0; i < slaveCount; i++) {
    Serial.print("0x");
    if (slaves[i].address < 0x10) Serial.print("0");
    Serial.print(slaves[i].address, HEX);
    Serial.print(" -> ");
    printPositionName(slaves[i].position);
    if (i < slaveCount - 1) Serial.print(", ");
  }
  Serial.println();
  Serial.println(F("\nEnter a number:"));
}
