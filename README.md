# Eco-Tracker IoT · TC1004B · Equipo 4

Módulo IoT de optimización y mantenimiento para paneles solares residenciales. Un ESP32 y un NodeMCU ESP8266 controlan cinco subsistemas (seguimiento solar, control térmico, limpieza, seguridad y selección de modo), envían sus datos a una API REST en Node.js y los guardan en PostgreSQL (Aiven). Un dashboard web muestra todo en tiempo real.

Alineado a los ODS 7 (energía asequible y no contaminante), 9 (industria, innovación e infraestructura) y 13 (acción por el clima).

## Enlaces

| | |
|---|---|
| Dashboard en vivo (solo lectura) | https://eco-tracker-iot.onrender.com/dashboard |
| Página del proyecto | `https://SITIO.onrender.com` ← poner la dirección del Static Site |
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
cp .env.example .env     # llenar los datos de Aiven y poner ca.pem en esta carpeta
npm start                # dashboard en http://localhost:3000/dashboard
```

**3. Firmware** (`firmware/`), con el IDE de Arduino:
1. Librerías: ArduinoJson 7 (Benoit Blanchon), DHT sensor library y Adafruit Unified Sensor.
2. En cada carpeta, copiar `secretos.example.h` como `secretos.h` y poner la red Wi-Fi y la IP de la laptop que corre la API (`ipconfig getifaddr en0`).
3. Cargar `EcoTracker_ESP32` en la ESP32 (ESP32 Dev Module) y `EcoTracker_NodeMCU` en el NodeMCU (NodeMCU 1.0). Monitor serial a 115200.

**Archivos que nunca se suben:** `.env`, `ca.pem` y `secretos.h`, porque tienen contraseñas. Ya están en `.gitignore`.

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
