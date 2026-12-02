// routers/dashboard.js · Dashboard de Eco-Tracker IoT · TC1004B · Equipo 4
// Un solo endpoint que regresa todo lo que muestra el dashboard (tarjetas, alertas,
// gráficas y estado de los actuadores) para un periodo:
//   GET /api/dashboard?horas=24&fecha=2026-11-18&idNodo=3
//     horas  : 1 a 168 (por defecto 24)
//     fecha  : día que se quiere ver (opcional). Sin fecha o con la de hoy = hasta ahora.
//     idNodo : 1 a 5 para filtrar la gráfica de lecturas (opcional)
// Los controles del dashboard usan rutas que ya existían:
//   POST /api/solicitudes (lavado) y PUT /api/modo (modo y color del LED).
const express = require('express');
const C = require('../RestApi-Equipo4-constants');
const { pool, ErrorApi, leerUmbrales, leerModo } = require('../RestApi-Equipo4-db');
const nodo4 = require('./nodo4');   // estado de la alerta del PIR

const router = express.Router();

// Sensores de cada gráfica (convención nodo × 10 + n)
const SERIES = {
  temperatura:  { idEntrada: 21, idVariable: 1 },
  humedad:      { idEntrada: 21, idVariable: 2 },
  nivel:        { idEntrada: 31, idVariable: 3 },
  voltSeguidor: { idEntrada: 22, idVariable: 6 },
  voltFijo:     { idEntrada: 23, idVariable: 6 }
};
const PUNTOS_POR_SERIE = 120;   // las series se promedian en intervalos para no mandar miles de puntos
const BARRAS = 8;               // barras de "lecturas por intervalo"

// Agrupa un timestamp en intervalos de 'seg' segundos (funciona en cualquier versión de PostgreSQL)
const INTERVALO = `(TIMESTAMP 'epoch' + floor(extract(epoch FROM m.fechaRecepcion) / ?) * ? * INTERVAL '1 second')`;

router.get('/dashboard', async (req, res) => {
  const horas = Math.min(Math.max(parseInt(req.query.horas, 10) || 24, 1), 168);
  const fecha = /^\d{4}-\d{2}-\d{2}$/.test(req.query.fecha ?? '') ? req.query.fecha : null;
  const idNodo = parseInt(req.query.idNodo, 10);
  if (req.query.idNodo && !(idNodo >= 1 && idNodo <= 5)) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'idNodo debe ser de 1 a 5');
  }

  // Límites del periodo: termina ahora o al final del día elegido
  const [[lim]] = await pool.query(
    `SELECT LOCALTIMESTAMP(0) AS ahora,
            CASE WHEN ?::date IS NULL THEN LOCALTIMESTAMP(0)
                 ELSE LEAST(LOCALTIMESTAMP(0), ?::date + INTERVAL '1 day' - INTERVAL '1 second') END AS hasta`,
    [fecha, fecha]
  );
  const [[d]] = await pool.query('SELECT (?::timestamp - make_interval(hours => ?))::timestamp(0) AS desde', [lim.hasta, horas]);
  const { ahora, hasta } = lim;
  const desde = d.desde;

  // 1) Última lectura de cada sensor y variable (tarjetas y alertas)
  const [ultimas] = await pool.query(
    `SELECT DISTINCT ON (m.idEntrada, m.idVariable)
            m.idEntrada, de.idNodo, de.tipo AS sensor, v.nombre AS variable, m.valor, m.fechaRecepcion
       FROM medicion m
       JOIN dispositivo_entrada de ON de.idEntrada = m.idEntrada
       JOIN variable v ON v.idVariable = m.idVariable
      WHERE m.fechaRecepcion <= ?
      ORDER BY m.idEntrada, m.idVariable, m.idMedicion DESC`,
    [hasta]
  );
  const [[pir]] = await pool.query(
    'SELECT MAX(fechaRecepcion) AS ultima FROM medicion WHERE idEntrada = 41 AND valor = 1 AND fechaRecepcion <= ?',
    [hasta]
  );

  // 2) Series promediadas por intervalo
  const seg = Math.max(Math.ceil(horas * 3600 / PUNTOS_POR_SERIE), 1);
  const series = {};
  for (const [nombre, s] of Object.entries(SERIES)) {
    const [filas] = await pool.query(
      `SELECT ${INTERVALO} AS t, ROUND(AVG(m.valor), 2) AS valor
         FROM medicion m
        WHERE m.idEntrada = ? AND m.idVariable = ? AND m.fechaRecepcion BETWEEN ? AND ?
        GROUP BY t ORDER BY t`,
      [seg, seg, s.idEntrada, s.idVariable, desde, hasta]
    );
    series[nombre] = filas.map(f => [f.t, Number(f.valor)]);
  }

  // 3) Lecturas recibidas por intervalo (todas o de un nodo)
  const segBarra = Math.ceil(horas * 3600 / BARRAS);
  const [barras] = await pool.query(
    `SELECT ${INTERVALO} AS t, COUNT(*) AS total
       FROM medicion m
       JOIN dispositivo_entrada de ON de.idEntrada = m.idEntrada
      WHERE m.fechaRecepcion BETWEEN ? AND ? ${idNodo ? 'AND de.idNodo = ?' : ''}
      GROUP BY t ORDER BY t`,
    idNodo ? [segBarra, segBarra, desde, hasta, idNodo] : [segBarra, segBarra, desde, hasta]
  );

  // 4) PIR: lecturas con movimiento y porcentaje por día (últimos 7 días)
  const [pirDias] = await pool.query(
    `SELECT m.fechaRecepcion::date AS dia,
            SUM(CASE WHEN m.valor = 1 THEN 1 ELSE 0 END) AS movimiento,
            COUNT(*) AS total
       FROM medicion m
      WHERE m.idEntrada = 41 AND m.fechaRecepcion > ?::timestamp - INTERVAL '7 days' AND m.fechaRecepcion <= ?
      GROUP BY dia ORDER BY dia`,
    [hasta, hasta]
  );

  // 5) Actuadores: bomba (31), servos (11 y 12), ventilador (21)
  const [[bomba]] = await pool.query(
    `SELECT COUNT(*) FILTER (WHERE fechaRecepcion::date = ?::date) AS hoy, MAX(fechaRecepcion) AS ultima
       FROM actuacion WHERE idActuador = 31 AND fechaRecepcion <= ?`,
    [hasta, hasta]
  );
  const [[pendientes]] = await pool.query("SELECT COUNT(*) AS total FROM solicitud_lavado WHERE estado = 'PENDIENTE'");
  const [[servos]] = await pool.query(
    `SELECT COUNT(*) FILTER (WHERE fechaRecepcion::date = ?::date) AS hoy,
            (SELECT valorOrdenado FROM actuacion WHERE idActuador = 12 AND fechaRecepcion <= ? ORDER BY idActuacion DESC LIMIT 1) AS inclinacion,
            (SELECT valorOrdenado FROM actuacion WHERE idActuador = 11 AND fechaRecepcion <= ? ORDER BY idActuacion DESC LIMIT 1) AS horizontal,
            MAX(fechaRecepcion) AS ultima
       FROM actuacion WHERE idActuador IN (11, 12) AND fechaRecepcion <= ?`,
    [hasta, hasta, hasta, hasta]
  );
  const [[vent]] = await pool.query(
    'SELECT valorOrdenado AS valor, fechaRecepcion AS ultima FROM actuacion WHERE idActuador = 21 AND fechaRecepcion <= ? ORDER BY idActuacion DESC LIMIT 1',
    [hasta]
  );
  const [[tanque]] = await pool.query('SELECT alturaUtilCm FROM tanque WHERE idNodoLimpieza = 3');

  // Umbrales de todos los nodos en un objeto { NOMBRE: valor }
  const umbrales = {};
  for (const n of [1, 2, 3, 4]) Object.assign(umbrales, await leerUmbrales(n));

  const modoVigente = (await leerModo()).modo;
  res.json({
    ok: true,
    ahora, desde, hasta, horas,
    enVivo: fecha === null || hasta === ahora,
    modo: modoVigente,
    alertaPir: nodo4.estadoAlerta(modoVigente),
    umbrales,
    alturaUtilCm: tanque?.alturaUtilCm ?? 7,
    ultimas,
    pirUltimoMovimiento: pir.ultima,
    series,
    barras: barras.map(b => ({ t: b.t, total: Number(b.total) })),
    pirDias: pirDias.map(p => ({ dia: p.dia, movimiento: Number(p.movimiento), total: Number(p.total) })),
    actuadores: {
      bomba: { hoy: Number(bomba.hoy), ultima: bomba.ultima, pendientes: Number(pendientes.total) },
      servos: { hoy: Number(servos.hoy), inclinacion: servos.inclinacion, horizontal: servos.horizontal, ultima: servos.ultima },
      ventilador: vent ? { encendido: vent.valor === 1, ultima: vent.ultima } : null
    }
  });
});

module.exports = router;
