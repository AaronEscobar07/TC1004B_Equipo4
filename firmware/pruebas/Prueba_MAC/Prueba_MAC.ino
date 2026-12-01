// Prueba_MAC.ino · imprime la dirección MAC de Wi-Fi (para registrar la placa en la red IoT)
// Funciona en ESP32 y en NodeMCU ESP8266. Monitor Serial 115200.
#ifdef ESP32
  #include <WiFi.h>
#else
  #include <ESP8266WiFi.h>
#endif

void setup() {
  Serial.begin(115200);
  delay(500);
  WiFi.mode(WIFI_STA);   // hay que encender el Wi-Fi para leer la MAC
  delay(100);
  String mac = WiFi.macAddress();   // formato AA:BB:CC:DD:EE:FF
  String sinPuntos = mac;
  sinPuntos.replace(":", "");
#ifdef ESP32
  Serial.println("\nPlaca: ESP32");
#else
  Serial.println("\nPlaca: NodeMCU ESP8266");
#endif
  Serial.println("MAC Wi-Fi: " + mac);
  Serial.println("12 digitos: " + sinPuntos);
}

void loop() {}
