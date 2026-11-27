// routers/nodo3.js · Nodo 3 Limpieza (tanque y bomba) · Sol Vaccarezza Cano (A00843852)
// Solicitudes de lavado: el dashboard/Postman crea la orden, el NodeMCU la
// consulta cada 5 s, la ejecuta o la rechaza, y reporta cómo terminó.
const express = require('express');
const C = require('../RestApi-Equipo4-constants');
const { ErrorApi, marcarEnLinea, leerUmbrales, leerModo, pool, esEntero, leerLimite } = require('../RestApi-Equipo4-db');

const router = express.Router();
const MODOS_SIN_LAVADO = ['EMERGENCIA', 'MANTENIMIENTO'];

// POST /api/solicitudes   Body: { "origen": "DASHBOARD", "idUsuario": 1 }
router.post('/solicitudes', async (req, res) => {
  const { origen, idUsuario } = req.body ?? {};
  if (!C.ORIGENES_SOLICITUD.includes(origen)) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, `origen debe ser ${C.ORIGENES_SOLICITUD.join(', ')}`);
  }
  if (idUsuario != null && !esEntero(idUsuario)) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'idUsuario debe ser entero');
  }
  const [r] = await pool.execute('INSERT INTO solicitud_lavado (origen, idUsuario) VALUES (?, ?)',
    [origen, idUsuario ?? null]);
  res.status(C.HTTP.CREADO).json({ ok: true, idSolicitud: r.insertId, estado: 'PENDIENTE' });
});

// GET /api/solicitudes?estado=PENDIENTE&limite=20   (para el dashboard)
router.get('/solicitudes', async (req, res) => {
  const { estado } = req.query;
  const [filas] = await pool.query(
    `SELECT idSolicitud, fechaCreacion, origen, estado, motivoRechazo, idUsuario
       FROM solicitud_lavado ${estado ? 'WHERE estado = ?' : ''}
      ORDER BY idSolicitud DESC LIMIT ?`,
    estado ? [estado, leerLimite(req)] : [leerLimite(req)]
  );
  res.json({ ok: true, total: filas.length, solicitudes: filas });
});

// GET /api/nodos/3/solicitud-pendiente
// El NodeMCU recibe su configuración (tanque + umbrales) y la orden más antigua.
// "config" conserva el formato de la Etapa 3, así que el .ino no cambia.
router.get('/nodos/:idNodo/solicitud-pendiente', async (req, res) => {
  const idNodo = Number(req.params.idNodo);
  const [[tanque]] = await pool.query('SELECT alturaUtilCm FROM tanque WHERE idNodoLimpieza = ?', [idNodo]);
  if (!tanque) throw new ErrorApi(C.HTTP.NO_ENCONTRADO, `El nodo ${idNodo} no tiene tanque`);

  const umbrales = await leerUmbrales(idNodo);
  const { modo } = await leerModo();
  await marcarEnLinea(pool, idNodo);
  let [[sol]] = await pool.query(
    `SELECT idSolicitud, origen, fechaCreacion FROM solicitud_lavado
      WHERE estado = 'PENDIENTE' ORDER BY idSolicitud LIMIT 1`
  );

  // Seguridad: con una persona en el techo (EMERGENCIA) o en MANTENIMIENTO no se
  // bombea. La API rechaza la orden y el NodeMCU no la recibe.
  if (sol && MODOS_SIN_LAVADO.includes(modo)) {
    await pool.execute(
      "UPDATE solicitud_lavado SET estado = 'RECHAZADA', motivoRechazo = ? WHERE idSolicitud = ? AND estado = 'PENDIENTE'",
      [`Modo ${modo} activo: lavado bloqueado`, sol.idSolicitud]
    );
    await pool.execute('INSERT INTO evento (tipo, descripcion, idNodo) VALUES (?, ?, ?)',
      ['LAVADO_RECHAZADO', `Solicitud ${sol.idSolicitud}: modo ${modo} activo`, idNodo]);
    sol = null;
  }

  res.json({
    ok: true,
    config: { alturaUtilCm: tanque.alturaUtilCm, nivelMinimoCm: umbrales.NIVEL_MINIMO },
    umbrales,
    modo,
    solicitud: sol ?? null
  });
});

// PUT /api/solicitudes/7   Body: { "estado": "RECHAZADA", "motivoRechazo": "Nivel 1.2 cm < mínimo 2.0 cm" }
router.put('/solicitudes/:idSolicitud', async (req, res) => {
  const idSolicitud = Number(req.params.idSolicitud);
  const { estado, motivoRechazo } = req.body ?? {};
  if (!C.ESTADOS_FINALES_SOLICITUD.includes(estado)) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, `estado debe ser ${C.ESTADOS_FINALES_SOLICITUD.join(', ')}`);
  }
  // AND estado = 'PENDIENTE' evita cerrar (y ejecutar) la misma orden dos veces
  const [r] = await pool.execute(
    "UPDATE solicitud_lavado SET estado = ?, motivoRechazo = ? WHERE idSolicitud = ? AND estado = 'PENDIENTE'",
    [estado, motivoRechazo ?? null, idSolicitud]
  );
  if (r.affectedRows === 0) {
    throw new ErrorApi(C.HTTP.CONFLICTO, 'La solicitud no existe o ya estaba cerrada');
  }
  res.json({ ok: true, idSolicitud, estado });
});

module.exports = router;
