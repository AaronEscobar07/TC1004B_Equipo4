// routers/nodo2.js · Nodo 2 Térmico (inversor) · Augusto Valentín Ravelo (A00843659)
// Rutas propias del Nodo 2. Las genéricas (/mediciones, /eventos...) están en
// RestApi-Equipo4-router.js. Se conservan las URLs de la Etapa 3 para que el
// .ino del Nodo 2 funcione sin cambios.
const express = require('express');
const C = require('../RestApi-Equipo4-constants');
const {
  ErrorApi, transaccion, marcarEnLinea, leerUmbrales, leerModo, pool,
  esNumero, guardarActuacion
} = require('../RestApi-Equipo4-db');

const router = express.Router();

const ID_NODO = 2;
const ID_ENTRADA_DHT = 21;
const ID_ACTUADOR_VENTILADOR = 21;
const TIPO_ACCION_VENTILADOR = 2;          // tipo_accion: VENTILADOR (1 = ON, 0 = OFF)
const INTERVALO_ENVIO_MS = 60000;          // 1 medición por minuto
const INTERVALO_CONFIG_MS = 300000;        // vuelve a pedir la configuración cada 5 min

// GET /api/nodo2/configuracion
// Mismo formato que en la Etapa 3, pero los umbrales ahora salen de la tabla
// umbral (21 TEMP_ENCENDER, 22 TEMP_APAGAR). Se cambian con PUT /api/umbrales/21.
router.get('/nodo2/configuracion', async (req, res) => {
  const u = await leerUmbrales(ID_NODO);
  await marcarEnLinea(pool, ID_NODO);
  res.json({
    ok: true,
    idNodo: ID_NODO,
    umbralEncender: u.TEMP_ENCENDER,
    umbralApagar: u.TEMP_APAGAR,
    intervaloEnvioMs: INTERVALO_ENVIO_MS,
    intervaloConfigMs: INTERVALO_CONFIG_MS,
    modo: (await leerModo()).modo
  });
});

// POST /api/nodo2/ventilador/demostracion   Body: { "segundos": 15 }
// Enciende el ventilador unos segundos sin importar la temperatura (demostración
// desde el dashboard). Se guarda en memoria; la ESP32 lo recibe en GET /nodo1/configuracion.
let demoHasta = 0;
router.post('/nodo2/ventilador/demostracion', (req, res) => {
  const segundos = req.body?.segundos ?? 15;
  if (!Number.isInteger(segundos) || segundos < 1 || segundos > 60) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'segundos debe ser un entero de 1 a 60');
  }
  demoHasta = Date.now() + segundos * 1000;
  res.status(C.HTTP.CREADO).json({ ok: true, segundos });
});
router.demoRestanteS = () => Math.max(0, Math.ceil((demoHasta - Date.now()) / 1000));

// GET /api/nodo2/estado → ahora es el genérico /api/nodos/2/estado
router.get('/nodo2/estado', (req, res) => res.redirect(`${C.API_PREFIX}/nodos/${ID_NODO}/estado`));

// POST /api/actuaciones del ventilador (idActuador 21)
// Body: { "idActuador": 21, "idTipoAccion": 2, "valorOrdenado": 1, "temperatura": 36.0 }
// Además de la actuación, actualiza el estado del ventilador y registra el
// evento TEMP_ALTA / TEMP_NORMAL ligado al DHT11. Otros actuadores siguen al genérico.
router.post('/actuaciones', async (req, res, next) => {
  const { idActuador, idTipoAccion, valorOrdenado, temperatura, demostracion } = req.body ?? {};
  if (idActuador !== ID_ACTUADOR_VENTILADOR) return next();   // no es del Nodo 2

  if (idTipoAccion !== TIPO_ACCION_VENTILADOR) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'idTipoAccion debe ser 2 (VENTILADOR)');
  }
  if (valorOrdenado !== 0 && valorOrdenado !== 1) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'valorOrdenado debe ser 0 (OFF) o 1 (ON)');
  }
  if (temperatura !== undefined && !esNumero(temperatura)) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'temperatura debe ser numérica');
  }

  const encender = valorOrdenado === 1;
  const u = await leerUmbrales(ID_NODO);
  const t = esNumero(temperatura) ? temperatura.toFixed(1) : '?';
  const tipo = encender ? 'TEMP_ALTA' : 'TEMP_NORMAL';
  const descripcion = demostracion === true
    ? `Demostración desde el dashboard (${t} °C): ventilador ${encender ? 'encendido' : 'apagado'}`
    : encender
      ? `Inversor a ${t} °C (> ${u.TEMP_ENCENDER} °C): ventilador encendido`
      : `Inversor a ${t} °C (< ${u.TEMP_APAGAR} °C): ventilador apagado`;

  const r = await transaccion(async conn => {
    const { idActuacion } = await guardarActuacion(conn, {
      idActuador, idTipoAccion, valorOrdenado, estadoActuador: encender ? 'ENCENDIDO' : 'APAGADO'
    });
    const [ev] = await conn.execute('INSERT INTO evento (tipo, descripcion, idNodo) VALUES (?, ?, ?)',
      [tipo, descripcion, ID_NODO]);
    await conn.execute('INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (?, ?)',
      [ev.insertId, ID_ENTRADA_DHT]);
    return { idActuacion, idEvento: ev.insertId };
  });
  res.status(C.HTTP.CREADO).json({ ok: true, ...r, estado: encender ? 'ENCENDIDO' : 'APAGADO' });
});

module.exports = router;
