/*
 * STM32 SLAVE – Daisy‑Chain using SoftwareSerial for downstream
 * Address: 0x10, 0x11, 0x12, ...
 * 
 * Serial1 (hardware) – to previous device / ESP
 *   PA9(TX), PA10(RX)
 * 
 * SoftwareSerial (downstream) – to next device
 *   PA2(TX), PA3(RX)
 * 
 * Motor: PA0, PA1, PA4, PA5
 * LED:   PC13 (active‑low)
 */

#include <Arduino.h>
#include <SoftwareSerial.h>

// ==================== CONFIGURATION ====================
#define MY_ADDRESS      0x10      // CHANGE per board

// ==================== MOTOR PINS ====================
#define PIN_M1           PA0
#define PIN_M2           PA1
#define PIN_M3           PA4
#define PIN_M4           PA5

// ==================== MOTOR SETTINGS ====================
#define STEPS_PER_DIGIT  205

// ==================== COMMANDS ====================
#define CMD_DISCOVER     0x01
#define CMD_SET_DIGIT    0x02
#define CMD_GET_STATUS   0x03
#define CMD_HOME         0x04
#define CMD_CALIBRATE    0x05
#define CMD_ASSIGN_POS   0x06

// ==================== PACKET ====================
#define PKT_START        0xAA
#define PKT_END          0x55
#define ACK              0x06
#define NACK             0x15

// ==================== GLOBALS ====================
int currentDigit = 0;
int targetDigit = 0;
bool isMoving = false;
bool isCalibrated = false;
int assignedPosition = 0;

// Step sequence for 28BYJ-48 (clockwise)
const uint8_t stepSeq[8][4] = {
  {1,0,0,0}, {1,1,0,0}, {0,1,0,0}, {0,1,1,0},
  {0,0,1,0}, {0,0,1,1}, {0,0,0,1}, {1,0,0,1}
};
int stepIndex = 0;

// Packet buffer
uint8_t pktBuffer[5];
int pktIndex = 0;

// ==================== SoftwareSerial for downstream ====================
SoftwareSerial nextSerial(PA3, PA2);   // RX, TX (to next device)

// ==================== SETUP ====================
void setup() {
  // Motor pins
  pinMode(PIN_M1, OUTPUT); pinMode(PIN_M2, OUTPUT);
  pinMode(PIN_M3, OUTPUT); pinMode(PIN_M4, OUTPUT);
  motorOff();

  // Serial1 – to previous device / ESP (hardware)
  Serial1.begin(115200);

  // SoftwareSerial – to next device
  nextSerial.begin(115200);

  // LED blink – confirm alive
  pinMode(PC13, OUTPUT);
  for (int i = 0; i < 3; i++) {
    digitalWrite(PC13, LOW);
    delay(100);
    digitalWrite(PC13, HIGH);
    delay(100);
  }

  calibrateMotor();
  homeMotor();
}

// ==================== MAIN LOOP ====================
void loop() {
  if (isMoving) {
    moveToTarget();
  }

  checkSerial1();   // from previous device (ESP or upstream)
  checkNextSerial();// from next device

  delay(1);
}

// ==================== SERIAL HANDLING ====================
void checkSerial1() {
  while (Serial1.available()) {
    uint8_t byte = Serial1.read();
    handleByte(byte, true);
  }
}

void checkNextSerial() {
  while (nextSerial.available()) {
    // Forward everything from next device to previous
    Serial1.write(nextSerial.read());
  }
}

void handleByte(uint8_t byte, bool fromPrevious) {
  if (pktIndex == 0 && byte != PKT_START) return;

  pktBuffer[pktIndex++] = byte;

  if (pktIndex == 5 && byte == PKT_END) {
    processPacket(pktBuffer[1], pktBuffer[2], pktBuffer[3]);
    pktIndex = 0;
  }
  if (pktIndex >= 5) pktIndex = 0;
}

// ==================== PACKET PROCESSING ====================
void processPacket(uint8_t cmd, uint8_t addr, uint8_t data) {
  if (cmd == CMD_DISCOVER) {
    Serial1.write(MY_ADDRESS);

    // Forward discovery to next device
    nextSerial.write(PKT_START);
    nextSerial.write(cmd);
    nextSerial.write(addr);
    nextSerial.write(data);
    nextSerial.write(PKT_END);

    Serial1.write(ACK);
    return;
  }

  if (addr != MY_ADDRESS && addr != 0x00) {
    // Forward to next device
    nextSerial.write(PKT_START);
    nextSerial.write(cmd);
    nextSerial.write(addr);
    nextSerial.write(data);
    nextSerial.write(PKT_END);
    return;
  }

  // It's for us
  switch (cmd) {
    case CMD_SET_DIGIT:
      setDigit(data);
      Serial1.write(ACK);
      break;
    case CMD_HOME:
      homeMotor();
      Serial1.write(ACK);
      break;
    case CMD_CALIBRATE:
      calibrateMotor();
      Serial1.write(ACK);
      break;
    case CMD_ASSIGN_POS:
      assignedPosition = data;
      Serial1.write(ACK);
      break;
    case CMD_GET_STATUS:
      Serial1.write(currentDigit);
      break;
    default:
      Serial1.write(NACK);
      break;
  }
}

// ==================== MOTOR CONTROL ====================
void moveToTarget() {
  int stepsNeeded;
  if (targetDigit >= currentDigit) {
    stepsNeeded = (targetDigit - currentDigit) * STEPS_PER_DIGIT;
  } else {
    stepsNeeded = (10 - currentDigit + targetDigit) * STEPS_PER_DIGIT;
  }

  if (stepsNeeded > 0) {
    for (int i = 0; i < stepsNeeded; i++) {
      stepClockwise();
      delayMicroseconds(1500);
    }
    currentDigit = targetDigit;
  }

  motorOff();
  isMoving = false;
}

void stepClockwise() {
  stepIndex = (stepIndex + 1) % 8;
  setMotorPhase(stepIndex);
}

void setMotorPhase(int phase) {
  digitalWrite(PIN_M1, stepSeq[phase][0]);
  digitalWrite(PIN_M2, stepSeq[phase][1]);
  digitalWrite(PIN_M3, stepSeq[phase][2]);
  digitalWrite(PIN_M4, stepSeq[phase][3]);
}

void motorOff() {
  digitalWrite(PIN_M1, LOW);
  digitalWrite(PIN_M2, LOW);
  digitalWrite(PIN_M3, LOW);
  digitalWrite(PIN_M4, LOW);
}

void homeMotor() {
  targetDigit = 0;
  isMoving = true;
  while (isMoving) {
    moveToTarget();
    delay(1);
  }
}

void calibrateMotor() {
  targetDigit = 0;
  currentDigit = 0;
  isCalibrated = true;
  delay(100);
}

void setDigit(int digit) {
  if (digit < 0 || digit > 9) return;
  if (!isCalibrated) return;
  targetDigit = digit;
  isMoving = true;
}