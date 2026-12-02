// routers/nodo4.js · Nodo 4 Seguridad
// El PIR (entrada 41) detecta a una persona en el techo y pone la instalación
// en modo EMERGENCIA: el Nodo 1 pone el panel plano y el Nodo 3 bloquea la bomba.
// Integración final: el PIR está en la ESP32. La emergencia por PIR se confirma o se
// termina desde el dashboard (ver "Alerta del PIR" más abajo).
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

// ---------- Alerta del PIR (demostración) ----------
// 1) El PIR detecta movimiento -> EMERGENCIA (evento INTRUSION) y empieza un bloqueo de
//    BLOQUEO_PIR segundos (umbral 42, 480 = 8 min) en el que el PIR no puede volver a activarla.
// 2) A los ALERTA_PIR_PREGUNTA segundos (umbral 43, 10 s) el dashboard pregunta "¿sigue en alerta?":
//      Sí -> sigue en EMERGENCIA y vuelve a preguntar en otros ALERTA_PIR_PREGUNTA segundos
//      No -> vuelve a AUTOMATICO (evento FIN_EMERGENCIA); el bloqueo de 8 min sigue corriendo
// El estado vive en la memoria de la API local (la copia pública de Render no lo usa).
const alerta = { activa: false, preguntarEn: 0, bloqueoHasta: 0 };

async function tiemposAlerta() {
  const u = await leerUmbrales(ID_NODO);
  return { preguntaS: Number(u.ALERTA_PIR_PREGUNTA ?? 10), bloqueoS: Number(u.BLOQUEO_PIR ?? 480) };
}

// Estado para el dashboard (modo = modo vigente)
router.estadoAlerta = modo => {
  const ahora = Date.now();
  if (alerta.activa && modo !== 'EMERGENCIA') alerta.activa = false;   // la cambiaron el DIP o el dashboard
  return {
    activa: alerta.activa,
    preguntar: alerta.activa && ahora >= alerta.preguntarEn,
    segundosParaPreguntar: alerta.activa ? Math.max(0, Math.ceil((alerta.preguntarEn - ahora) / 1000)) : 0,
    bloqueoRestanteS: Math.max(0, Math.ceil((alerta.bloqueoHasta - ahora) / 1000))
  };
};

// POST /api/nodo4/presencia   Body: { "tiempoNodoMs": 125000, "movimiento": 1 }
// La ESP32 la manda cuando el PIR cambia y cada 10 s. Siempre guarda la lectura;
// solo activa la EMERGENCIA si hay movimiento y el PIR no está bloqueado.
router.post('/nodo4/presencia', async (req, res) => {
  const { detectado, movimiento, tiempoNodoMs } = req.body ?? {};
  const hay = typeof detectado === 'boolean' ? detectado
    : (movimiento === 0 || movimiento === 1) ? movimiento === 1 : null;
  if (hay === null) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'Falta movimiento (0 o 1) o detectado (true o false)');
  }
  if (!esEntero(tiempoNodoMs)) throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'tiempoNodoMs debe ser entero');

  const { preguntaS, bloqueoS } = await tiemposAlerta();
  const ahora = Date.now();
  const bloqueado = ahora < alerta.bloqueoHasta;

  const r = await transaccion(async conn => {
    const idMedicion = await guardarMedicion(conn, ID_ENTRADA_PIR, VARIABLE_PRESENCIA, hay ? 1 : 0, tiempoNodoMs);
    await marcarEnLinea(conn, ID_NODO);
    if (!hay || bloqueado) return { idMedicion, cambio: false, bloqueado };

    const cambio = await cambiarModo(conn, 'EMERGENCIA', {
      idNodo: ID_NODO, idEntrada: ID_ENTRADA_PIR, tipoEvento: 'INTRUSION',
      descripcion: `Movimiento detectado: modo EMERGENCIA (PIR bloqueado ${bloqueoS} s)`
    });
    if (cambio.cambio) {
      alerta.activa = true;
      alerta.preguntarEn = ahora + preguntaS * 1000;
      alerta.bloqueoHasta = ahora + bloqueoS * 1000;
    }
    return { idMedicion, ...cambio, bloqueado: false };
  });
  res.status(C.HTTP.CREADO).json({ ok: true, ...r, modo: (await leerModo()).modo });
});

// GET /api/nodo4/alerta
router.get('/nodo4/alerta', async (req, res) => {
  res.json({ ok: true, ...router.estadoAlerta((await leerModo()).modo) });
});

// POST /api/nodo4/alerta   Body: { "sigue": true | false }   (respuesta desde el dashboard)
router.post('/nodo4/alerta', async (req, res) => {
  const { sigue } = req.body ?? {};
  if (typeof sigue !== 'boolean') throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'sigue debe ser true o false');
  const { modo } = await leerModo();
  if (!router.estadoAlerta(modo).activa) throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'No hay una alerta del PIR activa');

  const { preguntaS } = await tiemposAlerta();
  if (sigue) {
    alerta.preguntarEn = Date.now() + preguntaS * 1000;
    return res.json({ ok: true, modo, siguePreguntaEnS: preguntaS });
  }
  await transaccion(conn => cambiarModo(conn, 'AUTOMATICO', {
    idNodo: ID_NODO, idEntrada: ID_ENTRADA_PIR, tipoEvento: 'FIN_EMERGENCIA',
    descripcion: 'Confirmado desde el dashboard: sin riesgo, vuelve a AUTOMATICO'
  }));
  alerta.activa = false;
  res.json({ ok: true, modo: 'AUTOMATICO', bloqueoRestanteS: router.estadoAlerta('AUTOMATICO').bloqueoRestanteS });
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