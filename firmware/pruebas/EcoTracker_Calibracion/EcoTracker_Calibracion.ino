/* ESP32 clasico / ESP32 Dev Module. Monitor Serial 115200, Nueva linea.
   Solo dos servos, cuatro LDR y dos paneles. Sin red ni reles.
   Movil VN, fijo VP. Paneles directos: factor 1 (segun montaje confirmado).
   Alimentacion de servos externa, GND comun. No hay deteccion de topes.
   Primer cero: brazo desacoplado. No empujar el mecanismo contra un tope.
*/
#include <Arduino.h>
#include <Preferences.h>
#include <esp_arduino_version.h>
#include <stdlib.h>
#include <string.h>

// Orden logico: superior izquierdo, superior derecho, inferior izquierdo, inferior derecho.
// Corregido segun la respuesta observada; no cambiar cables fisicos.
const uint8_t LDR_PIN[4] = {34, 32, 35, 33};
const uint8_t PANEL_MOVIL = 39;  // VN: orden invertido solicitado
const uint8_t PANEL_FIJO = 36;   // VP
const uint32_t FRECUENCIA = 50;
const uint8_t RESOLUCION = 16;
// Mapeo conservador: grados de orden 0..180 -> pulsos 1000..2000 us.
// No garantiza un recorrido fisico de 180 grados; calibrar con el montaje.
const int PULSO_MIN_US = 1000, PULSO_MAX_US = 2000;

// LIMITES FIJOS: editar aqui. Tienen prioridad sobre limites antiguos de memoria.
const int H_MIN = 0, H_MAX = 180;
const int V_MIN = 0, V_MAX = 115;
// Arranque directo, sin calibracion: esta orden inicial puede producir un salto.
const int H_INICIAL = 90, V_INICIAL = 57;
const int SENTIDO_H_FIJO = -1, SENTIDO_V_FIJO = -1;
static_assert(H_MIN >= 0 && H_MIN < H_MAX && H_MAX <= 180, "Limites H invalidos");
static_assert(V_MIN >= 0 && V_MIN < V_MAX && V_MAX <= 180, "Limites V invalidos");

struct Eje {
  uint8_t pin;
  int pos = 0, destino = 0, minimo = 0, maximo = 180, sentido = 1;
  bool iniciado = false, minimoMarcado = false, maximoMarcado = false;
  uint32_t ultimoPaso = 0;
  explicit Eje(uint8_t p) : pin(p) {}
};
Eje ejeH(25), ejeV(26);
// Obstaculo observado H=145..155. Margen conservador de 5 grados.
const int OBSTACULO_H_MIN = 100, OBSTACULO_H_MAX = 150;
const int V_PASO_OBSTACULO = 75;
const uint32_t ESPERA_PASO_MS = 50;
bool pasoHorizontalPermitido = true, verticalListo = false;
uint32_t verticalListoDesde = 0;
bool avisoObstaculo = false;
bool proteccionSuspendida = false;

bool enZonaObstaculo(int h) { return h >= OBSTACULO_H_MIN && h <= OBSTACULO_H_MAX; }
bool requierePasoSeguro() {
  int siguiente = ejeH.pos + (ejeH.destino > ejeH.pos ? 1 : (ejeH.destino < ejeH.pos ? -1 : 0));
  return enZonaObstaculo(ejeH.pos) || enZonaObstaculo(siguiente);
}

Preferences memoria;
bool memoriaDisponible = false;
bool calibrando = false, automatico = false, registro = true;
uint32_t pasoMs = 4, ultimaLectura = 0, ultimoRegistro = 0;
int umbral = 120; // Se detiene con diferencia <=120; vuelve a buscar por encima de 240.
const uint8_t LECTURAS_PARA_REACTIVAR = 3;
bool corrigiendoH = false, corrigiendoV = false;
int cuentaH = 0, cuentaV = 0;
int direccionErrorH = 0, direccionErrorV = 0;
int ldr[4] = {0, 0, 0, 0};
float voltMovil = 0, voltFijo = 0;
char linea[100];
size_t largo = 0;
bool descartar = false;

Eje* elegir(const char* nombre) {
  if (!strcmp(nombre, "h")) return &ejeH;
  if (!strcmp(nombre, "v")) return &ejeV;
  return nullptr;
}
bool entero(const char* texto, int& valor, int minimo, int maximo) {
  if (!texto || !*texto) return false;
  char* fin;
  long v = strtol(texto, &fin, 10);
  if (*fin || v < minimo || v > maximo) return false;
  valor = (int)v;
  return true;
}
bool quieto(const Eje& e) { return e.pos == e.destino; }
bool limitesValidos(const Eje& e) {
  return e.minimoMarcado && e.maximoMarcado && e.minimo >= 0 &&
         e.maximo <= 180 && e.minimo < e.maximo;
}
bool dentro(const Eje& e) { return e.pos >= e.minimo && e.pos <= e.maximo; }

void escribir(Eje& e, int grados) {
  uint32_t pulso = PULSO_MIN_US + (uint32_t)grados * (PULSO_MAX_US - PULSO_MIN_US) / 180;
  uint32_t duty = ((uint64_t)pulso * (1UL << RESOLUCION)) / 20000;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(e.pin, duty);
#else
  ledcWrite(e.pin == 25 ? 0 : 1, duty);
#endif
  e.pos = grados;
}
void detener() {
  proteccionSuspendida=true;
  automatico = false;
  corrigiendoH=corrigiendoV=false;
  cuentaH=cuentaV=0;
  direccionErrorH=direccionErrorV=0;
  ejeH.destino = ejeH.pos;
  ejeV.destino = ejeV.pos;
}
bool iniciarCero(Eje& e) {
  if (&e == &ejeV && enZonaObstaculo(ejeH.pos)) {
    Serial.println("Cero V rechazado: primero sacar H de la zona del obstaculo con V=90."); return false;
  }
  if (!calibrando) { Serial.println("Primero: calibrar. Cero inicial con brazo desacoplado."); return false; }
  if (!quieto(ejeH) || !quieto(ejeV)) { Serial.println("Espera el movimiento o envia x."); return false; }
  if (!e.iniciado) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    if (!ledcAttach(e.pin, FRECUENCIA, RESOLUCION)) {
      Serial.println("ERROR al iniciar PWM."); return false;
    }
#else
    uint8_t canal = e.pin == 25 ? 0 : 1;
    if (!ledcSetup(canal, FRECUENCIA, RESOLUCION)) {
      Serial.println("ERROR al iniciar PWM."); return false;
    }
    ledcAttachPin(e.pin, canal);
#endif
    e.iniciado = true;
    // La posicion previa es desconocida: este primer pulso NO puede suavizarse.
    escribir(e, 0);
    e.destino = 0;
    Serial.println("Cero inicial enviado: posicion fisica no medida. Puede ser brusco.");
  } else {
    proteccionSuspendida=false;
    e.destino = 0;
    e.ultimoPaso = millis();
    Serial.println("Regresando por pasos a cero en modo calibracion.");
  }
  return true;
}
// Declarar una posicion inicial conocida sin hacer un recorrido a cero.
// No mide el eje: si el angulo declarado no coincide, el servo puede saltar.
void referenciar(Eje& e, int angulo) {
  if ((&e == &ejeV && enZonaObstaculo(ejeH.pos) && angulo != V_PASO_OBSTACULO) ||
      (&e == &ejeH && enZonaObstaculo(angulo) && (!ejeV.iniciado || ejeV.pos != V_PASO_OBSTACULO))) {
    Serial.println("Referencia rechazada en zona de obstaculo: requiere V=90."); return;
  }
  if (automatico || !quieto(ejeH) || !quieto(ejeV)) {
    Serial.println("Detener antes con x."); return;
  }
  if (e.iniciado) { Serial.println("Este eje ya tiene referencia; usa m para moverlo."); return; }
  if (angulo < e.minimo || angulo > e.maximo || !limitesValidos(e)) {
    Serial.println("Referencia fuera de limites o limites invalidos."); return;
  }
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  if (!ledcAttach(e.pin, FRECUENCIA, RESOLUCION)) {
    Serial.println("ERROR al iniciar PWM."); return;
  }
#else
  uint8_t canal = e.pin == 25 ? 0 : 1;
  if (!ledcSetup(canal, FRECUENCIA, RESOLUCION)) {
    Serial.println("ERROR al iniciar PWM."); return;
  }
  ledcAttachPin(e.pin, canal);
#endif
  e.iniciado=true;
  escribir(e,angulo);
  e.destino=angulo;
  e.ultimoPaso=millis();
  Serial.printf("D%d: referencia DECLARADA %d, no medida. Manteniendo esa orden.\n", e.pin,angulo);
}

void soltar(Eje& e) {
  if (e.iniciado) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcDetach(e.pin);
#else
    ledcDetachPin(e.pin);
#endif
  }
  pinMode(e.pin, OUTPUT); digitalWrite(e.pin, LOW);
  e.iniciado = false;
  e.destino = e.pos;
}
bool ordenar(Eje& e, int destino) {
  if (&e == &ejeV && requierePasoSeguro() && destino != V_PASO_OBSTACULO) {
    Serial.println("En zona de obstaculo el vertical se mantiene a 90. Primero sacar H."); return false;
  }
  if (automatico) { Serial.println("Envia x antes de mover manualmente."); return false; }
  if (!e.iniciado) { Serial.println("Falta referencia: calibrar y cero h / cero v, brazo desacoplado."); return false; }
  const Eje& otro = &e == &ejeH ? ejeV : ejeH;
  if (!quieto(otro)) { Serial.println("Espera al otro eje o envia x."); return false; }
  if (destino < 0 || destino > 180 || (!calibrando &&
      (!limitesValidos(e) || destino < e.minimo || destino > e.maximo))) {
    Serial.println("Destino rechazado: fuera de limites o falta calibracion."); return false;
  }
  proteccionSuspendida=false;
  e.destino = destino; e.ultimoPaso = millis();
  Serial.printf("D%d: desde orden %d hacia %d, paso 1 grado/%lu ms.\n", e.pin, e.pos, destino, (unsigned long)pasoMs);
  return true;
}
// Se ejecuta antes de los pasos. No confundir orden de servo con posicion medida.
void protegerObstaculo(uint32_t ahora) {
  if (proteccionSuspendida) { pasoHorizontalPermitido=false; verticalListo=false; return; }
  if (!ejeH.iniciado) { pasoHorizontalPermitido=true; verticalListo=false; return; }
  if (!requierePasoSeguro()) {
    pasoHorizontalPermitido=true; verticalListo=false;
    if (avisoObstaculo) Serial.println("Fuera de zona protegida; vertical vuelve al seguimiento.");
    avisoObstaculo=false;
    return;
  }
  pasoHorizontalPermitido=false;
  if (!avisoObstaculo) {
    Serial.println("Obstaculo H 140..160: detener H, poner V=90 y mantener hasta salir.");
    avisoObstaculo=true;
  }
  if (!ejeV.iniciado || V_PASO_OBSTACULO < ejeV.minimo || V_PASO_OBSTACULO > ejeV.maximo) {
    verticalListo=false;
    return; // No cruzar si no puede ordenarse la postura de paso.
  }
  ejeV.destino=V_PASO_OBSTACULO;
  if (ejeV.pos != V_PASO_OBSTACULO) { verticalListo=false; return; }
  if (!verticalListo) { verticalListo=true; verticalListoDesde=ahora; }
  if ((uint32_t)(ahora-verticalListoDesde) >= ESPERA_PASO_MS) pasoHorizontalPermitido=true;
}

void actualizarEje(Eje& e, uint32_t ahora) {
  if (&e==&ejeH && !pasoHorizontalPermitido) return;
  if (!e.iniciado || quieto(e) || (uint32_t)(ahora - e.ultimoPaso) < pasoMs) return;
  e.ultimoPaso = ahora;
  escribir(e, e.pos + (e.destino > e.pos ? 1 : -1));
  if (quieto(e) && !automatico) Serial.printf("D%d: termino en orden %d.\n", e.pin, e.pos);
}
void leerSensores() {
  for (int i = 0; i < 4; i++) {
    uint32_t suma = 0;
    analogRead(LDR_PIN[i]); // descartar primera conversion tras cambio de canal
    for (int k = 0; k < 8; k++) suma += analogRead(LDR_PIN[i]);
    ldr[i] = suma / 8;
  }
  uint32_t m = 0, f = 0;
  analogReadMilliVolts(PANEL_MOVIL);
  for (int k = 0; k < 8; k++) m += analogReadMilliVolts(PANEL_MOVIL);
  analogReadMilliVolts(PANEL_FIJO);
  for (int k = 0; k < 8; k++) f += analogReadMilliVolts(PANEL_FIJO);
  voltMovil = m / 8000.0f; voltFijo = f / 8000.0f; // sin divisor: factor 1
}
void mostrar() {
  Serial.printf("\nLDR: SI[D34]=%d SD[D32]=%d II[D35]=%d ID[D33]=%d /4095\n", ldr[0], ldr[1], ldr[2], ldr[3]);
  Serial.printf("Panel MOVIL [VN]: %.3f V | FIJO [VP]: %.3f V (estimados)\n", voltMovil, voltFijo);
  Serial.printf("H[D25]: %d -> %d | limites %d..%d %s | referencia %s\n", ejeH.pos, ejeH.destino, ejeH.minimo, ejeH.maximo, limitesValidos(ejeH) ? "OK" : "SIN CALIBRAR", ejeH.iniciado ? "SI" : "NO");
  Serial.printf("V[D26]: %d -> %d | limites %d..%d %s | referencia %s\n", ejeV.pos, ejeV.destino, ejeV.minimo, ejeV.maximo, limitesValidos(ejeV) ? "OK" : "SIN CALIBRAR", ejeV.iniciado ? "SI" : "NO");
  Serial.printf("Modo: %s | umbral %d | paso %lu ms | sentidos H=%d V=%d\n", automatico ? "AUTO" : (calibrando ? "CALIBRACION: limites ignorados" : "MANUAL"), umbral, (unsigned long)pasoMs, ejeH.sentido, ejeV.sentido);
  if (automatico) Serial.printf("Tolerancia: parar <=%d | reactivar >%d durante %d lecturas (~0.6 s) | H:%s V:%s\n",
    umbral, 2*umbral, LECTURAS_PARA_REACTIVAR,
    corrigiendoH ? "corrigiendo" : "en espera", corrigiendoV ? "corrigiendo" : "en espera");
  if (requierePasoSeguro()) Serial.println("Zona obstaculo: V=90; H espera postura de paso antes de cruzar.");
  Serial.println("Posiciones = ordenes, no mediciones. Voltaje de panel no equivale a potencia.");
}
// Histeresis: entra en correccion solo tras 3 lecturas consecutivas
// por encima de 2*umbral y del mismo signo. Sale al llegar a umbral.
// Si el error cambia de signo, exige nuevamente confirmacion antes de invertir.
bool necesitaCorreccion(int error, bool& activo, int& cuenta, int& direccion) {
  const int signo = error > 0 ? 1 : -1;
  if (activo) {
    if (abs(error) <= umbral || signo != direccion) {
      activo=false; cuenta=0; direccion=0;
    }
    return activo;
  }
  if (abs(error) <= 2*umbral) { cuenta=0; direccion=0; return false; }
  if (direccion != signo) { direccion=signo; cuenta=0; }
  if (++cuenta >= LECTURAS_PARA_REACTIVAR) { activo=true; cuenta=0; }
  return activo;
}
void seguir(uint32_t ahora) {
  if (!automatico || !quieto(ejeH) || !quieto(ejeV)) return;
  if ((ldr[0]+ldr[1]+ldr[2]+ldr[3])/4 < 30) {
    corrigiendoH=corrigiendoV=false; cuentaH=cuentaV=0;
    direccionErrorH=direccionErrorV=0;
    return;
  }
  int dh = (ldr[1]+ldr[3])/2 - (ldr[0]+ldr[2])/2;
  int dv = (ldr[0]+ldr[1])/2 - (ldr[2]+ldr[3])/2;
  bool necesitaH=necesitaCorreccion(dh,corrigiendoH,cuentaH,direccionErrorH);
  bool necesitaV=necesitaCorreccion(dv,corrigiendoV,cuentaV,direccionErrorV);
  int nh = ejeH.pos + (dh > 0 ? 1 : -1) * ejeH.sentido;
  int nv = ejeV.pos + (dv > 0 ? 1 : -1) * ejeV.sentido;
  bool h = necesitaH && nh >= ejeH.minimo && nh <= ejeH.maximo;
  bool v = necesitaV && !enZonaObstaculo(ejeH.pos) && nv >= ejeV.minimo && nv <= ejeV.maximo;
  static bool preferirH = true;
  bool elegirH = h && (!v || abs(dh) > abs(dv) || (abs(dh)==abs(dv) && preferirH));
  if (elegirH) { ejeH.destino = nh; ejeH.ultimoPaso = ahora; preferirH = false; }
  else if (v) { ejeV.destino = nv; ejeV.ultimoPaso = ahora; preferirH = true; }
}

void ayuda() {
  Serial.println("\n=== COMANDOS (minusculas, Nueva linea) ===");
  Serial.println("calibrar : entrar a calibracion; permite explorar 0..180 SIN detectar topes");
  Serial.println("ref h ANGULO / ref v ANGULO : declarar posicion conocida; puede saltar si no coincide");
  Serial.println("cero h / cero v : referencia inicial 0, brazo desacoplado; NO arranca solo");
  Serial.println("m h 20 / m v 15 : mover por pasos a un angulo de orden");
  Serial.println("paso h 1 / paso v -1 : desplazamiento relativo; usar cerca de los extremos");
  Serial.println("min h / max h / min v / max v : marcar orden actual como limite");
  Serial.println("manual : salir de calibracion y respetar limites; requiere ambos calibrados");
  Serial.println("guardar / cargar : ajustes en memoria; al cargar mandan limites H_MIN/H_MAX y V_MIN/V_MAX");
  Serial.println("sentido h -1 / sentido v 1 : cambiar direccion de seguimiento (+1 o -1)");
  Serial.println("Obstaculo: H 140..160 mantiene V=90; x detiene ambos ejes.");
  Serial.println("umbral 120 : parar <=120, reactivar >240 durante 3 lecturas | velocidad 40 : ms/grado");
  Serial.println("auto : iniciar seguimiento dentro de limites; sin WiFi ni reles");
  Serial.println("x : detener y mantener orden actual; NO corta potencia");
  Serial.println("soltar : retirar ambas senales; puede caer el soporte; requiere volver a cero");
  Serial.println("leer : lectura inmediata | log : alternar registro cada segundo | ? : ayuda");
}
void cargar() {
  detener();
  // Los limites del codigo siempre ganan; NVS solo aporta otros ajustes.
  ejeH.minimo=H_MIN; ejeH.maximo=H_MAX;
  ejeV.minimo=V_MIN; ejeV.maximo=V_MAX;
  ejeH.minimoMarcado=ejeH.maximoMarcado=ejeV.minimoMarcado=ejeV.maximoMarcado=true;
  calibrando=false;
  ejeH.sentido=SENTIDO_H_FIJO; ejeV.sentido=SENTIDO_V_FIJO;
  Serial.printf("Limites del codigo: H %d..%d | V %d..%d\n", H_MIN,H_MAX,V_MIN,V_MAX);
  if (!memoriaDisponible || !memoria.getBool("valido", false)) {
    Serial.println("Usando limites y sentidos fijos del codigo."); return;
  }
  // Sentidos fijos: ignorar valores antiguos guardados en memoria.
  ejeH.sentido=SENTIDO_H_FIJO; ejeV.sentido=SENTIDO_V_FIJO;
  pasoMs=constrain(memoria.getUInt("pasoms",40),20U,200U);
  umbral=constrain(memoria.getInt("umbral",120),10,2000);
  calibrando=false;
  Serial.println("Ajustes cargados; limites y sentidos fijos del codigo aplicados.");
}
void guardar() {
  if (!memoriaDisponible || !limitesValidos(ejeH) || !limitesValidos(ejeV)) { Serial.println("No se puede guardar: faltan limites validos o memoria."); return; }
  memoria.putBool("valido",false);
  bool ok=true;
  ok &= memoria.putInt("hmin",ejeH.minimo)>0; ok &= memoria.putInt("hmax",ejeH.maximo)>0;
  ok &= memoria.putInt("vmin",ejeV.minimo)>0; ok &= memoria.putInt("vmax",ejeV.maximo)>0;
  ok &= memoria.putInt("hs",ejeH.sentido)>0; ok &= memoria.putInt("vs",ejeV.sentido)>0;
  ok &= memoria.putUInt("pasoms",pasoMs)>0; ok &= memoria.putInt("umbral",umbral)>0;
  if (ok && memoria.putBool("valido",true)>0) Serial.println("Calibracion guardada.");
  else Serial.println("ERROR guardando calibracion; no se marcara como valida.");
}
void ejecutar(char* texto) {
  char* a[5]; int n=0;
  for (char* p=strtok(texto," \t"); p; p=strtok(nullptr," \t")) {
    if (n==5) { Serial.println("Demasiados argumentos."); return; } a[n++]=p;
  }
  if (!n) return;
  if (n==1 && !strcmp(a[0],"?")) ayuda();
  else if (n==1 && !strcmp(a[0],"leer")) { leerSensores(); mostrar(); }
  else if (n==1 && !strcmp(a[0],"log")) { registro=!registro; Serial.println(registro ? "Registro ON" : "Registro OFF"); }
  else if (n==1 && !strcmp(a[0],"x")) { detener(); Serial.println("Detenido; mantiene senal. Calibracion sigue activa si estaba activa."); }
  else if (n==1 && !strcmp(a[0],"soltar")) { detener(); soltar(ejeH); soltar(ejeV); Serial.println("Sin senal. Referencias invalidadas; sujetar soporte."); }
  else if (n==1 && !strcmp(a[0],"calibrar")) { detener(); calibrando=true; Serial.println("CALIBRACION: limites ignorados. Avanza de a 1 cerca de extremos; no forzar topes."); }
  else if (n==1 && !strcmp(a[0],"manual")) {
    detener();
    if (!limitesValidos(ejeH)||!limitesValidos(ejeV)) Serial.println("Falta marcar min/max de ambos ejes.");
    else { calibrando=false; Serial.println("MANUAL: destinos limitados al recorrido calibrado."); }
  }
  else if (n==1 && !strcmp(a[0],"auto")) {
    if (calibrando || !ejeH.iniciado || !ejeV.iniciado || !limitesValidos(ejeH) || !limitesValidos(ejeV) ||
        !dentro(ejeH) || !dentro(ejeV) || !quieto(ejeH) || !quieto(ejeV)) {
      Serial.println("AUTO rechazado: salir con manual; referencias, limites y posiciones deben ser validos.");
    } else { proteccionSuspendida=false; automatico=true; Serial.println("Seguimiento ON. x detiene."); }
  }
  else if (n==1 && !strcmp(a[0],"guardar")) guardar();
  else if (n==1 && !strcmp(a[0],"cargar")) cargar();
  else if (n==2 && !strcmp(a[0],"cero") && elegir(a[1])) { automatico=false; iniciarCero(*elegir(a[1])); }
  else if (n==2 && (!strcmp(a[0],"min") || !strcmp(a[0],"max")) && elegir(a[1])) {
    Eje& e=*elegir(a[1]);
    if (!calibrando || !e.iniciado || !quieto(e)) Serial.println("Marcar limite requiere calibracion, referencia y eje quieto.");
    else if (!strcmp(a[0],"min")) { e.minimo=e.pos; e.minimoMarcado=true; Serial.printf("MIN %s = %d\n",a[1],e.pos); }
    else { e.maximo=e.pos; e.maximoMarcado=true; Serial.printf("MAX %s = %d\n",a[1],e.pos); }
  }
  else if (n==3 && !strcmp(a[0],"ref") && elegir(a[1])) {
    int v; if (entero(a[2],v,0,180)) referenciar(*elegir(a[1]),v);
    else Serial.println("Usa ref h ANGULO o ref v ANGULO dentro de limites.");
  }
  else if (n==3 && (!strcmp(a[0],"m") || !strcmp(a[0],"paso")) && elegir(a[1])) {
    Eje& e=*elegir(a[1]); int v;
    if (!entero(a[2],v,-180,180)) Serial.println("Angulo invalido.");
    else ordenar(e,!strcmp(a[0],"paso") ? e.destino+v : v);
  }
  else if (n==3 && !strcmp(a[0],"sentido") && elegir(a[1])) {
    int v; if (entero(a[2],v,-1,1) && v!=0) { detener(); elegir(a[1])->sentido=v; }
    else Serial.println("Sentido debe ser 1 o -1.");
  }
  else if (n==2 && !strcmp(a[0],"velocidad")) {
    int v; if (entero(a[1],v,20,200)) pasoMs=v; else Serial.println("Velocidad: 20..200 ms por grado.");
  }
  else if (n==2 && !strcmp(a[0],"umbral")) {
    int v; if (entero(a[1],v,10,2000)) { umbral=v; corrigiendoH=corrigiendoV=false; cuentaH=cuentaV=0; direccionErrorH=direccionErrorV=0; } else Serial.println("Umbral: 10..2000 cuentas.");
  }
  else Serial.println("Comando invalido; envia ?.");
}
void recibir() {
  while (Serial.available()) {
    char c=Serial.read(); if (c=='\r') continue;
    if (c=='\n') {
      if (!descartar && largo) { linea[largo]=0; ejecutar(linea); }
      largo=0; descartar=false;
    } else if (!descartar) {
      if (largo<sizeof(linea)-1) linea[largo++]=c;
      else { descartar=true; largo=0; Serial.println("Linea demasiado larga, descartada."); }
    }
  }
}
void setup() {
  Serial.begin(115200);
  // Mantener LOW hasta configurar limites y enviar posiciones iniciales.
  pinMode(ejeH.pin,OUTPUT); digitalWrite(ejeH.pin,LOW);
  pinMode(ejeV.pin,OUTPUT); digitalWrite(ejeV.pin,LOW);
  analogReadResolution(12);
  for (uint8_t p:LDR_PIN) { pinMode(p,INPUT); analogSetPinAttenuation(p,ADC_11db); }
  for (uint8_t p:{PANEL_MOVIL,PANEL_FIJO}) { pinMode(p,INPUT); analogSetPinAttenuation(p,ADC_11db); }
  memoriaDisponible=memoria.begin("eco-calib",false);
  delay(300);
  Serial.println("EcoTracker: ARRANQUE AUTOMATICO. Primera orden H=90, V=57; posicion previa no medida.");
  cargar();
  pasoMs=20; // Aumento de velocidad solicitado; no restaurar la velocidad lenta de NVS al arrancar.
  referenciar(ejeH,H_INICIAL);
  referenciar(ejeV,V_INICIAL);
  if (ejeH.iniciado && ejeV.iniciado) {
    leerSensores();
    proteccionSuspendida=false;
    automatico=true;
    Serial.println("Seguimiento ON sin calibracion. Ambos sentidos invertidos. x detiene.");
  } else Serial.println("ERROR PWM: seguimiento no iniciado.");
  ayuda();
}
void loop() {
  recibir();
  uint32_t ahora=millis();
  protegerObstaculo(ahora);
  actualizarEje(ejeH,ahora); actualizarEje(ejeV,ahora);
  if ((uint32_t)(ahora-ultimaLectura)>=200) { ultimaLectura=ahora; leerSensores(); seguir(millis()); }
  if (registro && (uint32_t)(ahora-ultimoRegistro)>=1000) { ultimoRegistro=ahora; mostrar(); }
  delay(1);
}
