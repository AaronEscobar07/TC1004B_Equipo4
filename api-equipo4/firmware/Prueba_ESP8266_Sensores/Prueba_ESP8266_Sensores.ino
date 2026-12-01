/* Eco-Tracker: diagnostico local para NodeMCU ESP8266.
   Monitor Serial: 115200 baudios, terminacion Nueva linea.
   Libreria: DHT sensor library de Adafruit y sus dependencias.
   Sin Wi-Fi ni API. Solo sensores; reles en ESP32 D13/D14.
*/
#include <Arduino.h>
#include <DHT.h>
#include <math.h>
#include <string.h>

const uint8_t PIN_DHT = D2;
const uint8_t TRIG = D5;
const uint8_t ECHO = D6;    // Solo mediante divisor 2x330 arriba + 3x330 abajo
const uint8_t POTENCIOMETRO = A0;  // Con divisor 4x330 arriba + 330 abajo
const float ALTURA_UTIL_TANQUE_CM = 10.0f;  // Sustituir por distancia real sensor-fondo

DHT dht(PIN_DHT, DHT11);
uint32_t ultimaLectura = 0;
bool lecturasContinuas = true;
char comando[32];
size_t longitudComando = 0;
bool descartarLinea = false;

void mostrarLecturas() {
  Serial.printf("\n--- ESP8266 | %.1f s ---\n", millis() / 1000.0f);
  uint32_t suma = 0;
  for (uint8_t i = 0; i < 8; i++) {
    suma += analogRead(POTENCIOMETRO);
    delay(2);
  }
  Serial.printf("Potenciometro [A0]: %lu / 1023 (lectura cruda, calibrar extremos)\n",
                (unsigned long)(suma / 8));
  const float humedad = dht.readHumidity();
  const float temperatura = dht.readTemperature();
  if (isnan(humedad) || isnan(temperatura)) {
    Serial.println("DHT11 [D2]: ERROR DE LECTURA; revisar VCC, GND, DATA y pull-up.");
  } else {
    Serial.printf("DHT11: %.1f C | humedad relativa: %.1f %%\n", temperatura, humedad);
  }
  digitalWrite(TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG, LOW);
  const unsigned long duracion = pulseIn(ECHO, HIGH, 25000UL);
  if (duracion == 0) {
    Serial.println("HC-SR04 [D5/D6]: SIN ECO; no equivale a distancia cero.");
  } else {
    const float distancia = duracion * 0.0343f / 2.0f;
    if (distancia < 2.0f || distancia > 400.0f) {
      Serial.printf("HC-SR04: %.2f cm, FUERA DEL RANGO de prueba 2..400 cm.\n", distancia);
    } else {
      Serial.printf("HC-SR04: distancia %.2f cm\n", distancia);
      if (distancia <= ALTURA_UTIL_TANQUE_CM) {
        Serial.printf("Nivel estimado: %.2f cm (altura configurada %.2f cm)\n",
                      ALTURA_UTIL_TANQUE_CM - distancia, ALTURA_UTIL_TANQUE_CM);
      } else {
        Serial.println("Nivel no calculado: distancia mayor que altura configurada del tanque.");
      }
    }
  }

}

void ayuda() {
  Serial.println("ESP8266: solo sensores; reles trasladados al ESP32 D13/D14.");
  Serial.println("p = pausar/reanudar lecturas | ? = ayuda. Lecturas cada 2 s.");
}
void ejecutarComando(const char *texto) {
  if (strcmp(texto, "p") == 0) lecturasContinuas = !lecturasContinuas;
  else if (strcmp(texto, "?") == 0) ayuda();
  else Serial.println("Los reles se prueban desde ESP32: f y b. Envia ? para ayuda.");
}

void recibirComandos() {
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (!descartarLinea && longitudComando > 0) {
        comando[longitudComando] = '\0';
        ejecutarComando(comando);
      }
      longitudComando = 0;
      descartarLinea = false;
    } else if (!descartarLinea) {
      if (longitudComando < sizeof(comando) - 1) comando[longitudComando++] = c;
      else {
        longitudComando = 0;
        descartarLinea = true;
        Serial.println("Comando demasiado largo; linea descartada.");
      }
    }
  }
}

void setup() {
  // D1 y D7 ya no controlan reles; desconectar de ellos los cables IN.
  pinMode(D1, INPUT);
  pinMode(D7, INPUT);
  pinMode(TRIG, OUTPUT);
  digitalWrite(TRIG, LOW);
  pinMode(ECHO, INPUT);
  Serial.begin(115200);
  dht.begin();
  delay(300);
  Serial.println("DIAGNOSTICO ESP8266: sin conexion de red ni control automatico.");
  ayuda();
}

void loop() {
  recibirComandos();
  if (lecturasContinuas &&
      (uint32_t)(millis() - ultimaLectura) >= 2000) {
    ultimaLectura = millis();
    mostrarLecturas();
  }
  delay(2);
}
