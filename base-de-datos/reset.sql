BEGIN;

-- Borra todos los datos generados y reinicia los contadores (los ids vuelven a 1)
TRUNCATE medicion, evento_dispositivo, evento, actuacion, solicitud_lavado,
         periodo_modo, intervencion_mantenimiento RESTART IDENTITY;

-- Modo inicial: AUTOMATICO, vigente desde ahora
INSERT INTO periodo_modo (modo, fechaInicio) VALUES ('AUTOMATICO', LOCALTIMESTAMP(0));

-- Estados de los catálogos a su valor inicial
UPDATE actuador SET estado = 'APAGADO' WHERE idActuador IN (21, 31, 41);
UPDATE nodo SET estadoComunicacion = 'FUERA_LINEA';

COMMIT;

BEGIN;

DELETE FROM medicion  WHERE fechaRecepcion < '2026-11-30 08:00:00';
DELETE FROM evento    WHERE fechaRecepcion < '2026-11-30 08:00:00';   -- borra también su evento_dispositivo
DELETE FROM actuacion WHERE fechaRecepcion < '2026-11-30 08:00:00';
DELETE FROM solicitud_lavado s
WHERE s.fechaCreacion < '2026-11-30 08:00:00'
  AND NOT EXISTS (SELECT 1 FROM actuacion a WHERE a.idSolicitud = s.idSolicitud);
UPDATE solicitud_lavado SET estado = 'RECHAZADA', motivoRechazo = 'Orden de prueba anterior'
WHERE estado = 'PENDIENTE';

COMMIT;

SELECT (SELECT COUNT(*) FROM medicion)         AS mediciones,
       (SELECT COUNT(*) FROM evento)           AS eventos,
       (SELECT COUNT(*) FROM actuacion)        AS actuaciones,
       (SELECT COUNT(*) FROM solicitud_lavado) AS solicitudes,
       (SELECT modo FROM periodo_modo WHERE fechaFin IS NULL) AS modo_vigente,
       (SELECT COUNT(*) FROM dispositivo_entrada) AS sensores;   -- deben seguir siendo 11


INSERT INTO panel (idPanel, descripcion, ubicacion) VALUES
    (2, 'Panel Steren PS-003 3 V 150 mA fijo (referencia)', 'Azotea maqueta');
SELECT setval(pg_get_serial_sequence('panel', 'idpanel'), (SELECT MAX(idPanel) FROM panel));


UPDATE periodo_modo
SET fechaInicio = (now() AT TIME ZONE 'America/Monterrey')::timestamp(0)
WHERE fechaFin IS NULL;


INSERT INTO periodo_modo (modo, fechaInicio) VALUES ('AUTOMATICO', LOCALTIMESTAMP(0));

INSERT INTO periodo_modo (modo, fechaInicio) VALUES ('AUTOMATICO', (now() AT TIME ZONE 'America/Monterrey')::timestamp(0));


UPDATE periodo_modo
SET fechaInicio = (now() AT TIME ZONE 'America/Monterrey')::timestamp(0)
WHERE fechaFin IS NULL
  AND fechaInicio > (now() AT TIME ZONE 'America/Monterrey')::timestamp(0);


UPDATE umbral SET valor = 120 WHERE nombre = 'LDR_DIFERENCIA';
UPDATE umbral SET valor = 1   WHERE nombre = 'PASO_SERVO';

UPDATE umbral SET valor = 5 WHERE nombre = 'TIEMPO_SIN_PRESENCIA';

UPDATE umbral SET valor = 2 WHERE nombre = 'PASO_SERVO';
























SELECT fechaRecepcion, valorOrdenado FROM actuacion WHERE idActuador = 12 ORDER BY fechaRecepcion DESC LIMIT 1;
