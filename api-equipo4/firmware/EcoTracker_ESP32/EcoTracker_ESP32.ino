// =====================================================================
//  EcoTracker_ESP32.ino · Eco-Tracker IoT · TC1004B · Equipo 4
//  Placa: ESP32 (ESP32 Dev Module) · Monitor Serial 115200
//  Conexiones: las mismas de Prueba_ESP32_Reles.ino
//    N1 Seguimiento : LDR D32 D33 D34 D35 · servo horizontal D25 · servo de inclinación D26
//    N2 Térmico     : voltaje de paneles VP (seguidor) y VN (fijo) · relevador del ventilador D13
//                     (la temperatura la mide el NodeMCU; aquí se lee de la base de datos)
//    N3 Limpieza    : relevador de la bomba D14 (el nivel lo mide el NodeMCU; aquí se lee de la BD)
//    N4 Seguridad   : PIR D27 -> modo EMERGENCIA: panel a 0° (vertical) y bomba apagada
//    N5 Gateway     : DIP D18 (ON = automático, OFF = manual) · DIP D19 (ON = mantenimiento)
//                     LED RGB D21 rojo, D22 verde, D23 azul (cátodo común)
//  Modo: la ESP32 sigue el modo vigente en la API (lo cambian el DIP y el dashboard).
//        El PIR pone EMERGENCIA al instante; sin API por más de 30 s manda el DIP.
//  Comunicación: HTTP con la API REST (Node.js) -> PostgreSQL en Aiven.
//  Librería: ArduinoJson (Benoit Blanchon), versión 7.
// =====================================================================
#include <Arduino.h>
#include <esp_arduino_version.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ---------------------- 1. Configuración (EDITAR) ----------------------
const char* WIFI_SSID = "IZZI-1473";
const char* WIFI_PASS = "3HyXeji3";
const char* API_BASE  = "http://192.168.100.237:3000/api";   // IP de la laptop que corre la API

// Calibración del seguidor (cambiar a -1 si un servo gira hacia el lado con menos luz)
const int SENTIDO_H = 1;   // +1: si la derecha tiene más luz, aumenta el ángulo horizontal
const int SENTIDO_V = 1;   // +1: si arriba hay más luz, aumenta la inclinación

// Límites de los servos en grados (0° de inclinación = panel vertical)
const int HORIZONTAL_MIN = 45, HORIZONTAL_MAX = 135, HORIZONTAL_INICIAL = 90;
const int INCLINACION_MIN = 0, INCLINACION_MAX = 90, INCLINACION_INICIAL = 45;
const int INCLINACION_EMERGENCIA = 0;

// ---------------------- 2. Pines ----------------------
const uint8_t PINES_LDR[4] = {32, 33, 34, 35};   // sup izq, sup der, inf izq, inf der
const uint8_t PIN_PANEL_SEGUIDOR = 36;           // VP
const uint8_t PIN_PANEL_FIJO = 39;               // VN
const uint8_t PIN_SERVO_H = 25, PIN_SERVO_V = 26;
const uint8_t PIN_PIR = 27;
const uint8_t PIN_DIP_AUTOMATICO = 18;           // entre pin y GND · ON = LOW
const uint8_t PIN_DIP_MANTENIMIENTO = 19;
const uint8_t PIN_LED_R = 21, PIN_LED_G = 22, PIN_LED_B = 23;
const uint8_t PIN_RELE_VENTILADOR = 13, PIN_RELE_BOMBA = 14;
const bool RELES_ACTIVOS_EN_LOW = true;    // módulos que se activan con LOW (como en la prueba)
const bool RGB_CATODO_COMUN = true;

// ---------------------- 3. IDs de la base de datos ----------------------
const int ID_LDR[4] = {11, 12, 13, 14};
const int ID_PANEL_SEGUIDOR = 22, ID_PANEL_FIJO = 23;
const int ID_DHT = 21, ID_TANQUE = 31, ID_POTENCIOMETRO = 52;
const int ID_SERVO_H = 11, ID_SERVO_V = 12, ID_VENTILADOR = 21, ID_BOMBA = 31;
const int VAR_LUZ_LDR = 5, VAR_VOLTAJE = 6;
const int ACCION_PULSO_BOMBA = 1, ACCION_VENTILADOR = 2, ACCION_POSICION_SERVO = 3;

// ---------------------- 4. Tiempos y constantes ----------------------
const float FACTOR_DIVISOR_PANEL = 2.0f;                 // dos resistencias iguales de 330 Ω
const int   POT_MAX_LECTURA = 205;                       // A0 del NodeMCU con su divisor (≈ 0.66 V)
const unsigned long CALENTAMIENTO_PIR_MS   = 60000;
const unsigned long PASO_SERVO_MS          = 30;         // 1° cada 30 ms (igual que la prueba)
const unsigned long SEGUIMIENTO_MS         = 200;
const unsigned long LECTURA_SENSOR_MS      = 1700;       // 6 sensores, uno por turno ≈ cada 10 s
const unsigned long PRESENCIA_MS           = 10000;
const unsigned long CONFIG_N1_MS           = 3000;      // también trae el modo vigente
const unsigned long CONFIG_N2_N4_MS        = 60000;
const unsigned long TEMPERATURA_MS         = 5000;
const unsigned long POT_MS                 = 1000;
const unsigned long SOLICITUD_MS           = 5000;
const unsigned long VIGENCIA_POT_MS        = 15000;      // el NodeMCU lo manda al menos cada 10 s
const unsigned long VIGENCIA_TEMPERATURA_MS = 30000;     // el NodeMCU la manda cada 5 s
const unsigned long VIGENCIA_NIVEL_MS      = 15000;      // el NodeMCU lo manda cada 3 s
const unsigned long VIGENCIA_CONFIG_MS     = 30000;
const unsigned long REGISTRO_SERVO_MS      = 5000;
const unsigned long ASENTAMIENTO_MS        = 2000;       // espera tras el pulso antes de medir
const unsigned long ESPERA_NIVEL_MAX_MS    = 12000;
const unsigned long REINTENTO_WIFI_MS      = 15000;
const uint16_t      HTTP_TIMEOUT_MS        = 1500;

enum Modo { AUTOMATICO = 0, MANUAL = 1, MANTENIMIENTO = 2, EMERGENCIA = 3 };   // mismo orden que la API
const char* NOMBRE_MODO[] = {"AUTOMATICO", "MANUAL", "MANTENIMIENTO", "EMERGENCIA"};

// Control de un relevador. Los módulos que se activan con LOW y se alimentan con 5 V
// no se apagan con el HIGH de 3.3 V de la ESP32 (se quedan siempre encendidos).
// Por eso: ENCENDER = pin como salida en LOW · APAGAR = pin como entrada (sin señal),
// así el módulo queda con su propio nivel alto y el relevador se suelta.
// Va como método de una estructura para que los prototipos automáticos del IDE de
// Arduino no se coloquen antes de las clases.
struct Rele {
  static void escribir(uint8_t pin, bool encender) {
    if (RELES_ACTIVOS_EN_LOW) {
      if (encender) { digitalWrite(pin, LOW); pinMode(pin, OUTPUT); }
      else          { pinMode(pin, INPUT); }
    } else {
      digitalWrite(pin, encender ? HIGH : LOW);
      pinMode(pin, OUTPUT);
    }
  }
};

// =====================================================================
//  Api: peticiones HTTP con tiempo límite
// =====================================================================
class Api {
 public:
  explicit Api(const char* base) : base_(base) {}

  // Sin Wi-Fi, o durante 2 s después de una petición sin respuesta, no se intenta nada
  bool enLinea() const { return WiFi.status() == WL_CONNECTED && (long)(millis() - pausaHasta_) >= 0; }

  int pedir(const char* metodo, const String& ruta, const String& cuerpo = "", String* respuesta = nullptr) {
    if (!enLinea()) return -1;
    WiFiClient cliente;
    HTTPClient http;
    http.setConnectTimeout(HTTP_TIMEOUT_MS);
    http.setTimeout(HTTP_TIMEOUT_MS);
    if (!http.begin(cliente, String(base_) + ruta)) return -2;
    int codigo;
    if (cuerpo.length() > 0) {
      http.addHeader("Content-Type", "application/json");
      codigo = http.sendRequest(metodo, cuerpo);
    } else {
      codigo = http.sendRequest(metodo);
    }
    if (respuesta != nullptr && codigo > 0) *respuesta = http.getString();
    http.end();
    if (codigo <= 0) pausaHasta_ = millis() + 2000;
    if (codigo < 200 || codigo >= 300) Serial.printf("[API] %s %s -> %d\n", metodo, ruta.c_str(), codigo);
    return codigo;
  }

  bool ok(int codigo) const { return codigo >= 200 && codigo < 300; }
  // La API recibió la petición (aunque la rechace). Solo se reintenta sin conexión o con error 5xx.
  bool entregado(int codigo) const { return codigo > 0 && codigo < 500; }

  bool medicion(int idEntrada, int idVariable, float valor) {
    String cuerpo = "{\"idEntrada\":" + String(idEntrada) + ",\"tiempoNodoMs\":" + String(millis()) +
                    ",\"lecturas\":[{\"idVariable\":" + String(idVariable) + ",\"valor\":" + String(valor, 2) + "}]}";
    return ok(pedir("POST", "/mediciones", cuerpo));
  }

  // Última lectura de un sensor en la BD: GET /mediciones?idEntrada=..&limite=2
  // Regresa false si no hay. 'variable' filtra cuando el sensor guarda dos (DHT11, HC-SR04).
  bool ultimaMedicion(int idEntrada, const char* variable, long& idMedicion, float& valor) {
    String resp;
    if (!ok(pedir("GET", "/mediciones?idEntrada=" + String(idEntrada) + "&limite=2", "", &resp))) return false;
    JsonDocument doc;
    if (deserializeJson(doc, resp)) return false;
    for (JsonVariant m : doc["mediciones"].as<JsonArray>()) {
      if (variable == nullptr || strcmp(m["variable"] | "", variable) == 0) {
        idMedicion = m["idMedicion"] | -1L;
        valor = m["valor"] | 0.0f;
        return idMedicion >= 0;
      }
    }
    return false;
  }

 private:
  const char* base_;
  unsigned long pausaHasta_ = 0;
};

// Dato que llega de la BD y que solo vale si se actualizó hace poco (detecta cuando el NodeMCU deja de mandar)
struct DatoRemoto {
  long id = -1;
  float valor = 0;
  unsigned long actualizado = 0;
  bool hay = false;

  void recibir(long nuevoId, float v, unsigned long ahora) {
    if (nuevoId != id) { id = nuevoId; valor = v; actualizado = ahora; hay = true; }
  }
  bool vigente(unsigned long ahora, unsigned long vigencia) const { return hay && ahora - actualizado <= vigencia; }
};

// =====================================================================
//  ServoRampa: PWM de 50 Hz, pulso 1000-2000 µs, 1° cada 30 ms (igual que la prueba)
// =====================================================================
class ServoRampa {
 public:
  ServoRampa(uint8_t pin, uint8_t canal, int minimo, int maximo, int inicial)
      : pin_(pin), canal_(canal), min_(minimo), max_(maximo), pos_(inicial), objetivo_(inicial) {}

  bool iniciar() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    if (!ledcAttach(pin_, 50, 16)) return false;
#else
    if (ledcSetup(canal_, 50, 16) == 0) return false;
    ledcAttachPin(pin_, canal_);
#endif
    escribir(pos_);
    return true;
  }

  void objetivo(int grados) { objetivo_ = constrain(grados, min_, max_); }
  int objetivo() const { return objetivo_; }
  int posicion() const { return pos_; }
  bool llego() const { return pos_ == objetivo_; }

  void actualizar(unsigned long ahora) {
    if (pos_ == objetivo_ || ahora - ultimoPaso_ < PASO_SERVO_MS) return;
    ultimoPaso_ = ahora;
    pos_ += (objetivo_ > pos_) ? 1 : -1;
    escribir(pos_);
  }

 private:
  void escribir(int angulo) {
    const uint32_t pulsoUs = 1000 + (uint32_t)angulo * 1000 / 180;
    const uint32_t duty = ((uint64_t)pulsoUs * (1UL << 16)) / 20000;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(pin_, duty);
#else
    ledcWrite(canal_, duty);
#endif
  }
  uint8_t pin_, canal_;
  int min_, max_, pos_, objetivo_;
  unsigned long ultimoPaso_ = 0;
};

// =====================================================================
//  N1 · Seguidor solar
// =====================================================================
class SeguidorSolar {
 public:
  int ldrDiferencia = 200;   // umbral 11 (escala 0-4095)
  int pasoServo = 2;         // umbral 12

  void iniciar() {
    for (uint8_t pin : PINES_LDR) { pinMode(pin, INPUT); analogSetPinAttenuation(pin, ADC_11db); }
  }

  int leer(int i) const {
    uint32_t suma = 0;
    for (int k = 0; k < 8; k++) suma += analogRead(PINES_LDR[i]);
    return suma / 8;
  }

  void seguir(ServoRampa& horizontal, ServoRampa& inclinacion) {
    int si = leer(0), sd = leer(1), ii = leer(2), id = leer(3);
    int izquierda = (si + ii) / 2, derecha = (sd + id) / 2, arriba = (si + sd) / 2, abajo = (ii + id) / 2;
    if (abs(derecha - izquierda) > ldrDiferencia)
      horizontal.objetivo(horizontal.objetivo() + (derecha > izquierda ? SENTIDO_H : -SENTIDO_H) * pasoServo);
    if (abs(arriba - abajo) > ldrDiferencia)
      inclinacion.objetivo(inclinacion.objetivo() + (arriba > abajo ? SENTIDO_V : -SENTIDO_V) * pasoServo);
  }
};

// =====================================================================
//  N2 · Ventilador (con la temperatura del NodeMCU)
// =====================================================================
class Ventilador {
 public:
  float umbralEncender = 35.0f, umbralApagar = 32.0f;   // umbrales 21 y 22
  DatoRemoto temperatura;

  void iniciar() {
    Rele::escribir(PIN_RELE_VENTILADOR, false);
  }

  // Histéresis. Si la temperatura ya no llega (NodeMCU sin red), conserva el último estado.
  void actualizar(unsigned long ahora) {
    if (!temperatura.vigente(ahora, VIGENCIA_TEMPERATURA_MS)) return;
    bool nuevo = encendido_;
    if (!encendido_ && temperatura.valor > umbralEncender) nuevo = true;
    if (encendido_ && temperatura.valor < umbralApagar) nuevo = false;
    if (nuevo != encendido_) {
      encendido_ = nuevo;
      Rele::escribir(PIN_RELE_VENTILADOR, encendido_);
      pendiente_ = true;
      Serial.printf("[N2] %.1f C -> ventilador %s\n", temperatura.valor, encendido_ ? "ENCENDIDO" : "APAGADO");
    }
  }

  bool encendido() const { return encendido_; }
  bool pendiente() const { return pendiente_; }
  void enviado() { pendiente_ = false; }

 private:
  bool encendido_ = false, pendiente_ = false;
};

// =====================================================================
//  N4 · Seguridad (PIR)
// =====================================================================
class Seguridad {
 public:
  unsigned long tiempoSinPresenciaMs = 30000;   // umbral 41

  void iniciar() { pinMode(PIN_PIR, INPUT); }

  void actualizar(unsigned long ahora) {
    if (ahora < CALENTAMIENTO_PIR_MS) return;
    bool hay = digitalRead(PIN_PIR) == HIGH;
    if (hay) { ultimoMovimiento_ = ahora; huboMovimiento_ = true; }
    if (hay != movimiento_) {
      movimiento_ = hay;
      pendiente_ = true;
      Serial.printf("[N4] PIR: %s\n", hay ? "MOVIMIENTO" : "sin movimiento");
    }
  }

  bool movimiento() const { return movimiento_; }
  bool emergencia(unsigned long ahora) const {
    return movimiento_ || (huboMovimiento_ && ahora - ultimoMovimiento_ < tiempoSinPresenciaMs);
  }
  bool pendiente() const { return pendiente_; }
  void enviado() { pendiente_ = false; }

 private:
  bool movimiento_ = false, huboMovimiento_ = false, pendiente_ = false;
  unsigned long ultimoMovimiento_ = 0;
};

// =====================================================================
//  N5 · Gateway: DIP y LED RGB
//    D19 ON -> MANTENIMIENTO · si no, D18 ON -> AUTOMATICO · D18 OFF -> MANUAL
//    LED (3 colores): verde automático · azul manual · azul parpadeando mantenimiento · rojo emergencia
// =====================================================================
class Gateway {
 public:
  void iniciar() {
    pinMode(PIN_DIP_AUTOMATICO, INPUT_PULLUP);
    pinMode(PIN_DIP_MANTENIMIENTO, INPUT_PULLUP);
    pinMode(PIN_LED_R, OUTPUT); pinMode(PIN_LED_G, OUTPUT); pinMode(PIN_LED_B, OUTPUT);
    modo_ = candidato_ = leer();
    pendiente_ = true;   // al arrancar se informa para sincronizar el modo de la API
  }

  // Antirrebote de 200 ms. Regresa true cuando el DIP cambia.
  bool actualizar(unsigned long ahora) {
    Modo lectura = leer();
    if (lectura != candidato_) { candidato_ = lectura; desde_ = ahora; }
    if (candidato_ != modo_ && ahora - desde_ >= 200) {
      modo_ = candidato_;
      pendiente_ = true;
      Serial.printf("[N5] DIP -> %s\n", NOMBRE_MODO[modo_]);
      return true;
    }
    return false;
  }

  void mostrar(Modo m) {
    bool parpadeo = (millis() / 500) % 2 == 0;   // mantenimiento: azul que se prende y apaga cada 0.5 s
    bool r = (m == EMERGENCIA), g = (m == AUTOMATICO), b = (m == MANUAL) || (m == MANTENIMIENTO && parpadeo);
    digitalWrite(PIN_LED_R, RGB_CATODO_COMUN ? r : !r);
    digitalWrite(PIN_LED_G, RGB_CATODO_COMUN ? g : !g);
    digitalWrite(PIN_LED_B, RGB_CATODO_COMUN ? b : !b);
  }

  Modo modo() const { return modo_; }
  bool pendiente() const { return pendiente_; }
  void enviado() { pendiente_ = false; }

 private:
  Modo leer() const {
    if (digitalRead(PIN_DIP_MANTENIMIENTO) == LOW) return MANTENIMIENTO;
    return digitalRead(PIN_DIP_AUTOMATICO) == LOW ? AUTOMATICO : MANUAL;
  }
  Modo modo_ = AUTOMATICO, candidato_ = AUTOMATICO;
  unsigned long desde_ = 0;
  bool pendiente_ = false;
};

// =====================================================================
//  N3 · Lavado: la bomba está aquí y el nivel lo mide el NodeMCU
//    1) La API entrega una orden pendiente  2) se revisa el nivel  3) pulso de PULSO_BOMBA s
//    4) se espera a que el agua se asiente y llegue una lectura nueva  5) se reporta
// =====================================================================
class Lavado {
 public:
  enum Estado { ESPERA, LAVANDO, ASENTANDO, ESPERANDO_NIVEL, REPORTANDO };
  float nivelMinimoCm = 2.0f, pulsoS = 3.0f, consumoMinimoCm = 0.3f;   // umbrales 31, 32 y 33
  DatoRemoto nivel;

  void iniciar() {
    Rele::escribir(PIN_RELE_BOMBA, false);
  }

  Estado estado() const { return estado_; }

  void recibirOrden(int idSolicitud, Modo modo, unsigned long ahora) {
    idSolicitud_ = idSolicitud;
    pulsoPendiente_ = false;
    if (modo == EMERGENCIA || modo == MANTENIMIENTO) {
      terminar("RECHAZADA", String("Modo ") + NOMBRE_MODO[modo] + " activo", "LAVADO_RECHAZADO", "Modo " + String(NOMBRE_MODO[modo]));
    } else if (!nivel.vigente(ahora, VIGENCIA_NIVEL_MS)) {
      terminar("FALLIDA", "Sin lectura reciente del nivel", "LAVADO_FALLIDO", "Sin lectura reciente del nivel del tanque");
    } else if (nivel.valor < nivelMinimoCm) {
      terminar("RECHAZADA", "Nivel " + String(nivel.valor, 1) + " cm menor al minimo de " + String(nivelMinimoCm, 1) + " cm",
               "NIVEL_BAJO", "Lavado rechazado: nivel " + String(nivel.valor, 1) + " cm");
    } else {
      nivelAntes_ = nivel.valor;
      Rele::escribir(PIN_RELE_BOMBA, true);
      inicio_ = ahora;
      estado_ = LAVANDO;
      Serial.printf("[N3] Orden %d: lavando, nivel %.1f cm\n", idSolicitud_, nivelAntes_);
    }
  }

  // Se llama en cada vuelta del loop
  void actualizar(Modo modo, unsigned long ahora) {
    if (estado_ == LAVANDO) {
      bool corte = (modo == EMERGENCIA || modo == MANTENIMIENTO || WiFi.status() != WL_CONNECTED);
      if (corte || ahora - inicio_ >= (unsigned long)(pulsoS * 1000)) {
        Rele::escribir(PIN_RELE_BOMBA, false);
        pulsoPendiente_ = true;
        if (corte) {
          const char* causa = (modo == EMERGENCIA) ? "Emergencia durante el lavado"
                            : (modo == MANTENIMIENTO) ? "Mantenimiento durante el lavado" : "Se perdio la conexion";
          terminar("FALLIDA", causa, "LAVADO_FALLIDO", String(causa) + ": bomba apagada");
        } else {
          inicio_ = ahora;
          estado_ = ASENTANDO;
        }
      }
    } else if (estado_ == ASENTANDO && ahora - inicio_ >= ASENTAMIENTO_MS) {
      idReferencia_ = nivel.id;   // se necesita una lectura MÁS NUEVA que esta
      inicio_ = ahora;
      estado_ = ESPERANDO_NIVEL;
    } else if (estado_ == ESPERANDO_NIVEL) {
      if (nivel.id != idReferencia_) {
        float bajada = nivelAntes_ - nivel.valor;
        if (bajada >= consumoMinimoCm)
          terminar("EJECUTADA", "", "LAVADO_OK", "El nivel bajo " + String(bajada, 1) + " cm");
        else
          terminar("FALLIDA", "El nivel solo bajo " + String(bajada, 1) + " cm", "LAVADO_FALLIDO",
                   "El nivel solo bajo " + String(bajada, 1) + " cm");
      } else if (ahora - inicio_ >= ESPERA_NIVEL_MAX_MS) {
        terminar("FALLIDA", "Sin lectura del nivel despues del lavado", "LAVADO_FALLIDO", "Sin lectura del nivel despues del lavado");
      }
    }
  }

  // Reporte a la API, una petición por turno: cerrar la orden, pulso de la bomba, evento
  bool reportar(Api& api) {
    if (estado_ != REPORTANDO) return false;
    if (putPendiente_) {
      String cuerpo = "{\"estado\":\"" + estadoFinal_ + "\"" +
                      (motivo_.length() ? ",\"motivoRechazo\":\"" + motivo_ + "\"" : String("")) + "}";
      if (api.entregado(api.pedir("PUT", "/solicitudes/" + String(idSolicitud_), cuerpo))) putPendiente_ = false;
    } else if (pulsoPendiente_) {
      String cuerpo = "{\"idActuador\":" + String(ID_BOMBA) + ",\"idTipoAccion\":" + String(ACCION_PULSO_BOMBA) +
                      ",\"valorOrdenado\":" + String(pulsoS, 1) + ",\"idSolicitud\":" + String(idSolicitud_) + "}";
      if (api.entregado(api.pedir("POST", "/actuaciones", cuerpo))) pulsoPendiente_ = false;
    } else if (evento_.length()) {
      String cuerpo = "{\"idNodo\":3,\"tipo\":\"" + evento_ + "\",\"descripcion\":\"" + descripcion_ +
                      "\",\"idEntrada\":" + String(ID_TANQUE) + "}";
      if (api.entregado(api.pedir("POST", "/eventos", cuerpo))) evento_ = "";
    }
    if (!putPendiente_ && !pulsoPendiente_ && evento_.length() == 0) estado_ = ESPERA;
    return true;
  }

 private:
  void terminar(const char* estado, const String& motivo, const char* evento, const String& descripcion) {
    estadoFinal_ = estado;
    motivo_ = motivo;
    evento_ = evento;
    descripcion_ = descripcion;
    putPendiente_ = true;
    estado_ = REPORTANDO;
    Serial.printf("[N3] Orden %d: %s %s\n", idSolicitud_, estado, motivo.c_str());
  }

  Estado estado_ = ESPERA;
  int idSolicitud_ = 0;
  long idReferencia_ = -1;
  float nivelAntes_ = 0;
  unsigned long inicio_ = 0;
  bool putPendiente_ = false, pulsoPendiente_ = false;
  String estadoFinal_, motivo_, evento_, descripcion_;
};

// =====================================================================
//  Objetos y estado
// =====================================================================
Api api(API_BASE);
ServoRampa servoH(PIN_SERVO_H, 0, HORIZONTAL_MIN, HORIZONTAL_MAX, HORIZONTAL_INICIAL);
ServoRampa servoV(PIN_SERVO_V, 1, INCLINACION_MIN, INCLINACION_MAX, INCLINACION_INICIAL);
SeguidorSolar seguidor;
Ventilador ventilador;
Seguridad seguridad;
Gateway gateway;
Lavado lavado;
DatoRemoto potenciometro;

Modo modoAnterior = AUTOMATICO;
Modo modoServidor = AUTOMATICO;       // modo vigente en la API (DIP o dashboard)
unsigned long configN1Recibida = 0;   // si no se actualiza en 30 s, manda el DIP

int servoHRegistrado = -1, servoVRegistrado = -1;
unsigned long servoHIntento = 0, servoVIntento = 0;

unsigned long tSeguimiento = 0, tLectura = 0, tPresencia = 0, tDip = 0, tConfigN1 = 0, tConfigN2N4 = 0,
              tTemperatura = 0, tPot = 0, tSolicitud = 0, tNivel = 0, tVentilador = 0, tWifi = 0;
int siguienteSensor = 0;

// ---------------------------------------------------------------------
//  Funciones (van después de todas las clases para que el IDE de Arduino
//  pueda generar sus prototipos sin errores)
// ---------------------------------------------------------------------
Modo modoDesdeTexto(const char* t, Modo porDefecto) {
  for (int i = 0; i < 4; i++) if (strcmp(t, NOMBRE_MODO[i]) == 0) return static_cast<Modo>(i);
  return porDefecto;
}

// N2: voltaje del panel = Vpin · k
float voltajePanel(uint8_t pin) {
  uint32_t mv = 0;
  for (int k = 0; k < 8; k++) mv += analogReadMilliVolts(pin);
  return (mv / 8.0f) * FACTOR_DIVISOR_PANEL / 1000.0f;
}

Modo modoEfectivo(unsigned long ahora) {
  if (seguridad.emergencia(ahora)) return EMERGENCIA;                       // reacción local inmediata
  if (configN1Recibida != 0 && ahora - configN1Recibida <= VIGENCIA_CONFIG_MS) return modoServidor;
  return gateway.modo();                                                    // sin API: manda el DIP
}

// =====================================================================
//  Control local de los servos
// =====================================================================
void controlarServos(Modo modo, unsigned long ahora) {
  switch (modo) {
    case AUTOMATICO:
      if (ahora - tSeguimiento >= SEGUIMIENTO_MS) { tSeguimiento = ahora; seguidor.seguir(servoH, servoV); }
      break;
    case MANUAL:   // inclinación con el potenciómetro del NodeMCU; si el dato es viejo, el panel no se mueve
      if (potenciometro.vigente(ahora, VIGENCIA_POT_MS)) {
        int lectura = constrain((int)lroundf(potenciometro.valor), 0, POT_MAX_LECTURA);
        servoV.objetivo(map(lectura, 0, POT_MAX_LECTURA, INCLINACION_MIN, INCLINACION_MAX));
      }
      break;
    case MANTENIMIENTO:
      servoH.objetivo(servoH.posicion());
      servoV.objetivo(servoV.posicion());
      break;
    case EMERGENCIA:
      servoH.objetivo(servoH.posicion());
      servoV.objetivo(INCLINACION_EMERGENCIA);
      break;
  }
  servoH.actualizar(ahora);
  servoV.actualizar(ahora);
}

// =====================================================================
//  Red: una petición por vuelta del loop, en orden de prioridad
// =====================================================================
void leerConfigN1(unsigned long ahora) {
  String resp;
  if (!api.ok(api.pedir("GET", "/nodo1/configuracion", "", &resp))) return;
  JsonDocument doc;
  if (deserializeJson(doc, resp)) return;
  seguidor.ldrDiferencia = (int)(doc["ldrDiferencia"] | (float)seguidor.ldrDiferencia);
  seguidor.pasoServo     = (int)(doc["pasoServo"] | (float)seguidor.pasoServo);
  modoServidor = modoDesdeTexto(doc["modo"] | "", gateway.modo());
  configN1Recibida = ahora;
}

void leerConfigN2N4() {
  String resp;
  if (api.ok(api.pedir("GET", "/nodo2/configuracion", "", &resp))) {
    JsonDocument doc;
    if (!deserializeJson(doc, resp)) {
      ventilador.umbralEncender = doc["umbralEncender"] | ventilador.umbralEncender;
      ventilador.umbralApagar   = doc["umbralApagar"] | ventilador.umbralApagar;
    }
  }
  if (api.ok(api.pedir("GET", "/nodo4/configuracion", "", &resp))) {
    JsonDocument doc;
    if (!deserializeJson(doc, resp)) {
      float s = doc["tiempoSinPresenciaS"] | 30.0f;
      seguridad.tiempoSinPresenciaMs = (unsigned long)(s * 1000);
    }
  }
}

void consultarSolicitud(Modo modo, unsigned long ahora) {
  String resp;
  if (!api.ok(api.pedir("GET", "/nodos/3/solicitud-pendiente", "", &resp))) return;
  JsonDocument doc;
  if (deserializeJson(doc, resp)) return;
  lavado.nivelMinimoCm   = doc["umbrales"]["NIVEL_MINIMO"] | lavado.nivelMinimoCm;
  lavado.pulsoS          = constrain(doc["umbrales"]["PULSO_BOMBA"] | lavado.pulsoS, 1.0f, 5.0f);
  lavado.consumoMinimoCm = doc["umbrales"]["CONSUMO_MINIMO"] | lavado.consumoMinimoCm;
  JsonVariant s = doc["solicitud"];
  if (!s.isNull()) lavado.recibirOrden(s["idSolicitud"] | 0, modo, ahora);
}

bool registrarServo(ServoRampa& s, int idActuador, int& registrado, unsigned long& intento, Modo modo, unsigned long ahora) {
  if (!s.llego() || s.posicion() == registrado) return false;
  if (ahora - intento < (modo == EMERGENCIA ? 1000UL : REGISTRO_SERVO_MS)) return false;
  intento = ahora;
  String cuerpo = "{\"idActuador\":" + String(idActuador) + ",\"idTipoAccion\":" + String(ACCION_POSICION_SERVO) +
                  ",\"valorOrdenado\":" + String(s.posicion()) + "}";
  if (api.entregado(api.pedir("POST", "/actuaciones", cuerpo))) registrado = s.posicion();
  return true;
}

void tareaDeRed(Modo modo, unsigned long ahora) {
  // Durante el pulso de la bomba no hay peticiones: el pulso dura exactamente PULSO_BOMBA
  if (!api.enLinea() || lavado.estado() == Lavado::LAVANDO) return;

  // 1) Presencia (N4): la API cambia el modo y registra INTRUSION / FIN_EMERGENCIA
  if ((seguridad.pendiente() && ahora - tPresencia >= 1000) ||
      (ahora >= CALENTAMIENTO_PIR_MS && ahora - tPresencia >= PRESENCIA_MS)) {
    tPresencia = ahora;
    String cuerpo = "{\"movimiento\":" + String(seguridad.movimiento() ? 1 : 0) + ",\"tiempoNodoMs\":" + String(ahora) + "}";
    if (api.entregado(api.pedir("POST", "/nodo4/presencia", cuerpo))) seguridad.enviado();
    return;
  }
  // 2) Modo del DIP (N5): la API registra el cambio y el color del LED
  if (gateway.pendiente() && ahora - tDip >= 1000) {
    tDip = ahora;
    String cuerpo = "{\"dip\":" + String((int)gateway.modo()) + ",\"tiempoNodoMs\":" + String(ahora) + "}";
    String resp;
    int codigo = api.pedir("POST", "/nodo5/modo", cuerpo, &resp);
    if (api.entregado(codigo)) gateway.enviado();
    JsonDocument doc;
    if (api.ok(codigo) && !deserializeJson(doc, resp)) modoServidor = modoDesdeTexto(doc["modo"] | "", gateway.modo());
    return;
  }
  // 3) Reporte del lavado
  if (lavado.reportar(api)) return;
  // 4) Lavado: mientras espera la lectura nueva del nivel, se consulta cada segundo
  if (lavado.estado() == Lavado::ESPERANDO_NIVEL && ahora - tNivel >= 1000) {
    tNivel = ahora;
    long id; float v;
    if (api.ultimaMedicion(ID_TANQUE, "nivel_agua", id, v)) lavado.nivel.recibir(id, v, ahora);
    return;
  }
  // 5) Cambio del ventilador (la API registra TEMP_ALTA / TEMP_NORMAL)
  if (ventilador.pendiente() && ahora - tVentilador >= 1000) {
    tVentilador = ahora;
    String cuerpo = "{\"idActuador\":" + String(ID_VENTILADOR) + ",\"idTipoAccion\":" + String(ACCION_VENTILADOR) +
                    ",\"valorOrdenado\":" + String(ventilador.encendido() ? 1 : 0) +
                    ",\"temperatura\":" + String(ventilador.temperatura.valor, 1) + "}";
    if (api.entregado(api.pedir("POST", "/actuaciones", cuerpo))) ventilador.enviado();
    return;
  }
  // 6) Posición de los servos
  if (registrarServo(servoV, ID_SERVO_V, servoVRegistrado, servoVIntento, modo, ahora)) return;
  if (registrarServo(servoH, ID_SERVO_H, servoHRegistrado, servoHIntento, modo, ahora)) return;
  // 7) Potenciómetro (solo en MANUAL)
  if (modo == MANUAL && ahora - tPot >= POT_MS) {
    tPot = ahora;
    long id; float v;
    if (api.ultimaMedicion(ID_POTENCIOMETRO, nullptr, id, v)) potenciometro.recibir(id, v, ahora);
    return;
  }
  // 8) Temperatura del NodeMCU para el ventilador
  if (ahora - tTemperatura >= TEMPERATURA_MS) {
    tTemperatura = ahora;
    long id; float v;
    if (api.ultimaMedicion(ID_DHT, "temperatura", id, v)) ventilador.temperatura.recibir(id, v, ahora);
    return;
  }
  // 9) Configuración del N1: umbrales y modo vigente (DIP o dashboard)
  if (ahora - tConfigN1 >= CONFIG_N1_MS) {
    tConfigN1 = ahora;
    leerConfigN1(ahora);
    return;
  }
  // 10) Orden de lavado: antes se actualiza el nivel, después se consulta la orden
  if (lavado.estado() == Lavado::ESPERA && ahora - tSolicitud >= SOLICITUD_MS) {
    if (ahora - tNivel >= SOLICITUD_MS) {
      tNivel = ahora;
      long id; float v;
      if (api.ultimaMedicion(ID_TANQUE, "nivel_agua", id, v)) lavado.nivel.recibir(id, v, ahora);
    } else {
      tSolicitud = ahora;
      consultarSolicitud(modo, ahora);
    }
    return;
  }
  // 11) Umbrales del N2 y del N4
  if (ahora - tConfigN2N4 >= CONFIG_N2_N4_MS) {
    tConfigN2N4 = ahora;
    leerConfigN2N4();
    return;
  }
  // 12) Lecturas propias: LDR 11-14 y paneles 22 y 23, una por turno
  if (ahora - tLectura >= LECTURA_SENSOR_MS) {
    tLectura = ahora;
    if (siguienteSensor < 4) api.medicion(ID_LDR[siguienteSensor], VAR_LUZ_LDR, seguidor.leer(siguienteSensor));
    else if (siguienteSensor == 4) api.medicion(ID_PANEL_SEGUIDOR, VAR_VOLTAJE, voltajePanel(PIN_PANEL_SEGUIDOR));
    else api.medicion(ID_PANEL_FIJO, VAR_VOLTAJE, voltajePanel(PIN_PANEL_FIJO));
    siguienteSensor = (siguienteSensor + 1) % 6;
  }
}

void revisarWiFi(unsigned long ahora) {
  if (WiFi.status() == WL_CONNECTED || ahora - tWifi < REINTENTO_WIFI_MS) return;
  tWifi = ahora;
  Serial.println("[WiFi] Sin conexion, reintentando...");
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASS);
}

// =====================================================================
void setup() {
  ventilador.iniciar();    // relevadores apagados antes que todo
  lavado.iniciar();
  Serial.begin(115200);
  analogReadResolution(12);
  pinMode(PIN_PANEL_SEGUIDOR, INPUT);
  pinMode(PIN_PANEL_FIJO, INPUT);
  analogSetPinAttenuation(PIN_PANEL_SEGUIDOR, ADC_11db);
  analogSetPinAttenuation(PIN_PANEL_FIJO, ADC_11db);
  seguidor.iniciar();
  seguridad.iniciar();
  gateway.iniciar();
  if (!servoH.iniciar() || !servoV.iniciar()) Serial.println("ERROR al iniciar el PWM de los servos");

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("\n[WiFi] Conectando");
  for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) { delay(500); Serial.print("."); }
  if (WiFi.status() == WL_CONNECTED) Serial.println(" OK " + WiFi.localIP().toString());
  else Serial.println(" sin conexion (control local)");
  Serial.printf("[Modo] DIP: %s · PIR estabilizando 60 s\n", NOMBRE_MODO[gateway.modo()]);
  modoAnterior = gateway.modo();
  modoServidor = gateway.modo();
}

void loop() {
  unsigned long ahora = millis();

  seguridad.actualizar(ahora);
  if (gateway.actualizar(ahora)) modoServidor = gateway.modo();   // el DIP se aplica sin esperar a la API

  Modo modo = modoEfectivo(ahora);
  if (modo != modoAnterior) {
    Serial.printf("[Modo] %s -> %s\n", NOMBRE_MODO[modoAnterior], NOMBRE_MODO[modo]);
    modoAnterior = modo;
  }
  gateway.mostrar(modo);
  controlarServos(modo, ahora);
  ventilador.actualizar(ahora);
  lavado.actualizar(modo, ahora);

  tareaDeRed(modo, ahora);
  revisarWiFi(ahora);
  delay(2);
}
