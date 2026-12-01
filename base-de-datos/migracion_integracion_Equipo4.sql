-- =====================================================================
--  migracion_integracion_Equipo4.sql · Eco-Tracker IoT · TC1004B · Equipo 4
--  Ajusta la BD (PostgreSQL / Aiven) al montaje final: ESP32 + NodeMCU.
--  NO borra datos: solo agrega los sensores nuevos y actualiza descripciones.
--  Correr UNA vez, conectado a eco_tracker_iot (DataGrip → Aiven).
-- =====================================================================
BEGIN;

-- N1: ahora son 4 LDR (ADC1 de la ESP32)
UPDATE dispositivo_entrada SET modelo = 'LDR superior izquierda (D32)' WHERE idEntrada = 11;
UPDATE dispositivo_entrada SET modelo = 'LDR superior derecha (D33)'   WHERE idEntrada = 12;
INSERT INTO dispositivo_entrada (idEntrada, tipo, modelo, estado, idNodo) VALUES
  (13, 'LDR', 'LDR inferior izquierda (D34)', 'ACTIVO', 1),
  (14, 'LDR', 'LDR inferior derecha (D35)',   'ACTIVO', 1);

-- N1: servos SWYFT SR-SERVO-05 en la ESP32; 0° de inclinación = panel vertical
UPDATE actuador SET descripcion = 'SWYFT SR-SERVO-05 horizontal (D25)' WHERE idActuador = 11;
UPDATE actuador SET descripcion = 'SWYFT SR-SERVO-05 inclinación (D26); 0° = panel vertical' WHERE idActuador = 12;

-- N2: dos paneles Steren PS-003 (3 V, 150 mA) con divisor 1/2 en la ESP32
UPDATE panel SET descripcion = 'Panel Steren PS-003 3 V 150 mA con seguidor' WHERE idPanel = 1;
UPDATE dispositivo_entrada SET modelo = 'Panel seguidor PS-003, divisor 1/2 (VP)' WHERE idEntrada = 22;
INSERT INTO dispositivo_entrada (idEntrada, tipo, modelo, estado, idNodo) VALUES
  (23, 'PANEL_SOLAR', 'Panel fijo PS-003, divisor 1/2 (VN)', 'ACTIVO', 2);

-- N4: su servo propio se retiró; el N4 usa el servo de inclinación (12)
UPDATE actuador SET descripcion = 'Retirado en la integración: se usa el servo 12', estado = 'APAGADO'
 WHERE idActuador = 41;

-- Umbral del seguidor en escala de 12 bits (antes 10 bits: 50 de 1023 ≈ 200 de 4095)
UPDATE umbral SET valorMax = 4095, valor = 200 WHERE idUmbral = 11;

COMMIT;

SELECT idEntrada, tipo, modelo, idNodo FROM dispositivo_entrada ORDER BY idEntrada;

SELECT idEntrada, modelo FROM dispositivo_entrada ORDER BY idEntrada;
SELECT valor, valorMax FROM umbral WHERE idUmbral = 11;