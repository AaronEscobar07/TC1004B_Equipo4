// =====================================================================
//  EcoTracker_NodeMCU.ino · Eco-Tracker IoT · TC1004B · Equipo 4
//  Placa: NodeMCU 1.0 (ESP-12E Module) · Monitor Serial 115200
//  Conexiones: las mismas de Prueba_ESP8266_Sensores.ino (solo sensores)
//    N2 Térmico   : DHT11 D2              -> temperatura y humedad a la BD cada 5 s
//    N3 Limpieza  : HC-SR04 TRIG D5, ECHO D6 (divisor) -> nivel del tanque a la BD cada 3 s
//    N5 Gateway   : potenciómetro A0 (divisor)        -> a la BD cuando cambia y cada 10 s
//  Los relevadores del ventilador y de la bomba están en la ESP32 (D13 y D14); la ESP32
//  lee estos datos de la base de datos para controlarlos. D1 y D7 quedan sin uso.
//  Comunicación: HTTP con la API REST (Node.js) -> PostgreSQL en Aiven.
//  Librerías: DHT sensor library (Adafruit) + Adafruit Unified Sensor.
// =====================================================================
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <DHT.h>
#include <math.h>

// ---------------------- 1. Configuración (EDITAR) ----------------------
const char* WIFI_SSID = "NOMBRE_WIFI";
const char* WIFI_PASS = "CONTRASENA_WIFI";
const char* API_BASE  = "http://IP_DE_LA_LAPTOP:3000/api";  // IP de la laptop en el hotspot: ipconfig getifaddr en0

// Tanque: distancia real del HC-SR04 (en la tapa) al fondo, y altura útil del agua
const float DIST_SENSOR_FONDO_CM = 10.0f;   // medir en la maqueta
const float ALTURA_UTIL_CM = 7.0f;          // igual que la tabla tanque (alturaUtilCm)

// ---------------------- 2. Pines ----------------------
const uint8_t PIN_DHT = D2;
const uint8_t PIN_TRIG = D5;
const uint8_t PIN_ECHO = D6;    // solo mediante divisor 2x330 arriba + 3x330 abajo
const uint8_t PIN_POT = A0;     // con divisor 4x330 arriba + 330 abajo

// ---------------------- 3. IDs de la base de datos ----------------------
const int ID_DHT = 21, ID_TANQUE = 31, ID_POTENCIOMETRO = 52;
const int VAR_TEMPERATURA = 1, VAR_HUMEDAD = 2, VAR_NIVEL_CM = 3, VAR_NIVEL_PCT = 4, VAR_POTENCIOMETRO = 10;

// ---------------------- 4. Tiempos ----------------------
const unsigned long DHT_MS            = 5000;    // lectura y envío (el DHT11 necesita ≥ 1 s entre lecturas)
const unsigned long NIVEL_MS          = 3000;
const unsigned long POT_LECTURA_MS    = 200;
const unsigned long POT_ENVIO_MAX_MS  = 10000;   // aunque no cambie: la ESP32 detecta datos viejos
const unsigned long POT_REINTENTO_MS  = 1000;
const int           POT_CAMBIO_MINIMO = 5;
const int           POT_MAX_LECTURA   = 205;     // máximo con el divisor (la ESP32 lo convierte a 0-180° del horizontal)
const unsigned long REINTENTO_WIFI_MS = 15000;
const uint16_t      HTTP_TIMEOUT_MS   = 1500;

// =====================================================================
//  Api: peticiones HTTP con tiempo límite
// =====================================================================
class Api {
 public:
  explicit Api(const char* base) : base_(base) {}

  // Sin Wi-Fi, o durante 2 s después de una petición sin respuesta, no se intenta nada
  bool enLinea() const { return WiFi.status() == WL_CONNECTED && (long)(millis() - pausaHasta_) >= 0; }

  int post(const String& ruta, const String& cuerpo) {
    if (!enLinea()) return -1;
    WiFiClient cliente;
    HTTPClient http;
    http.setTimeout(HTTP_TIMEOUT_MS);
    if (!http.begin(cliente, String(base_) + ruta)) return -2;
    http.addHeader("Content-Type", "application/json");
    int codigo = http.POST(cuerpo);
    http.end();
    if (codigo <= 0) pausaHasta_ = millis() + 2000;
    if (codigo < 200 || codigo >= 300) Serial.printf("[API] POST %s -> %d\n", ruta.c_str(), codigo);
    return codigo;
  }

  // Manda una o dos lecturas del mismo sensor: POST /mediciones
  bool medicion(int idEntrada, int var1, float val1, int var2 = -1, float val2 = 0) {
    String lecturas = "{\"idVariable\":" + String(var1) + ",\"valor\":" + String(val1, 2) + "}";
    if (var2 >= 0) lecturas += ",{\"idVariable\":" + String(var2) + ",\"valor\":" + String(val2, 2) + "}";
    String cuerpo = "{\"idEntrada\":" + String(idEntrada) + ",\"tiempoNodoMs\":" + String(millis()) +
                    ",\"lecturas\":[" + lecturas + "]}";
    int codigo = post("/mediciones", cuerpo);
    return codigo > 0 && codigo < 500;   // entregado (se reintenta solo sin conexión o con error 5xx)
  }

 private:
  const char* base_;
  unsigned long pausaHasta_ = 0;
};

// =====================================================================
//  N2 · DHT11
// =====================================================================
class SensorTermico {
 public:
  float temperatura = NAN, humedad = NAN;

  explicit SensorTermico(DHT& dht) : dht_(dht) {}
  void iniciar() { dht_.begin(); }

  bool leer() {
    float h = dht_.readHumidity(), t = dht_.readTemperature();
    if (isnan(h) || isnan(t)) { Serial.println("[N2] DHT11: error de lectura"); return false; }
    temperatura = t;
    humedad = h;
    return true;
  }

 private:
  DHT& dht_;
};

// =====================================================================
//  N3 · Nivel del tanque con el HC-SR04 (d = t · 0.0343 / 2, mediana de 5)
// =====================================================================
class SensorNivel {
 public:
  float nivelCm = NAN;

  void iniciar() {
    pinMode(PIN_TRIG, OUTPUT);
    digitalWrite(PIN_TRIG, LOW);
    pinMode(PIN_ECHO, INPUT);
  }

  bool leer() {
    float v[5];
    int n = 0;
    for (int i = 0; i < 5; i++) {
      digitalWrite(PIN_TRIG, LOW);  delayMicroseconds(2);
      digitalWrite(PIN_TRIG, HIGH); delayMicroseconds(10);
      digitalWrite(PIN_TRIG, LOW);
      unsigned long t = pulseIn(PIN_ECHO, HIGH, 25000UL);
      float d = t * 0.0343f / 2.0f;
      if (t > 0 && d >= 2.0f && d <= 400.0f) v[n++] = d;   // fuera de rango = lectura inválida
      delay(30);
    }
    if (n == 0) { Serial.println("[N3] HC-SR04: sin eco"); nivelCm = NAN; return false; }
    for (int i = 1; i < n; i++) {   // ordenar para tomar la mediana
      float x = v[i]; int j = i - 1;
      while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; }
      v[j + 1] = x;
    }
    nivelCm = constrain(DIST_SENSOR_FONDO_CM - v[n / 2], 0.0f, ALTURA_UTIL_CM);
    return true;
  }

  float porcentaje() const { return 100.0f * nivelCm / ALTURA_UTIL_CM; }
};

// =====================================================================
//  N5 · Potenciómetro (0 a ~205 por el divisor) -> la ESP32 mueve el servo horizontal
// =====================================================================
class Potenciometro {
 public:
  int valor = 0;

  // Mediana de 9 lecturas (quita picos) y luego un promedio suave con la lectura anterior
  void leer() {
    int v[9];
    for (int i = 0; i < 9; i++) { v[i] = analogRead(PIN_POT); delay(1); }
    for (int i = 1; i < 9; i++) { int x = v[i], j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; } v[j + 1] = x; }
    filtrado_ = filtrado_ < 0 ? v[4] : filtrado_ * 0.7f + v[4] * 0.3f;
    valor = (int)lroundf(filtrado_);
  }
  bool debeEnviar(unsigned long ahora) const {
    return enviado_ < 0 || abs(valor - enviado_) >= POT_CAMBIO_MINIMO || ahora - ultimoEnvio_ >= POT_ENVIO_MAX_MS;
  }
  void marcarEnviado(unsigned long ahora) { enviado_ = valor; ultimoEnvio_ = ahora; }

 private:
  int enviado_ = -1;
  float filtrado_ = -1;
  unsigned long ultimoEnvio_ = 0;
};

// =====================================================================
Api api(API_BASE);
DHT dht(PIN_DHT, DHT11);
SensorTermico termico(dht);
SensorNivel nivel;
Potenciometro pot;

unsigned long tDht = 0, tNivel = 0, tPotLectura = 0, tPotIntento = 0, tWifi = 0;

void revisarWiFi(unsigned long ahora) {
  if (WiFi.status() == WL_CONNECTED || ahora - tWifi < REINTENTO_WIFI_MS) return;
  tWifi = ahora;
  Serial.println("[WiFi] Sin conexion, reintentando...");
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASS);
}

void setup() {
  pinMode(D1, INPUT);   // ya no controlan relevadores (desconectar sus cables IN)
  pinMode(D7, INPUT);
  Serial.begin(115200);
  termico.iniciar();
  nivel.iniciar();

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("\n[WiFi] Conectando");
  for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) { delay(500); Serial.print("."); }
  if (WiFi.status() == WL_CONNECTED) Serial.println(" OK " + WiFi.localIP().toString());
  else Serial.println(" sin conexion (reintentando)");
}

void loop() {
  unsigned long ahora = millis();

  // Potenciómetro: se lee seguido y se manda en cuanto cambia (la ESP32 lo usa en modo MANUAL)
  if (ahora - tPotLectura >= POT_LECTURA_MS) {
    tPotLectura = ahora;
    pot.leer();
  }
  if (pot.debeEnviar(ahora) && ahora - tPotIntento >= POT_REINTENTO_MS && api.enLinea()) {
    tPotIntento = ahora;
    bool ok = api.medicion(ID_POTENCIOMETRO, VAR_POTENCIOMETRO, pot.valor);
    Serial.printf("[N5] Potenciometro %d / %d -> %s\n", pot.valor, POT_MAX_LECTURA, ok ? "enviado" : "NO enviado");
    if (ok) pot.marcarEnviado(ahora);
  }

  // Nivel del tanque (la ESP32 lo usa para decidir y comprobar cada lavado)
  if (ahora - tNivel >= NIVEL_MS) {
    tNivel = ahora;
    if (nivel.leer()) {
      Serial.printf("[N3] Nivel %.1f cm (%.0f %%)\n", nivel.nivelCm, nivel.porcentaje());
      api.medicion(ID_TANQUE, VAR_NIVEL_CM, nivel.nivelCm, VAR_NIVEL_PCT, nivel.porcentaje());
    }
  }

  // Temperatura y humedad (la ESP32 controla el ventilador con este dato)
  static unsigned long esperaDht = DHT_MS;
  if (ahora - tDht >= esperaDht) {
    tDht = ahora;
    if (termico.leer()) {
      esperaDht = DHT_MS;      // lectura buena: la siguiente en 5 s
      Serial.printf("[N2] %.1f C · %.0f %% HR\n", termico.temperatura, termico.humedad);
      api.medicion(ID_DHT, VAR_TEMPERATURA, termico.temperatura, VAR_HUMEDAD, termico.humedad);
    } else {
      esperaDht = 2100;        // falló (el Wi-Fi interrumpe la lectura): reintenta en 2.1 s
    }
  }

  revisarWiFi(ahora);
  delay(5);
}
