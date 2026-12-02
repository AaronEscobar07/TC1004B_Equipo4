// routers/nodo1.js · Nodo 1 Seguidor solar - Aarón Alejandro Escobar Villanueva A01199520
// Compara dos LDR (este 11, oeste 12) y mueve el servo horizontal (11); en
// modo EMERGENCIA pone el panel plano con el servo vertical (12).
// Lo demás lo guarda con las rutas genéricas:
//   POST /api/mediciones   { "idEntrada": 11, "tiempoNodoMs": ..., "lecturas": [{ "idVariable": 5, "valor": 610 }] }
//   POST /api/actuaciones  { "idActuador": 11, "idTipoAccion": 3, "valorOrdenado": 60 }
//   POST /api/eventos      { "idNodo": 1, "tipo": "SEGUIMIENTO_AJUSTE", "descripcion": "...", "idEntrada": 11 }
const express = require('express');
const { marcarEnLinea, leerUmbrales, leerModo, pool, transaccion, cambiarModo } = require('../RestApi-Equipo4-db');

const nodo2 = require('./nodo2');   // demostración del ventilador (la ESP32 la recibe aquí)

const router = express.Router();
const ID_NODO = 1;

// Botón "Mover servo: 0°" del dashboard. Cada orden incrementa este número; la ESP32 lo
// recibe en la configuración y, si cambió, lleva la inclinación a 0° (una sola vez).
let ordenInclinacionCero = 0;

// POST /api/nodo1/servo-cero   Body: {}
// Pone el modo MANUAL (sin emergencia: la bomba no se bloquea) y manda la inclinación a 0°.
// Se queda en MANUAL hasta que se elija otro modo (dashboard o DIP).
router.post('/nodo1/servo-cero', async (req, res) => {
  const r = await transaccion(conn => cambiarModo(conn, 'MANUAL', {
    idNodo: ID_NODO, descripcion: 'Dashboard: inclinación a 0°, modo MANUAL'
  }));
  ordenInclinacionCero++;
  res.status(201).json({ ok: true, modo: 'MANUAL', ordenInclinacionCero, ...r });
});

// GET /api/nodo1/configuracion
// El NodeMCU la pide al arrancar y cada cierto tiempo: umbrales (tabla umbral)
// y si debe poner el panel plano (modo EMERGENCIA, lo activa el Nodo 4).
router.get('/nodo1/configuracion', async (req, res) => {
  const u = await leerUmbrales(ID_NODO);
  const { modo } = await leerModo();
  await marcarEnLinea(pool, ID_NODO);
  res.json({
    ok: true,
    idNodo: ID_NODO,
    ldrDiferencia: u.LDR_DIFERENCIA,   // diferencia mínima entre LDR para mover el servo
    pasoServo: u.PASO_SERVO,           // grados por ajuste
    modo,
    panelPlano: modo === 'EMERGENCIA',
    ventiladorDemoS: nodo2.demoRestanteS(),   // > 0: encender el ventilador esos segundos
    ordenInclinacionCero                      // si cambia: inclinación a 0° (botón del dashboard)
  });
});

module.exports = router;
