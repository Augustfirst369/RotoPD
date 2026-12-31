#include <Arduino.h>
#include <Wire.h>
#include <AP33772S.h>

AP33772S usbpd;

// Cached copy of the 13 PDO slots (1-7: SPR, 8-13: EPR)
SRC_SPRandEPR_PDO_Fields pdoList[MAX_PDO_ENTRIES];

int decodeMaxCurrent_mA(uint8_t code) {
  if (code == 0) return 1000;
  if (code == 15) return 5000;
  return 1000 + code * 250;
}

void loadPDOs() {
  usbpd.begin();

  Wire.beginTransmission(AP33772S_ADDRESS);
  Wire.write(CMD_SRCPDO);
  Wire.endTransmission();

  uint8_t got = Wire.requestFrom((uint8_t)AP33772S_ADDRESS, (uint8_t)26);
  for (int i = 0; i < MAX_PDO_ENTRIES; i++) {
    if (got >= (i * 2 + 2)) {
      pdoList[i].byte0 = Wire.read();
      pdoList[i].byte1 = Wire.read();
    } else {
      pdoList[i].byte0 = 0;
      pdoList[i].byte1 = 0;
    }
  }
}

void printProfiles() {
  Serial.println("\n--- RotoPD (AP33772S) Profiles ---");
  loadPDOs();
  usbpd.displayProfiles();
  Serial.println("----------------------------------");
  Serial.println("Type voltage in V (e.g. 5, 9, 12, 15, 20, 28, 36, 48)");
  Serial.println("Other commands: 'p' = profiles, 'v' = read VBUS, 'on'/'off' = output");
}

uint8_t readReg8(uint8_t reg) {
  Wire.beginTransmission(AP33772S_ADDRESS);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom((uint8_t)AP33772S_ADDRESS, (uint8_t)1);
  return Wire.available() ? Wire.read() : 0xFF;
}

void printRequestResult() {
  delay(400);
  uint8_t rlt = readReg8(CMD_PD_MSGRLT) & 0x07;
  const char *rltStr = (rlt == 1) ? "SUCCESS" : (rlt == 2) ? "INVALID" : (rlt == 3) ? "FAILED/REJECTED" : "BUSY/NONE";
  Serial.printf("Measured VBUS: %d mV | VREQ: %d mV | MSGRLT: %u (%s)\n",
                usbpd.readVoltage(), usbpd.readVREQ(), rlt, rltStr);
}

void requestVoltage(int targetV) {
  int target_mV = targetV * 1000;

  // 1. Search Fixed PDOs (SPR 1-7 and EPR 8-13)
  for (int i = 0; i < MAX_PDO_ENTRIES; i++) {
    if (pdoList[i].byte0 == 0 && pdoList[i].byte1 == 0) continue;

    bool isEPR = (i >= 7);
    if (pdoList[i].fixed.type == 0) {
      int pdo_mV = pdoList[i].fixed.voltage_max * (isEPR ? 200 : 100);
      if (pdo_mV == target_mV) {
        int max_mA = decodeMaxCurrent_mA(pdoList[i].fixed.current_max);
        Serial.printf("Requesting %s PDO%d: %d V (max %d mA)...\n",
                      isEPR ? "EPR" : "SPR", i + 1, targetV, max_mA);
        usbpd.setFixPDO(i + 1, max_mA);
        printRequestResult();
        return;
      }
    }
  }

  // 2. Fallback: search PPS (SPR 1-7) or AVS (EPR 8-13)
  for (int i = 0; i < MAX_PDO_ENTRIES; i++) {
    if (pdoList[i].byte0 == 0 && pdoList[i].byte1 == 0) continue;

    bool isEPR = (i >= 7);
    if (!isEPR && pdoList[i].pps.type == 1) {
      int max_mV = pdoList[i].pps.voltage_max * 100;
      if (target_mV >= 3300 && target_mV <= max_mV) {
        int max_mA = decodeMaxCurrent_mA(pdoList[i].pps.current_max);
        Serial.printf("Requesting PPS PDO%d: %d V (max %d mA)...\n", i + 1, targetV, max_mA);
        usbpd.setPPSPDO(i + 1, target_mV, max_mA);
        printRequestResult();
        return;
      }
    } else if (isEPR && pdoList[i].avs.type == 1) {
      int max_mV = pdoList[i].avs.voltage_max * 200;
      if (target_mV >= 15000 && target_mV <= max_mV) {
        int max_mA = decodeMaxCurrent_mA(pdoList[i].avs.current_max);
        Serial.printf("Requesting AVS PDO%d: %d V (max %d mA)...\n", i + 1, targetV, max_mA);
        usbpd.setAVSPDO(i + 1, target_mV, max_mA);
        printRequestResult();
        return;
      }
    }
  }

  Serial.printf("Voltage %d V is not supported by the connected PD charger.\n", targetV);
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);

  // Wait up to 5s for USB Serial Monitor (XIAO ESP32-C3)
  unsigned long startWait = millis();
  while (!Serial && (millis() - startWait < 5000)) {
    delay(10);
  }
  delay(300);

  Wire.begin();
  delay(1000); // Allow USB-PD negotiation to complete

  printProfiles();
}

String inputBuf = "";

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd.equalsIgnoreCase("p")) {
    printProfiles();
  } else if (cmd.equalsIgnoreCase("v")) {
    Serial.printf("VBUS: %d mV | I: %d mA | Temp: %d C\n",
                  usbpd.readVoltage(), usbpd.readCurrent(), usbpd.readTemp());
  } else if (cmd.equalsIgnoreCase("on")) {
    usbpd.setOutput(1);
    Serial.println("Output ON");
  } else if (cmd.equalsIgnoreCase("off")) {
    usbpd.setOutput(0);
    Serial.println("Output OFF");
  } else {
    int v = cmd.toInt();
    if (v > 0 && v <= 48) {
      requestVoltage(v);
    } else {
      Serial.println("Unknown command. Enter voltage (e.g. 5, 9, 15, 20, 28) or 'p', 'v', 'on', 'off'.");
    }
  }
}

void loop() {
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (inputBuf.length() > 0) {
        handleCommand(inputBuf);
        inputBuf = "";
      }
    } else {
      inputBuf += c;
    }
  }
  delay(10);
}
