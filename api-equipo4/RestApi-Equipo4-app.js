// RestApi-Equipo4-app.js
// Eco-Tracker IoT · TC1004B · Equipo 4 · API única para los 5 nodos
// Punto de entrada: crea el servidor, monta las rutas, maneja errores y lo enciende.
// Ejecutar con:  npm start
const express = require('express');
const path = require('path');
const C = require('./RestApi-Equipo4-constants');
const { pool, ErrorApi } = require('./RestApi-Equipo4-db');
const router = require('./RestApi-Equipo4-router');

const app = express();

// ---------- 1. Middlewares ----------
app.use(express.json({ limit: '10kb' }));   // las peticiones del NodeMCU pesan < 1 KB

// Bitácora: método, ruta, código, tiempo y cuerpo (evidencia para el video)
app.use((req, res, next) => {
  const inicio = Date.now();
  res.on('finish', () => {
    const cuerpo = ['POST', 'PUT'].includes(req.method) ? ' ' + JSON.stringify(req.body ?? {}) : '';
    console.log(`${new Date().toLocaleTimeString('es-MX')} ${req.method} ${req.originalUrl} → ${res.statusCode} (${Date.now() - inicio} ms)${cuerpo}`);
  });
  next();
});

// Versión pública (Render): solo se permite ver el dashboard; nada se modifica
app.get(`${C.API_PREFIX}/info`, (req, res) => res.json({ ok: true, soloLectura: C.SOLO_LECTURA }));
if (C.SOLO_LECTURA) {
  app.use(C.API_PREFIX, (req, res, next) => {
    if (req.method === 'GET' && req.path.startsWith('/dashboard')) return next();
    res.status(403).json({ ok: false, error: 'Versión pública de solo lectura' });
  });
}

// ---------- 2. Rutas ----------
// Dashboard (página estática): http://localhost:3000/dashboard
app.use('/dashboard', express.static(path.join(__dirname, 'public', 'dashboard')));
app.get('/', (req, res) => res.json({ ok: true, mensaje: `API Eco-Tracker IoT · Equipo 4. Endpoints en ${C.API_PREFIX}` }));
app.use(C.API_PREFIX, router);

// Ruta que no existe
app.use((req, res) => {
  res.status(C.HTTP.NO_ENCONTRADO).json({ ok: false, error: `No existe ${req.method} ${req.originalUrl}` });
});

// ---------- 3. Manejo de errores ----------
// Express 5 manda aquí cualquier error de una ruta async (no hace falta try/catch)
app.use((err, req, res, next) => {
  if (err instanceof ErrorApi) {                           // errores de validación de los routers
    return res.status(err.status).json({ ok: false, error: err.message });
  }
  if (err.type === 'entity.parse.failed') {
    return res.status(C.HTTP.PETICION_INVALIDA).json({ ok: false, error: 'JSON mal formado' });
  }
  if (err.code === '23503') {                                // llave foránea inexistente
    return res.status(C.HTTP.NO_ENCONTRADO).json({ ok: false, error: 'Algún id no existe en la BD' });
  }
  // CHECK, UNIQUE, texto donde va número, número demasiado grande
  if (['23514', '23505', '22P02', '22003', '22001'].includes(err.code)) {
    return res.status(C.HTTP.PETICION_INVALIDA).json({ ok: false, error: 'Dato rechazado por la base de datos' });
  }
  // Servidor apagado, sin red, contraseña o base incorrecta
  if (['ECONNREFUSED', 'ETIMEDOUT', 'ENOTFOUND', '28P01', '3D000'].includes(err.code) ||
      /timeout|terminated/i.test(err.message)) {
    console.error('Sin conexión con PostgreSQL:', err.message);
    return res.status(C.HTTP.BD_NO_DISPONIBLE).json({ ok: false, error: 'Base de datos no disponible' });
  }
  console.error('Error no controlado:', err);
  res.status(C.HTTP.ERROR_SERVIDOR).json({ ok: false, error: 'Error del servidor' });
});

// ---------- 4. Encender el servidor ----------
const servidor = app.listen(C.PORT, C.HOST, async () => {
  console.log(`API escuchando en http://localhost:${C.PORT}${C.API_PREFIX}`);
  try {
    await pool.query('SELECT 1');
    console.log(`Conectado a PostgreSQL → ${C.DB_CONFIG.user}@${C.DB_CONFIG.host}/${C.DB_CONFIG.database}`);
  } catch (e) {
    console.error('ATENCIÓN: no se pudo conectar a PostgreSQL:', e.message);
  }
  // Render (plan gratuito) se duerme tras 15 min sin visitas: se visita a sí mismo cada 10 min
  if (C.SOLO_LECTURA && process.env.RENDER_EXTERNAL_URL) {
    console.log('Modo SOLO LECTURA (versión pública)');
    setInterval(() => fetch(`${process.env.RENDER_EXTERNAL_URL}${C.API_PREFIX}/info`).catch(() => {}), 10 * 60 * 1000);
  }
});

// Cierre ordenado con Ctrl+C
process.on('SIGINT', async () => {
  console.log('\nCerrando API...');
  servidor.close();
  await pool.end().catch(() => {});
  process.exit(0);
});
