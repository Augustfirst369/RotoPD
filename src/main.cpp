#include <Arduino.h>
#include <Wire.h>
#include <AP33772S.h>

// Sukuriame AP33772S objektą
AP33772S usbpd;

void setup() {
  Serial.begin(115200);
  delay(1000); // Palaukiame, kol atsivers Serial Monitor

  Serial.println("\n--- RotoPD (AP33772S) profiliu skaitymas ---");

  // Inicializuojame I2C šiną.
  // Jei naudoji nestandartinius ESP32 pinus, pakeisk į: Wire.begin(SDA_PIN, SCL_PIN);
  Wire.begin();

  // Pradedame darbą su AP33772S
  usbpd.begin();

  // Trumpa pauzė, kad USB-PD kontraktas spėtų susiderėti po įjungimo
  delay(500);

  // Atspausdiname visus įkroviklio (KFD 140W) siūlomus PDO / APDO profilius
  Serial.println("Nuskaitomi maitinimo saltinio profiliai:");
  usbpd.displayProfiles();

  Serial.println("-------------------------------------------");
}

void loop() {
  // Šiam pirmam testui loop paliekame tuščią.
  // Jei norėsi vėliau, galėsime periodiškai skaityti VBUS įtampą ir temperatūrą.
  delay(1000);
}
