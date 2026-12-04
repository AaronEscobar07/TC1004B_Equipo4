# Eco-Tracker IoT · TC1004B · Equipo 4

Módulo IoT de optimización y mantenimiento para paneles solares residenciales. Un ESP32 y un NodeMCU ESP8266 controlan cinco subsistemas (seguimiento solar, control térmico, limpieza, seguridad y selección de modo), envían sus datos a una API REST en Node.js y los guardan en PostgreSQL (Aiven). Un dashboard web muestra todo en tiempo real.

Alineado a los ODS 7 (energía asequible y no contaminante), 9 (industria, innovación e infraestructura) y 13 (acción por el clima).

## Enlaces

| | |
|---|---|
| Dashboard en vivo (solo lectura) | https://eco-tracker-iot.onrender.com/dashboard |
| Repositorio | https://github.com/AaronEscobar07/TC1004B_Equipo4 |
| Página del proyecto | `sitio/index.html` (se abre directo en el navegador) |
| Video | https://youtu.be/4HDeiYQaMuY |

## Estructura

```
├── sitio/            Página informativa del proyecto (Static Site en Render)
├── api-equipo4/      API REST (Node.js + Express + PostgreSQL) y dashboard en public/dashboard
├── firmware/
│   ├── EcoTracker_ESP32/     Seguimiento solar, paneles, PIR, DIP, LED RGB, relevadores
│   ├── EcoTracker_NodeMCU/   DHT11, HC-SR04 y potenciómetro
│   └── pruebas/              Sketches de diagnóstico y calibración de servos
└── base-de-datos/    Scripts SQL de PostgreSQL
```

## Subsistemas

| Nodo | Subsistema | Placa | Sensores | Actuadores |
|---|---|---|---|---|
| N1 | Seguimiento solar | ESP32 | 4 LDR | Servo horizontal (D25) y de inclinación (D26) |
| N2 | Control térmico | NodeMCU + ESP32 | DHT11, voltaje de 2 paneles | Ventilador (relevador D13) |
| N3 | Limpieza | NodeMCU + ESP32 | HC-SR04 | Bomba de agua (relevador D14) |
| N4 | Seguridad | ESP32 | PIR HC-SR501 | Servo de inclinación (emergencia) |
| N5 | Gateway | ESP32 + NodeMCU | DIP switch, potenciómetro | LED RGB |

Las dos placas no se comunican directamente: el NodeMCU publica temperatura, nivel y potenciómetro en la API, y la ESP32 los consulta. Los umbrales de control se leen de la tabla `umbral`, así que se cambian sin reprogramar las placas.

## Cómo correrlo

**1. Base de datos** (`base-de-datos/`), conectado a la base `eco_tracker_iot`:
1. `ScriptCreacionBaseDatos_iot_Equipo4_PostgreSQL.sql`
2. `datos_prueba_TODOS_Equipo4_PostgreSQL.sql`
3. `migracion_integracion_Equipo4.sql`
4. `reset.sql` borra los registros de prueba y deja los catálogos

**2. API** (`api-equipo4/`): ver [api-equipo4/README.md](api-equipo4/README.md).
```
cd api-equipo4
npm install
# crear un archivo .env en esta carpeta con: DB_HOST, DB_PORT, DB_USER, DB_PASSWORD,
# DB_NAME=eco_tracker_iot, DB_SSL_CA=ca.pem, DB_TZ=America/Monterrey y PORT=3000
# (datos de Aiven) y poner el certificado ca.pem de Aiven en esta carpeta
npm start                # dashboard en http://localhost:3000/dashboard
```

**3. Firmware** (`firmware/`), con el IDE de Arduino:
1. Librerías: ArduinoJson 7 (Benoit Blanchon), DHT sensor library y Adafruit Unified Sensor.
2. En cada `.ino`, en la sección `1. Configuración (EDITAR)`, cambiar `NOMBRE_WIFI`, `CONTRASENA_WIFI` e `IP_DE_LA_LAPTOP` por la red Wi-Fi y la IP de la laptop que corre la API (`ipconfig getifaddr en0`).
3. Cargar `EcoTracker_ESP32` en la ESP32 (ESP32 Dev Module) y `EcoTracker_NodeMCU` en el NodeMCU (NodeMCU 1.0). Monitor serial a 115200.

**Archivos que nunca se suben:** `.env` y `ca.pem`, porque tienen contraseñas. Ya están en `.gitignore`. Los `.ino` se suben con `NOMBRE_WIFI`, `CONTRASENA_WIFI` e `IP_DE_LA_LAPTOP` en lugar de los datos reales.

## Contribución por integrante

Cada subsistema es una clase en el firmware y un router en la API, así que el código de cada integrante está separado por archivo o por clase.

| Integrante | Subsistema | Firmware ESP32 (`EcoTracker_ESP32.ino`) | Firmware NodeMCU (`EcoTracker_NodeMCU.ino`) | API | Datos de prueba |
|---|---|---|---|---|---|
| Aarón Alejandro Escobar Villanueva (A01199520) | N1 Seguimiento solar | clases `SeguidorSolar` y `ServoRampa`; `pruebas/EcoTracker_Calibracion` | — | `routers/nodo1.js` | sección N1 de `datos_prueba_TODOS` |
| Augusto Valentín Ravelo (A00843659) | N2 Térmico | clase `Ventilador` y lectura del voltaje de los paneles | clase `SensorTermico`; `pruebas/Prueba_DHT11_D2` | `routers/nodo2.js` | sección N2 |
| Sol Vaccarezza Cano (A00843852) | N3 Limpieza | clase `Lavado` | clase `SensorNivel` | `routers/nodo3.js` | sección N3 |
| Sergio Charles Leal (A01199704) | N4 Seguridad | clase `Seguridad`; `pruebas/Prueba_PIR` | — | `routers/nodo4.js` | sección N4 |
| Catalina Maiz Carrillo (A01724333) | N5 Gateway | clase `Gateway` (DIP y LED RGB) | clase `Potenciometro` | `routers/nodo5.js` | sección N5 |

**Partes comunes (integración del equipo):** la clase `Api` y el `loop` de cada `.ino`, los archivos `RestApi-Equipo4-app.js`, `-router.js`, `-db.js` y `-constants.js`, el dashboard (`api-equipo4/public/dashboard`), `routers/dashboard.js` y el script de creación de la base de datos.

## Equipo

| Integrante | Rol | Subsistema |
|---|---|---|
| Catalina Maiz Carrillo | Project Manager | N5 Gateway |
| Augusto Valentín Ravelo | Líder de software | N2 Térmico |
| Aarón Alejandro Escobar Villanueva | Líder de hardware | N1 Seguimiento solar |
| Sergio Charles Leal | Apoyo de software | N4 Seguridad |
| Sol Vaccarezza Cano | Apoyo de hardware | N3 Limpieza |

TC1004B Implementación de Internet de las Cosas · Grupo 502 · Tecnológico de Monterrey, Campus Monterrey.
Profesores: Mª Ángeles Constantino González y Enrique González Guerrero.
