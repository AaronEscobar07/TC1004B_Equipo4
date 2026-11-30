// RestApi-Equipo4-router.js
// Eco-Tracker IoT · TC1004B · Equipo 4 · API única para los 5 nodos
// Endpoints comunes a todos los nodos. Lo propio de cada nodo vive en
// routers/nodoN.js y se monta primero, así puede atender sus casos especiales.
// El app monta todo bajo /api: '/mediciones' aquí = '/api/mediciones' afuera.
//
//   GET  /salud                      API y PostgreSQL vivos
//   GET  /nodos                      Los 5 nodos y si están en línea
//   GET  /nodos/:idNodo/estado       Últimas lecturas, actuadores, umbrales
//   GET  /nodos/:idNodo/umbrales     Umbrales del nodo { NOMBRE: valor }
//   PUT  /umbrales/:idUmbral         Cambia un umbral (dentro de su rango)
//   GET  /modo    PUT /modo          Modo de operación vigente / cambiarlo
//   POST /mediciones   GET /mediciones
//   POST /eventos      GET /eventos
//   POST /actuaciones  GET /actuaciones
const express = require('express');
const C = require('./RestApi-Equipo4-constants');
const {
  pool, ErrorApi, transaccion, marcarEnLinea, leerUmbrales, leerModo,
  esEntero, esNumero, leerLimite, validarActuacion, guardarActuacion, cambiarModo
} = require('./RestApi-Equipo4-db');

const router = express.Router();

// ---------- Rutas propias de cada nodo (van primero) ----------
for (const n of [1, 2, 3, 4, 5]) {
  router.use(require(`./routers/nodo${n}`));
}
// Datos del dashboard (GET /api/dashboard)
router.use(require('./routers/dashboard'));

// ---------- Sistema ----------
router.get('/salud', async (req, res) => {
  const [[fila]] = await pool.query('SELECT LOCALTIMESTAMP(0) AS horaServidor');
  res.json({ ok: true, bd: 'conectada', horaServidor: fila.horaServidor });
});

// Un nodo está en línea si mandó algo en los últimos MINUTOS_FUERA_LINEA
const SQL_ULTIMA_ACTIVIDAD = `
  GREATEST(
    COALESCE((SELECT MAX(m.fechaRecepcion) FROM medicion m
               JOIN dispositivo_entrada d ON d.idEntrada = m.idEntrada
              WHERE d.idNodo = n.idNodo), '1970-01-01'),
    COALESCE((SELECT MAX(e.fechaRecepcion) FROM evento e WHERE e.idNodo = n.idNodo), '1970-01-01'),
    COALESCE((SELECT MAX(a.fechaRecepcion) FROM actuacion a
               JOIN actuador ac ON ac.idActuador = a.idActuador
              WHERE ac.idNodo = n.idNodo), '1970-01-01'))`;

router.get('/nodos', async (req, res) => {
  const [filas] = await pool.query(
    `SELECT n.idNodo, n.nombre, n.funcion,
            NULLIF(${SQL_ULTIMA_ACTIVIDAD}, '1970-01-01') AS ultimaActividad,
            ${SQL_ULTIMA_ACTIVIDAD} >= LOCALTIMESTAMP - make_interval(mins => ?) AS enLinea
       FROM nodo n ORDER BY n.idNodo`,
    [C.MINUTOS_FUERA_LINEA]
  );
  res.json({ ok: true, nodos: filas.map(f => ({ ...f, enLinea: Boolean(f.enLinea) })) });
});

router.get('/nodos/:idNodo/estado', async (req, res) => {
  const idNodo = Number(req.params.idNodo);
  const [[nodo]] = await pool.query(
    `SELECT n.idNodo, n.nombre, n.funcion,
            NULLIF(${SQL_ULTIMA_ACTIVIDAD}, '1970-01-01') AS ultimaActividad,
            ${SQL_ULTIMA_ACTIVIDAD} >= LOCALTIMESTAMP - make_interval(mins => ?) AS enLinea
       FROM nodo n WHERE n.idNodo = ?`,
    [C.MINUTOS_FUERA_LINEA, idNodo]
  );
  if (!nodo) throw new ErrorApi(C.HTTP.NO_ENCONTRADO, `No existe el nodo ${idNodo}`);

  // Última lectura de cada variable de cada sensor del nodo
  const [lecturas] = await pool.query(
    `SELECT m.idEntrada, d.tipo AS sensor, v.nombre AS variable, m.valor, v.unidad, m.fechaRecepcion
       FROM medicion m
       JOIN variable v            ON v.idVariable = m.idVariable
       JOIN dispositivo_entrada d ON d.idEntrada  = m.idEntrada
      WHERE m.idMedicion IN (SELECT MAX(m2.idMedicion) FROM medicion m2
                               JOIN dispositivo_entrada d2 ON d2.idEntrada = m2.idEntrada
                              WHERE d2.idNodo = ? GROUP BY m2.idEntrada, m2.idVariable)
      ORDER BY m.idEntrada, v.idVariable`,
    [idNodo]
  );
  const [actuadores] = await pool.query(
    'SELECT idActuador, tipo, estado FROM actuador WHERE idNodo = ? ORDER BY idActuador', [idNodo]
  );
  res.json({
    ok: true,
    nodo: { ...nodo, enLinea: Boolean(nodo.enLinea) },
    ultimasLecturas: lecturas,
    actuadores,
    umbrales: await leerUmbrales(idNodo)
  });
});

// ---------- Umbrales ----------
// GET /api/nodos/2/umbrales → { "ok": true, "umbrales": { "TEMP_ENCENDER": 35, "TEMP_APAGAR": 32 } }
router.get('/nodos/:idNodo/umbrales', async (req, res) => {
  const idNodo = Number(req.params.idNodo);
  const umbrales = await leerUmbrales(idNodo);
  if (Object.keys(umbrales).length === 0) {
    throw new ErrorApi(C.HTTP.NO_ENCONTRADO, `El nodo ${idNodo} no tiene umbrales`);
  }
  await marcarEnLinea(pool, idNodo);
  res.json({ ok: true, idNodo, umbrales });
});

// PUT /api/umbrales/21   Body: { "valor": 38 }
router.put('/umbrales/:idUmbral', async (req, res) => {
  const idUmbral = Number(req.params.idUmbral);
  const { valor } = req.body ?? {};
  if (!esNumero(valor)) throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'valor debe ser número');

  const [[u]] = await pool.query('SELECT nombre, valorMin, valorMax FROM umbral WHERE idUmbral = ?', [idUmbral]);
  if (!u) throw new ErrorApi(C.HTTP.NO_ENCONTRADO, `No existe el umbral ${idUmbral}`);
  if ((u.valorMin !== null && valor < u.valorMin) || (u.valorMax !== null && valor > u.valorMax)) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, `${u.nombre} debe estar entre ${u.valorMin} y ${u.valorMax}`);
  }
  await pool.execute('UPDATE umbral SET valor = ? WHERE idUmbral = ?', [valor, idUmbral]);
  res.json({ ok: true, idUmbral, nombre: u.nombre, valor });
});

// ---------- Modo de operación ----------
router.get('/modo', async (req, res) => {
  res.json({ ok: true, ...(await leerModo()) });
});

// PUT /api/modo   Body: { "modo": "EMERGENCIA", "idNodo": 4 }   (idNodo = quién lo pidió, opcional)
// Cierra el periodo vigente, abre uno nuevo y registra un evento CAMBIO_MODO.
router.put('/modo', async (req, res) => {
  const { modo, idNodo } = req.body ?? {};
  if (!C.MODOS.includes(modo)) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, `modo debe ser ${C.MODOS.join(', ')}`);
  }
  const r = await transaccion(conn => cambiarModo(conn, modo, { idNodo: esEntero(idNodo) ? idNodo : null }));
  res.json({ ok: true, modo, ...r });
});

// ---------- Mediciones ----------
// Body: { "idEntrada": 21, "tiempoNodoMs": 125000,
//         "lecturas": [ {"idVariable": 1, "valor": 27.4}, {"idVariable": 2, "valor": 52} ] }
router.post('/mediciones', async (req, res) => {
  const { idEntrada, tiempoNodoMs, lecturas } = req.body ?? {};
  if (!esEntero(idEntrada)) throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'idEntrada debe ser entero');
  if (!esEntero(tiempoNodoMs)) throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'tiempoNodoMs debe ser entero');
  if (!Array.isArray(lecturas) || lecturas.length === 0) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'lecturas debe ser un arreglo con al menos un elemento');
  }
  for (const l of lecturas) {
    if (!l || !esEntero(l.idVariable) || !esNumero(l.valor)) {
      throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'Cada lectura necesita idVariable entero y valor numérico');
    }
    const r = C.RANGOS_VARIABLE[l.idVariable];
    if (r && (l.valor < r.min || l.valor > r.max)) {
      throw new ErrorApi(C.HTTP.PETICION_INVALIDA, `Variable ${l.idVariable} fuera de rango (${r.min} a ${r.max})`);
    }
  }

  const ids = await transaccion(async conn => {
    const [[disp]] = await conn.query('SELECT estado, idNodo FROM dispositivo_entrada WHERE idEntrada = ?', [idEntrada]);
    if (!disp) throw new ErrorApi(C.HTTP.NO_ENCONTRADO, `No existe el sensor ${idEntrada}`);
    if (disp.estado !== 'ACTIVO') throw new ErrorApi(C.HTTP.CONFLICTO, `El sensor ${idEntrada} está ${disp.estado}`);

    const nuevos = [];
    for (const l of lecturas) {
      const [r] = await conn.execute(
        'INSERT INTO medicion (tiempoNodoMs, valor, idEntrada, idVariable) VALUES (?, ?, ?, ?)',
        [tiempoNodoMs, l.valor, idEntrada, l.idVariable]
      );
      nuevos.push(r.insertId);
    }
    await marcarEnLinea(conn, disp.idNodo);
    return nuevos;
  });
  res.status(C.HTTP.CREADO).json({ ok: true, idsMedicion: ids });
});

// GET /api/mediciones?idEntrada=31&limite=10   o   ?idNodo=2
router.get('/mediciones', async (req, res) => {
  const idEntrada = parseInt(req.query.idEntrada, 10);
  const idNodo = parseInt(req.query.idNodo, 10);
  if (!idEntrada && !idNodo) throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'Falta idEntrada o idNodo en la URL');

  const [filas] = await pool.query(
    `SELECT m.idMedicion, m.fechaRecepcion, m.tiempoNodoMs, m.idEntrada, d.tipo AS sensor,
            v.nombre AS variable, m.valor, v.unidad
       FROM medicion m
       JOIN variable v            ON v.idVariable = m.idVariable
       JOIN dispositivo_entrada d ON d.idEntrada  = m.idEntrada
      WHERE ${idEntrada ? 'm.idEntrada = ?' : 'd.idNodo = ?'}
      ORDER BY m.idMedicion DESC
      LIMIT ?`,
    [idEntrada || idNodo, leerLimite(req)]
  );
  res.json({ ok: true, total: filas.length, mediciones: filas });
});

// ---------- Eventos ----------
// Body: { "idNodo": 3, "tipo": "NIVEL_BAJO", "descripcion": "...", "idEntrada": 31 }  (idEntrada opcional)
router.post('/eventos', async (req, res) => {
  const { idNodo, tipo, descripcion, idEntrada } = req.body ?? {};
  if (!esEntero(idNodo)) throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'idNodo debe ser entero');
  if (typeof tipo !== 'string' || !tipo || tipo.length > 40) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'tipo debe ser texto de máximo 40 caracteres');
  }
  if (descripcion != null && (typeof descripcion !== 'string' || descripcion.length > 255)) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'descripcion debe ser texto de máximo 255 caracteres');
  }

  const idEvento = await transaccion(async conn => {
    const [r] = await conn.execute(
      'INSERT INTO evento (tipo, descripcion, idNodo) VALUES (?, ?, ?)',
      [tipo, descripcion ?? null, idNodo]
    );
    if (idEntrada != null) {   // liga el evento con el sensor que lo generó
      await conn.execute('INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (?, ?)', [r.insertId, idEntrada]);
    }
    await marcarEnLinea(conn, idNodo);
    return r.insertId;
  });
  res.status(C.HTTP.CREADO).json({ ok: true, idEvento });
});

// GET /api/eventos?idNodo=3&limite=20   (sin idNodo = todos los nodos)
router.get('/eventos', async (req, res) => {
  const idNodo = parseInt(req.query.idNodo, 10);
  const [filas] = await pool.query(
    `SELECT e.idEvento, e.fechaRecepcion, e.idNodo, e.tipo, e.descripcion, ed.idEntrada
       FROM evento e
       LEFT JOIN evento_dispositivo ed ON ed.idEvento = e.idEvento
      ${idNodo ? 'WHERE e.idNodo = ?' : ''}
      ORDER BY e.idEvento DESC
      LIMIT ?`,
    idNodo ? [idNodo, leerLimite(req)] : [leerLimite(req)]
  );
  res.json({ ok: true, total: filas.length, eventos: filas });
});

// ---------- Actuaciones ----------
// Body: { "idActuador": 11, "idTipoAccion": 3, "valorOrdenado": 90,
//         "idSolicitud": null, "estadoActuador": "ENCENDIDO" }   (los dos últimos opcionales)
router.post('/actuaciones', async (req, res) => {
  const b = req.body ?? {};
  validarActuacion(b);
  const { idActuacion } = await transaccion(conn => guardarActuacion(conn, b));
  res.status(C.HTTP.CREADO).json({ ok: true, idActuacion });
});

// GET /api/actuaciones?idActuador=21&limite=20   o   ?idNodo=1
router.get('/actuaciones', async (req, res) => {
  const idActuador = parseInt(req.query.idActuador, 10);
  const idNodo = parseInt(req.query.idNodo, 10);
  if (!idActuador && !idNodo) throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'Falta idActuador o idNodo en la URL');

  const [filas] = await pool.query(
    `SELECT a.idActuacion, a.fechaRecepcion, a.idActuador, ac.tipo AS actuador,
            t.nombre AS tipoAccion, a.valorOrdenado, t.unidad, a.idSolicitud
       FROM actuacion a
       JOIN actuador ac   ON ac.idActuador  = a.idActuador
       JOIN tipo_accion t ON t.idTipoAccion = a.idTipoAccion
      WHERE ${idActuador ? 'a.idActuador = ?' : 'ac.idNodo = ?'}
      ORDER BY a.idActuacion DESC
      LIMIT ?`,
    [idActuador || idNodo, leerLimite(req)]
  );
  res.json({ ok: true, total: filas.length, actuaciones: filas });
});

module.exports = router;
