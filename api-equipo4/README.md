# API REST única · Eco-Tracker IoT · TC1004B · Equipo 4

Un solo servidor (Node.js + Express 5 + **PostgreSQL**) para los 5 NodeMCU. Usa la **base de datos versión 2** (sin `instalacion`, con `umbral`), local o en Aiven.

## Archivos
| Archivo | Qué contiene |
|---|---|
| `RestApi-Equipo4-app.js` | Servidor, bitácora de peticiones, rutas bajo `/api`, manejo de errores, arranque |
| `RestApi-Equipo4-constants.js` | Configuración del `.env`, códigos HTTP, rangos válidos por variable, valores permitidos |
| `RestApi-Equipo4-db.js` | Conexión a PostgreSQL (pool), transacciones y funciones que comparten todos los routers. Convierte `?` → `$1` y regresa las columnas en camelCase |
| `RestApi-Equipo4-router.js` | Endpoints comunes a los 5 nodos; monta los routers de cada nodo |
| `routers/nodo1.js` … `nodo5.js` | Solo lo propio de cada nodo (ver la tabla de endpoints propios) |

## Cómo correrla
1. Crear la base `eco_tracker_iot` y, conectado a ella, correr los scripts de `../base-de-datos/`: `ScriptCreacionBaseDatos_iot_Equipo4_PostgreSQL.sql`, `datos_prueba_TODOS_Equipo4_PostgreSQL.sql` y `migracion_integracion_Equipo4.sql`.
2. En esta carpeta: `npm install`
3. Copiar `.env.example` como `.env` y llenar los datos:
   - **Local:** `DB_HOST=localhost`, `DB_PORT=5432`, tu usuario y contraseña de PostgreSQL.
   - **Aiven:** host, puerto, `avnadmin` y la contraseña de la consola de Aiven, y `DB_SSL_CA=ca.pem` (el certificado de Aiven en esta carpeta).
4. `npm start` → `API escuchando en http://localhost:3000/api` y `Conectado a PostgreSQL`.
5. En `../firmware/`, en el `secretos.h` de cada placa: `API_BASE = "http://IP_DE_LA_COMPU:3000/api"` (Mac: `ipconfig getifaddr en0`).

## Endpoints comunes
| Método | Ruta | Uso |
|---|---|---|
| GET | `/api/salud` | API y MySQL vivos |
| GET | `/api/nodos` | Los 5 nodos y si están en línea (actividad en los últimos 3 min) |
| GET | `/api/nodos/:idNodo/estado` | Últimas lecturas, actuadores y umbrales de un nodo |
| GET | `/api/nodos/:idNodo/umbrales` | `{ "umbrales": { "TEMP_ENCENDER": 35, ... } }` |
| PUT | `/api/umbrales/:idUmbral` | `{ "valor": 38 }` (se valida contra valorMin/valorMax) |
| GET / PUT | `/api/modo` | Modo vigente / `{ "modo": "EMERGENCIA", "idNodo": 4 }` |
| POST | `/api/mediciones` | `{ "idEntrada": 21, "tiempoNodoMs": 1000, "lecturas": [{ "idVariable": 1, "valor": 27.4 }] }` |
| GET | `/api/mediciones?idEntrada=31` o `?idNodo=2` | Últimas mediciones (`&limite=20`) |
| POST | `/api/eventos` | `{ "idNodo": 3, "tipo": "NIVEL_BAJO", "descripcion": "...", "idEntrada": 31 }` |
| GET | `/api/eventos?idNodo=3` | Últimos eventos (sin `idNodo` = todos) |
| POST | `/api/actuaciones` | `{ "idActuador": 11, "idTipoAccion": 3, "valorOrdenado": 90 }` (+ `idSolicitud`, `estadoActuador` opcionales) |
| GET | `/api/actuaciones?idActuador=21` o `?idNodo=1` | Últimas actuaciones |

## Endpoints propios de un nodo
| Nodo | Método | Ruta | Qué hace |
|---|---|---|---|
| 1 | GET | `/api/nodo1/configuracion` | `ldrDiferencia`, `pasoServo`, `modo` y `panelPlano` (true en EMERGENCIA) |
| 2 | GET | `/api/nodo2/configuracion` | `umbralEncender`, `umbralApagar`, intervalos y `modo` |
| 2 | POST | `/api/actuaciones` con `idActuador: 21` | Además actualiza el ventilador y registra TEMP_ALTA / TEMP_NORMAL |
| 3 | POST / GET | `/api/solicitudes` | Crear / consultar órdenes de lavado |
| 3 | GET | `/api/nodos/3/solicitud-pendiente` | Configuración + orden pendiente. En EMERGENCIA o MANTENIMIENTO la orden se rechaza sola |
| 3 | PUT | `/api/solicitudes/:idSolicitud` | El nodo reporta EJECUTADA, RECHAZADA o FALLIDA |
| 4 | GET | `/api/nodo4/configuracion` | `tiempoSinPresenciaS` y `modo` |
| 4 | POST | `/api/nodo4/presencia` | `{ "detectado": true, "tiempoNodoMs": 1000 }` → guarda la lectura del PIR; true = EMERGENCIA + INTRUSION, false = AUTOMATICO + FIN_EMERGENCIA |
| 5 | GET | `/api/nodo5/configuracion` | `modo`, `codigoModo` (0 a 3) y `colorLed` |
| 5 | POST | `/api/nodo5/modo` | `{ "dip": 1, "tiempoNodoMs": 1000 }` → guarda el DIP, cambia el modo y registra el color del LED |
| 5 | POST | `/api/nodo5/lavado` | Crea una solicitud de lavado MANUAL para el Nodo 3 |

Los modos se conectan solos: el Nodo 4 detecta a una persona → EMERGENCIA → el Nodo 1 recibe `panelPlano: true`, el Nodo 3 deja de recibir órdenes y el Nodo 5 recibe `colorLed: "rojo"`.

## Agregar algo de tu nodo
Edita solo `routers/nodoN.js`. Si tu nodo cabe en las rutas comunes, no tienes que tocar nada.

## Errores
`400` dato inválido o fuera de rango · `404` id inexistente o ruta que no existe · `409` conflicto (sensor inactivo, solicitud ya cerrada) · `503` PostgreSQL no disponible · `500` otro error.

## No subir
`node_modules/` (se recrea con `npm install`), `.env` (tiene la contraseña) ni `ca.pem`.
