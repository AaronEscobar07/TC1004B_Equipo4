SELECT idEntrada, MIN(fechaRecepcion) AS desde, MAX(fechaRecepcion) AS hasta,
       COUNT(*) AS registros, ROUND(AVG(valor)::numeric, 2) AS voltaje_promedio
FROM medicion
WHERE idEntrada IN (22, 23) AND fechaRecepcion >= '2026-12-01 03:30:00'
GROUP BY idEntrada;

BEGIN;
UPDATE medicion
SET idEntrada = CASE idEntrada WHEN 22 THEN 23 ELSE 22 END
WHERE idEntrada IN (22, 23) AND fechaRecepcion >= '2026-12-01 03:30:00';
COMMIT;


SELECT idEntrada, MIN(fechaRecepcion) AS desde, MAX(fechaRecepcion) AS hasta,
       COUNT(*) AS registros, ROUND(AVG(valor)::numeric, 2) AS voltaje_promedio
FROM medicion
WHERE idEntrada IN (22, 23) AND fechaRecepcion >= '2026-12-01 03:30:00'
GROUP BY idEntrada;

INSERT INTO umbral (idUmbral, nombre, valor, unidad, valorMin, valorMax, descripcion, idNodo) VALUES
                                                                                                  (42, 'BLOQUEO_PIR',         480, 's', 0, 3600, 'Segundos en que el PIR no puede volver a activar la emergencia', 4),
                                                                                                  (43, 'ALERTA_PIR_PREGUNTA',  10, 's', 3,  600, 'Segundos en emergencia antes de preguntar en el dashboard si sigue el riesgo', 4)
ON CONFLICT (idUmbral) DO NOTHING;