// RestApi-Equipo4-constants.js
// Eco-Tracker IoT · TC1004B · Equipo 4 · API única para los 5 nodos
// Configuración y constantes. Los datos secretos se leen del archivo .env.
require('dotenv').config({ quiet: true });
const fs = require('fs');
const path = require('path');

// Conexión a PostgreSQL (valores del .env)
const DB_CONFIG = {
  host: process.env.DB_HOST || 'localhost',
  port: Number(process.env.DB_PORT) || 5432,
  user: process.env.DB_USER,
  password: process.env.DB_PASSWORD,
  database: process.env.DB_NAME || 'eco_tracker_iot',
  max: Number(process.env.DB_POOL_MAX) || 10,   // conexiones simultáneas (en la nube: 3)
  connectionTimeoutMillis: 10000,
  // Zona horaria de la sesión: CURRENT_TIMESTAMP guarda la hora de Monterrey
  // aunque el servidor de Aiven esté en UTC
  options: `-c timezone=${process.env.DB_TZ || 'America/Monterrey'}`,
  // Aiven exige SSL con su certificado. En la laptop se lee el archivo ca.pem (DB_SSL_CA);
  // en Render se pega el contenido del certificado en DB_SSL_CA_PEM (ca.pem no va a GitHub)
  ssl: process.env.DB_SSL_CA_PEM
    ? { ca: process.env.DB_SSL_CA_PEM.replace(/\\n/g, '\n'), rejectUnauthorized: true }
    : process.env.DB_SSL_CA
      ? { ca: fs.readFileSync(path.join(__dirname, process.env.DB_SSL_CA)), rejectUnauthorized: true }
      : undefined
};

// Copia pública en Render: solo deja consultar el dashboard (SOLO_LECTURA=true)
const SOLO_LECTURA = process.env.SOLO_LECTURA === 'true';

// Servidor: 0.0.0.0 = acepta conexiones de la red local (los NodeMCU)
const HOST = '0.0.0.0';
const PORT = Number(process.env.PORT) || 3000;
const API_PREFIX = '/api';

// Códigos HTTP que usa la API
const HTTP = {
  OK: 200,
  CREADO: 201,
  PETICION_INVALIDA: 400,
  NO_ENCONTRADO: 404,
  CONFLICTO: 409,
  ERROR_SERVIDOR: 500,
  BD_NO_DISPONIBLE: 503
};

// Rango físico válido por idVariable (tabla variable). Un valor fuera de
// rango se rechaza con 400 y no se guarda.
const RANGOS_VARIABLE = {
  1:  { min: -20, max: 85 },     // temperatura °C
  2:  { min: 0,   max: 100 },    // humedad %
  3:  { min: 0,   max: 100 },    // nivel_agua cm
  4:  { min: 0,   max: 100 },    // nivel_agua_pct %
  5:  { min: 0,   max: 4095 },   // luz_ldr ADC (ESP32: 12 bits)
  6:  { min: 0,   max: 30 },     // voltaje_panel V
  7:  { min: 0,   max: 180 },    // inclinacion °
  8:  { min: 0,   max: 1 },      // presencia bool
  9:  { min: 0,   max: 15 },     // modo_dip código
  10: { min: 0,   max: 1023 }    // potenciometro ADC
};

// Valores válidos de las columnas tipo ENUM
const MODOS = ['AUTOMATICO', 'MANUAL', 'MANTENIMIENTO', 'EMERGENCIA'];
const ESTADOS_ACTUADOR = ['ENCENDIDO', 'APAGADO', 'FALLA'];
const ORIGENES_SOLICITUD = ['MANUAL', 'DASHBOARD', 'AUTOMATICA'];
const ESTADOS_FINALES_SOLICITUD = ['EJECUTADA', 'RECHAZADA', 'FALLIDA'];

// Consultas GET: filas por defecto y máximo
const LIMITE_DEFECTO = 20;
const LIMITE_MAXIMO = 500;

// Si un nodo no manda nada en este tiempo se muestra fuera de línea
const MINUTOS_FUERA_LINEA = 3;

module.exports = {
  DB_CONFIG, HOST, PORT, API_PREFIX, HTTP, RANGOS_VARIABLE,
  MODOS, ESTADOS_ACTUADOR, ORIGENES_SOLICITUD, ESTADOS_FINALES_SOLICITUD,
  LIMITE_DEFECTO, LIMITE_MAXIMO, MINUTOS_FUERA_LINEA, SOLO_LECTURA
};
