// Prueba_DHT11_D2.ino · Eco-Tracker IoT · Equipo 4
// Solo lee el DHT11 en D2 del NodeMCU. Sin Wi-Fi. Monitor Serial 115200.
// Librería: DHT sensor library (Adafruit) + Adafruit Unified Sensor.
#include <DHT.h>

const uint8_t PIN_DHT = D2;
DHT dht(PIN_DHT, DHT11);

void setup() {
  Serial.begin(115200);
  delay(500);
  // Revisión de la línea: con el módulo conectado y alimentado, DATA debe estar en HIGH
  // (la pull-up del módulo la sube a 3.3 V). Si sale LOW: falta alimentación, GND o el cable DATA.
  pinMode(PIN_DHT, INPUT);
  Serial.printf("\nLinea DATA en reposo: %s\n", digitalRead(PIN_DHT) ? "HIGH (bien)" : "LOW (revisar VCC, GND y DATA)");
  dht.begin();
  delay(2000);   // el DHT11 necesita ~1-2 s después de encender
}

void loop() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  if (isnan(h) || isnan(t)) Serial.println("DHT11 [D2]: error de lectura");
  else Serial.printf("DHT11 [D2]: %.1f C | %.0f %% HR\n", t, h);
  delay(2500);   // más de 2 s entre lecturas
}
