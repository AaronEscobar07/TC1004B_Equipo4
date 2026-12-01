// routers/nodo5.js · Nodo 5 Gateway de control · Catalina Maiz Carrillo (A01724333)
// Con el DIP switch (entrada 51) el usuario elige el modo de operación y el
// LED RGB (actuador 51) lo muestra. El potenciómetro (entrada 52) se guarda con
// la ruta genérica POST /api/mediciones (variable 10).
//   DIP y LED: 0 = AUTOMATICO (verde) · 1 = MANUAL (azul) · 2 = MANTENIMIENTO (azul parpadeando) · 3 = EMERGENCIA (rojo)
const express = require('express');
const C = require('../RestApi-Equipo4-constants');
const {
  ErrorApi, transaccion, marcarEnLinea, leerModo, pool,
  esEntero, cambiarModo, guardarMedicion, guardarActuacion
} = require('../RestApi-Equipo4-db');

const router = express.Router();
const ID_NODO = 5;
const ID_ENTRADA_DIP = 51;
const ID_ACTUADOR_LED = 51;
const VARIABLE_MODO_DIP = 9;
const TIPO_ACCION_COLOR_LED = 4;
const COLORES = ['verde', 'azul', 'azul parpadeando', 'rojo'];   // mismo orden que C.MODOS (LED de 3 colores)

// GET /api/nodo5/configuracion
// Modo vigente y su código, para que el LED muestre el modo aunque lo haya
// cambiado otro nodo (por ejemplo el Nodo 4 al detectar a una persona).
router.get('/nodo5/configuracion', async (req, res) => {
  const { modo } = await leerModo();
  const codigo = C.MODOS.indexOf(modo);
  await marcarEnLinea(pool, ID_NODO);
  res.json({ ok: true, idNodo: ID_NODO, modo, codigoModo: codigo, colorLed: COLORES[codigo] });
});

// POST /api/nodo5/modo   Body: { "dip": 1, "tiempoNodoMs": 125000 }
// El NodeMCU la manda cuando cambia el DIP. En una sola transacción guarda la
// lectura, cambia el modo (evento CAMBIO_MODO) y registra el color del LED.
router.post('/nodo5/modo', async (req, res) => {
  const { dip, tiempoNodoMs } = req.body ?? {};
  if (!esEntero(dip) || dip >= C.MODOS.length) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, `dip debe ser un entero de 0 a ${C.MODOS.length - 1}`);
  }
  if (!esEntero(tiempoNodoMs)) throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'tiempoNodoMs debe ser entero');

  const modo = C.MODOS[dip];
  const r = await transaccion(async conn => {
    await guardarMedicion(conn, ID_ENTRADA_DIP, VARIABLE_MODO_DIP, dip, tiempoNodoMs);
    await marcarEnLinea(conn, ID_NODO);
    const [[actual]] = await conn.query(
      'SELECT modo FROM periodo_modo WHERE fechaFin IS NULL ORDER BY fechaInicio DESC LIMIT 1'
    );
    const anterior = actual?.modo ?? 'AUTOMATICO';
    const cambio = await cambiarModo(conn, modo, {
      idNodo: ID_NODO, idEntrada: ID_ENTRADA_DIP, descripcion: `${anterior} → ${modo} (DIP = ${dip})`
    });
    if (cambio.cambio) {
      await guardarActuacion(conn, {
        idActuador: ID_ACTUADOR_LED, idTipoAccion: TIPO_ACCION_COLOR_LED,
        valorOrdenado: dip, estadoActuador: 'ENCENDIDO'
      });
    }
    return cambio;
  });
  res.status(C.HTTP.CREADO).json({ ok: true, modo, codigoModo: dip, colorLed: COLORES[dip], ...r });
});

// POST /api/nodo5/lavado   Body: {}   (botón del gateway)
// Crea una solicitud de lavado MANUAL para el Nodo 3 y registra el evento.
router.post('/nodo5/lavado', async (req, res) => {
  const idSolicitud = await transaccion(async conn => {
    const [s] = await conn.execute("INSERT INTO solicitud_lavado (origen) VALUES ('MANUAL')");
    await conn.execute('INSERT INTO evento (tipo, descripcion, idNodo) VALUES (?, ?, ?)',
      ['LAVADO_SOLICITADO', `Solicitud manual ${s.insertId} desde el gateway`, ID_NODO]);
    await marcarEnLinea(conn, ID_NODO);
    return s.insertId;
  });
  res.status(C.HTTP.CREADO).json({ ok: true, idSolicitud, estado: 'PENDIENTE' });
});

module.exports = router;
