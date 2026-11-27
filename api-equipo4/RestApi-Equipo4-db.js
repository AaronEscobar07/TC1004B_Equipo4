// RestApi-Equipo4-db.js
// Eco-Tracker IoT · TC1004B · Equipo 4 · API única para los 5 nodos
// Conexión a PostgreSQL y funciones de apoyo que comparten todos los routers.
const { Pool, types } = require('pg');
const C = require('./RestApi-Equipo4-constants');
const { DB_CONFIG, HTTP, LIMITE_DEFECTO, LIMITE_MAXIMO } = C;

// Formato de los datos que regresa PostgreSQL
types.setTypeParser(1700, v => parseFloat(v));   // DECIMAL  → número (no texto)
types.setTypeParser(20, v => Number(v));         // BIGINT   → número
types.setTypeParser(1114, v => v.slice(0, 19));  // TIMESTAMP → 'AAAA-MM-DD hh:mm:ss'
types.setTypeParser(1082, v => v);               // DATE     → 'AAAA-MM-DD'

// Pool: reutiliza conexiones en lugar de abrir una por petición
const pg = new Pool(DB_CONFIG);
pg.on('error', e => console.error('Conexión con PostgreSQL perdida:', e.message));

// PostgreSQL guarda los nombres en minúsculas (idnodo). Esta lista los regresa
// en camelCase (idNodo) para que el JSON sea igual que con MySQL y los .ino
// no cambien. Si agregas una columna o alias nuevo, agrégalo aquí.
const NOMBRES = [
  'idUsuario', 'idPanel', 'idNodo', 'estadoComunicacion', 'fechaInstalacion', 'idTanque',
  'alturaUtilCm', 'idNodoLimpieza', 'idInversor', 'idNodoTermico', 'idUmbral', 'valorMin',
  'valorMax', 'fechaActualizacion', 'idPeriodo', 'fechaInicio', 'fechaFin', 'idIntervencion',
  'tipoTrabajo', 'idSolicitud', 'fechaCreacion', 'motivoRechazo', 'idEntrada', 'idActuador',
  'idVariable', 'idMedicion', 'fechaRecepcion', 'tiempoNodoMs', 'idEvento', 'idTipoAccion',
  'idActuacion', 'valorOrdenado',
  // alias que usan las consultas
  'horaServidor', 'ultimaActividad', 'enLinea', 'tipoAccion'
];
const CAMEL = Object.fromEntries(NOMBRES.map(n => [n.toLowerCase(), n]));
const aCamel = fila => Object.fromEntries(Object.entries(fila).map(([k, v]) => [CAMEL[k] ?? k, v]));

// Ejecuta una consulta escrita con ? (como en MySQL) y regresa el mismo formato
// que mysql2, para que los routers se lean igual:
//   SELECT          → [filas]
//   INSERT / UPDATE → [{ insertId, affectedRows }]
async function ejecutar(cliente, sql, params = []) {
  let n = 0;
  sql = sql.replace(/\?/g, () => `$${++n}`);               // ? → $1, $2, ...
  if (/^\s*INSERT/i.test(sql) && !/RETURNING/i.test(sql)) {
    sql += ' RETURNING *';                                 // para saber el id nuevo
  }
  const r = await cliente.query(sql, params);
  const filas = r.rows.map(aCamel);
  if (r.command === 'SELECT') return [filas];
  // La primera columna de cada tabla es su llave primaria
  return [{ insertId: filas[0] ? Object.values(filas[0])[0] : undefined, affectedRows: r.rowCount }];
}

const envolver = cliente => ({
  query: (sql, params) => ejecutar(cliente, sql, params),
  execute: (sql, params) => ejecutar(cliente, sql, params)
});

const pool = { ...envolver(pg), end: () => pg.end() };

// Error con código HTTP. Se lanza con: throw new ErrorApi(400, 'mensaje')
// y el manejador de errores del app lo convierte en respuesta JSON.
class ErrorApi extends Error {
  constructor(status, mensaje) {
    super(mensaje);
    this.status = status;
  }
}

// Ejecuta fn(conn) dentro de una transacción: o se guarda todo o nada
async function transaccion(fn) {
  const cliente = await pg.connect();
  try {
    await cliente.query('BEGIN');
    const resultado = await fn(envolver(cliente));
    await cliente.query('COMMIT');
    return resultado;
  } catch (e) {
    await cliente.query('ROLLBACK').catch(() => {});
    throw e;
  } finally {
    cliente.release();
  }
}

// Marca el nodo como EN_LINEA cada vez que manda o pide algo
async function marcarEnLinea(conn, idNodo) {
  await conn.execute("UPDATE nodo SET estadoComunicacion = 'EN_LINEA' WHERE idNodo = ?", [idNodo]);
}

// Umbrales de un nodo como objeto { NOMBRE: valor }
async function leerUmbrales(idNodo) {
  const [filas] = await pool.query('SELECT nombre, valor FROM umbral WHERE idNodo = ?', [idNodo]);
  return Object.fromEntries(filas.map(f => [f.nombre, f.valor]));
}

// Modo de operación vigente (periodo sin fechaFin)
async function leerModo() {
  const [filas] = await pool.query(
    'SELECT modo, fechaInicio FROM periodo_modo WHERE fechaFin IS NULL ORDER BY fechaInicio DESC LIMIT 1'
  );
  return filas[0] ?? { modo: 'AUTOMATICO', fechaInicio: null };
}

// Cambia el modo de operación (se usa dentro de transaccion): cierra el periodo
// vigente, abre uno nuevo y, si se indica el nodo, registra el evento.
// Regresa { anterior, cambio }. Si ya estaba en ese modo no hace nada.
async function cambiarModo(conn, modo, { idNodo, tipoEvento = 'CAMBIO_MODO', descripcion, idEntrada } = {}) {
  const [[actual]] = await conn.query(
    'SELECT modo FROM periodo_modo WHERE fechaFin IS NULL ORDER BY fechaInicio DESC LIMIT 1'
  );
  const anterior = actual?.modo ?? 'AUTOMATICO';
  if (anterior === modo) return { anterior, cambio: false };

  await conn.execute('UPDATE periodo_modo SET fechaFin = LOCALTIMESTAMP(0) WHERE fechaFin IS NULL');
  await conn.execute('INSERT INTO periodo_modo (modo, fechaInicio) VALUES (?, LOCALTIMESTAMP(0))', [modo]);
  if (idNodo != null) {
    const [ev] = await conn.execute('INSERT INTO evento (tipo, descripcion, idNodo) VALUES (?, ?, ?)',
      [tipoEvento, descripcion ?? `${anterior} → ${modo}`, idNodo]);
    if (idEntrada != null) {
      await conn.execute('INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (?, ?)', [ev.insertId, idEntrada]);
    }
    await marcarEnLinea(conn, idNodo);
  }
  return { anterior, cambio: true };
}

// Guarda una lectura de un solo valor (se usa dentro de transaccion)
async function guardarMedicion(conn, idEntrada, idVariable, valor, tiempoNodoMs) {
  const [r] = await conn.execute(
    'INSERT INTO medicion (tiempoNodoMs, valor, idEntrada, idVariable) VALUES (?, ?, ?, ?)',
    [tiempoNodoMs, valor, idEntrada, idVariable]
  );
  return r.insertId;
}

// Validaciones
const esEntero = v => Number.isInteger(v) && v >= 0;
const esNumero = v => typeof v === 'number' && Number.isFinite(v);

// Lee ?limite= de la URL y lo acota entre 1 y LIMITE_MAXIMO
function leerLimite(req) {
  const n = parseInt(req.query.limite, 10);
  if (Number.isNaN(n) || n < 1) return LIMITE_DEFECTO;
  return Math.min(n, LIMITE_MAXIMO);
}

// Actuación genérica: la usan POST /actuaciones y los routers de nodo
async function guardarActuacion(conn, { idActuador, idTipoAccion, valorOrdenado, idSolicitud, estadoActuador }) {
  const [[act]] = await conn.query('SELECT idNodo FROM actuador WHERE idActuador = ?', [idActuador]);
  if (!act) throw new ErrorApi(C.HTTP.NO_ENCONTRADO, `No existe el actuador ${idActuador}`);
  const [r] = await conn.execute(
    'INSERT INTO actuacion (valorOrdenado, idActuador, idTipoAccion, idSolicitud) VALUES (?, ?, ?, ?)',
    [valorOrdenado, idActuador, idTipoAccion, idSolicitud ?? null]
  );
  if (estadoActuador) {
    await conn.execute('UPDATE actuador SET estado = ? WHERE idActuador = ?', [estadoActuador, idActuador]);
  }
  await marcarEnLinea(conn, act.idNodo);
  return { idActuacion: r.insertId, idNodo: act.idNodo };
}

function validarActuacion(b) {
  if (!esEntero(b.idActuador) || !esEntero(b.idTipoAccion) || !esNumero(b.valorOrdenado)) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, 'Faltan idActuador, idTipoAccion o valorOrdenado (números)');
  }
  if (b.estadoActuador != null && !C.ESTADOS_ACTUADOR.includes(b.estadoActuador)) {
    throw new ErrorApi(C.HTTP.PETICION_INVALIDA, `estadoActuador debe ser ${C.ESTADOS_ACTUADOR.join(', ')}`);
  }
}

module.exports = {
  pool, HTTP, ErrorApi, transaccion, marcarEnLinea, leerUmbrales, leerModo,
  esEntero, esNumero, leerLimite, validarActuacion, guardarActuacion,
  cambiarModo, guardarMedicion
};
