// routers/nodo4.js · Nodo 4 Seguridad
// El PIR (entrada 41) detecta a una persona en el techo y pone la instalación
// en modo EMERGENCIA: el Nodo 1 pone el panel plano y el Nodo 3 bloquea la bomba.
// Integración final: el PIR está en la ESP32, que al detectar movimiento lleva el
// servo de inclinación (actuador 12) a 0° (panel vertical). La API regresa al
// modo del DIP switch tras TIEMPO_SIN_PRESENCIA segundos sin movimiento.
// Sergio Charles (A01199704).
const express = require('express');
const C = require('../RestApi-Equipo4-constants');
const {
  ErrorApi, transaccion, marcarEnLinea, leerUmbrales, leerModo, pool,
  esEntero, cambiarModo, guardarMedicion, guardarActuacion
} = require('../RestApi-Equipo4-db');

const router = express.Router();
const ID_NODO = 4;
const ID_ENTRADA_PIR = 41;
const ID_ENTRADA_DIP = 51;        // al salir de EMERGENCIA se vuelve al modo del DIP
const VARIABLE_PRESENCIA = 8;
const ID_ACTUADOR_SERVO = 41;
const TIPO_ACCION_SERVO = 3;       // tipo_accion: POSICION_SERVO (grados)

// GET /api/nodo4/configuracion
router.get('/nodo4/configuracion', async (req, res) => {
  const u = await leerUmbrales(ID_NODO);
  await marcarEnLinea(pool, ID_NODO);
  res.json({
    ok: true,
    idNodo: ID_NODO,
    tiempoSinPresenciaS: u.TIEMPO_SIN_PRESENCIA,   // segundos sin movimiento para salir de EMERGENCIA
    modo: (await leerModo()).modo
  });
});

// POST /api/nodo4/presencia   Body: { "tiempoNodoMs": 125000, "movimiento": 1 }
// (también acepta "detectado": true/false). El NodeMCU la manda cuando el PIR
// cambia y cada 10 s. En una sola transacción guarda la lectura y decide el modo:
//   movimiento = 1 → EMERGENCIA + evento INTRUSION
//   movimiento = 0 → modo del DIP + evento FIN_EMERGENCIA, solo si la emergencia la
//                    inició este nodo y ya pasaron TIEMPO_SIN_PRESENCIA segundos
//                    (umbral 41) desde el último movimiento
router.post('/nodo4/presencia', async (req, res) => {
  const { detectado, movimiento, tiempoNodoMs } = req.body ?? {};
  const hay = typeof detectado === 'boolean' ? detectado
    : (movimiento === 0 || movimiento === 1) ? movimiento === 1 : null;
  if (hay === null) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'Falta movimiento (0 o 1) o detectado (true o false)');
  }
  if (!esEntero(tiempoNodoMs)) throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'tiempoNodoMs debe ser entero');

  const u = await leerUmbrales(ID_NODO);
  const r = await transaccion(async conn => {
    const idMedicion = await guardarMedicion(conn, ID_ENTRADA_PIR, VARIABLE_PRESENCIA, hay ? 1 : 0, tiempoNodoMs);
    await marcarEnLinea(conn, ID_NODO);

    if (hay) {
      const cambio = await cambiarModo(conn, 'EMERGENCIA', {
        idNodo: ID_NODO, idEntrada: ID_ENTRADA_PIR, tipoEvento: 'INTRUSION',
        descripcion: 'Movimiento detectado en el techo: modo EMERGENCIA'
      });
      return { idMedicion, ...cambio };
    }

    // Sin movimiento: ¿la emergencia vigente es de este nodo y ya pasó el tiempo?
    const [[ultimo]] = await conn.query(
      `SELECT tipo FROM evento WHERE tipo IN ('INTRUSION', 'FIN_EMERGENCIA', 'CAMBIO_MODO')
        ORDER BY idEvento DESC LIMIT 1`
    );
    const [[t]] = await conn.query(
      `SELECT COALESCE(MAX(fechaRecepcion) <= LOCALTIMESTAMP - make_interval(secs => ?), TRUE) AS vencido
         FROM medicion WHERE idEntrada = ? AND valor = 1`,
      [u.TIEMPO_SIN_PRESENCIA, ID_ENTRADA_PIR]
    );
    if (ultimo?.tipo === 'INTRUSION' && t.vencido) {
      const [[dip]] = await conn.query(
        'SELECT valor FROM medicion WHERE idEntrada = ? ORDER BY idMedicion DESC LIMIT 1', [ID_ENTRADA_DIP]
      );
      const regreso = C.MODOS[dip?.valor] ?? 'AUTOMATICO';
      const cambio = await cambiarModo(conn, regreso, {
        idNodo: ID_NODO, idEntrada: ID_ENTRADA_PIR, tipoEvento: 'FIN_EMERGENCIA',
        descripcion: `${u.TIEMPO_SIN_PRESENCIA} s sin movimiento: vuelve a modo ${regreso}`
      });
      return { idMedicion, ...cambio };
    }
    return { idMedicion, cambio: false };
  });
  res.status(C.HTTP.CREADO).json({ ok: true, ...r, modo: (await leerModo()).modo });
});

// POST /api/nodo4/servo   Body: { "angulo": 100 }
// El NodeMCU la manda cuando el servo (actuador 41) llega a su posición.
router.post('/nodo4/servo', async (req, res) => {
  const { angulo } = req.body ?? {};
  if (!esEntero(angulo) || angulo > 180) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'angulo debe ser un entero de 0 a 180');
  }
  const { idActuacion } = await transaccion(conn => guardarActuacion(conn, {
    idActuador: ID_ACTUADOR_SERVO, idTipoAccion: TIPO_ACCION_SERVO,
    valorOrdenado: angulo, estadoActuador: angulo > 0 ? 'ENCENDIDO' : 'APAGADO'
  }));
  res.status(C.HTTP.CREADO).json({ ok: true, idActuacion, angulo });
});

module.exports = router;