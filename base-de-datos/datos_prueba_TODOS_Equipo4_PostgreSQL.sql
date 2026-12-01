-- =====================================================================
--  datos_prueba_TODOS_Equipo4_PostgreSQL.sql
--  (versión PostgreSQL de datos_prueba_TODOS_Equipo4.sql)
--  Datos de prueba de los 5 nodos en un solo archivo, en el orden correcto.
--  Ejecutar DESPUÉS de ScriptCreacionBaseDatos_iot_Equipo4_PostgreSQL.sql,
--  conectado a la base eco_tracker_iot.
--  Orden: N1 → N2 → N3 → N5 → N4 (N5 antes que N4 por periodo_modo).
-- =====================================================================


-- =====================================================================
--  datos_prueba_N1_MATRICULA.sql   (cambia MATRICULA por la del responsable)
--  Datos de prueba del Nodo 1 (Seguidor solar) · Eco-Tracker IoT · Equipo 4
--  Versión 2: sin tabla instalacion; umbrales en la tabla umbral.
--  Ejecutar DESPUÉS de ScriptCreacionBaseDatos_iot_Equipo4.sql
--
--  Convención del equipo: idNodo = 1 · sensores y actuadores = 10 + n
--  Qué hace el N1: compara dos LDR (este y oeste); si la diferencia supera
--  LDR_DIFERENCIA (umbral 11, 50 ADC) gira el servo horizontal PASO_SERVO
--  grados (umbral 12) hacia el lado más iluminado. En modo EMERGENCIA
--  (persona en el techo, N4) pone el panel plano con el servo vertical.
--
--  Tablas que usa: panel (ya ligado al N1 en el script común), umbral,
--  dispositivo_entrada, actuador, variable, tipo_accion, medicion,
--  actuacion, evento, evento_dispositivo, periodo_modo (solo lee)
-- =====================================================================

-- ---------------------------------------------------------------------
-- 1. Dispositivos del Nodo 1
-- ---------------------------------------------------------------------
INSERT INTO dispositivo_entrada (idEntrada, tipo, modelo, estado, idNodo) VALUES
  (11, 'LDR', 'Fotorresistencia este',  'ACTIVO', 1),
  (12, 'LDR', 'Fotorresistencia oeste', 'ACTIVO', 1);

INSERT INTO actuador (idActuador, tipo, descripcion, estado, idNodo) VALUES
  (11, 'SERVO', 'SG90 eje horizontal (sigue al sol de este a oeste)', 'ENCENDIDO', 1),
  (12, 'SERVO', 'SG90 eje vertical (inclinación; 0° = panel plano)',  'ENCENDIDO', 1);

-- ---------------------------------------------------------------------
-- 2. Mediciones de luz (variable 5 luz_ldr, ADC 0–1023)
--    Mañana: más luz al este · mediodía: parejo · tarde: más luz al oeste
-- ---------------------------------------------------------------------
INSERT INTO medicion (fechaRecepcion, tiempoNodoMs, valor, idEntrada, idVariable) VALUES
  ('2026-11-10 08:00:00',   10000, 610, 11, 5), ('2026-11-10 08:00:00',   10000, 380, 12, 5),
  ('2026-11-10 09:00:00',   70000, 720, 11, 5), ('2026-11-10 09:00:00',   70000, 690, 12, 5),
  ('2026-11-10 10:00:00',  130000, 800, 11, 5), ('2026-11-10 10:00:00',  130000, 760, 12, 5),
  ('2026-11-10 12:00:00',  250000, 905, 11, 5), ('2026-11-10 12:00:00',  250000, 890, 12, 5),
  ('2026-11-10 13:20:00',  330000, 870, 11, 5), ('2026-11-10 13:20:00',  330000, 880, 12, 5),
  ('2026-11-10 14:00:00',  370000, 760, 11, 5), ('2026-11-10 14:00:00',  370000, 850, 12, 5),
  ('2026-11-10 15:00:00',  430000, 750, 11, 5), ('2026-11-10 15:00:00',  430000, 770, 12, 5),
  ('2026-11-10 16:00:00',  490000, 540, 11, 5), ('2026-11-10 16:00:00',  490000, 690, 12, 5),
  ('2026-11-10 17:00:00',  550000, 600, 11, 5), ('2026-11-10 17:00:00',  550000, 610, 12, 5),
  ('2026-11-10 18:00:00',  610000, 120, 11, 5), ('2026-11-10 18:00:00',  610000, 140, 12, 5);

-- ---------------------------------------------------------------------
-- 3. Actuaciones de los servos (tipo_accion 3 POSICION_SERVO, en grados)
--    Solo se registran cuando el servo se mueve.
-- ---------------------------------------------------------------------
INSERT INTO actuacion (fechaRecepcion, valorOrdenado, idActuador, idTipoAccion, idSolicitud) VALUES
  ('2026-11-10 08:00:01',  30, 12, 3, NULL),   -- inclinación de trabajo
  ('2026-11-10 08:00:01',  60, 11, 3, NULL),   -- diferencia 230 > 50 → hacia el este
  ('2026-11-10 14:00:01', 100, 11, 3, NULL),   -- diferencia 90 > 50 → hacia el oeste
  ('2026-11-10 16:00:01', 130, 11, 3, NULL),   -- diferencia 150 > 50 → más al oeste
  ('2026-11-10 13:20:06',   0, 12, 3, NULL),   -- EMERGENCIA (N4): panel plano
  ('2026-11-10 13:21:46',  30, 12, 3, NULL),   -- fin de EMERGENCIA: vuelve a 30°
  ('2026-11-10 18:00:01',  90, 11, 3, NULL);   -- fin del día: posición de reposo

-- ---------------------------------------------------------------------
-- 4. Eventos del Nodo 1
-- ---------------------------------------------------------------------
INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('SEGUIMIENTO_AJUSTE', 'LDR este 610 vs oeste 380 (dif. 230): servo horizontal a 60°', '2026-11-10 08:00:01', 1);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 11);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('POSICION_SEGURA', 'Modo EMERGENCIA activo: panel plano (servo vertical a 0°)', '2026-11-10 13:20:06', 1);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('POSICION_NORMAL', 'Fin de EMERGENCIA: servo vertical a 30°', '2026-11-10 13:21:46', 1);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('SEGUIMIENTO_AJUSTE', 'LDR este 760 vs oeste 850 (dif. 90): servo horizontal a 100°', '2026-11-10 14:00:01', 1);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 12);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('SEGUIMIENTO_AJUSTE', 'LDR este 540 vs oeste 690 (dif. 150): servo horizontal a 130°', '2026-11-10 16:00:01', 1);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 12);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('MODO_NOCHE', 'Ambas LDR < 200: servo horizontal a reposo (90°)', '2026-11-10 18:00:01', 1);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 11);


-- =====================================================================
--  datos_prueba_N2_MATRICULA.sql   (cambia MATRICULA por la del responsable)
--  Datos de prueba del Nodo 2 (Térmico / inversor) · Eco-Tracker IoT · Equipo 4
--  Ejecutar DESPUÉS de ScriptCreacionBaseDatos_iot_Equipo4.sql
--
--  Convención del equipo: idNodo = 2 · sensores y actuadores = 20 + n
--  Qué hace el N2: el DHT11 mide temperatura y humedad junto al inversor;
--  si la temperatura supera TEMP_ENCENDER enciende el ventilador y lo apaga al
--  bajar de TEMP_APAGAR. Ambos umbrales están en la tabla umbral (idUmbral 21
--  y 22, valores iniciales 35 °C y 32 °C) y el nodo los lee por la API.
--  Opcional: lee el voltaje del panel solar en A0 (divisor 1/3).
--
--  Tablas que usa: inversor, umbral, dispositivo_entrada, actuador, variable,
--  tipo_accion, medicion, actuacion, evento, evento_dispositivo
-- =====================================================================
-- Versión 2: sin tabla instalacion; los umbrales del nodo están en la tabla umbral.

-- ---------------------------------------------------------------------
-- 1. Inversor que vigila el Nodo 2 (relación 1 a 1 con el nodo térmico)
-- ---------------------------------------------------------------------
INSERT INTO inversor (modelo, ubicacion, idNodoTermico) VALUES
  ('Inversor simulado (caja impresa en 3D)', 'Bajo el panel, en la maqueta', 2);

-- ---------------------------------------------------------------------
-- 2. Dispositivos del Nodo 2
--    Si el panel solar NO va en este nodo, borra la fila 22 y sus mediciones.
-- ---------------------------------------------------------------------
INSERT INTO dispositivo_entrada (idEntrada, tipo, modelo, estado, idNodo) VALUES
  (21, 'DHT',         'DHT11',                       'ACTIVO', 2),
  (22, 'PANEL_SOLAR', 'Panel 6 V 1 W + divisor 1/3', 'ACTIVO', 2);

INSERT INTO actuador (idActuador, tipo, descripcion, estado, idNodo) VALUES
  (21, 'VENTILADOR', 'Ventilador DC 5 V del inversor, conmutado por relé', 'APAGADO', 2);

-- ---------------------------------------------------------------------
-- 3. Mediciones (variables del script común: 1 temperatura °C,
--    2 humedad %, 6 voltaje_panel V). Cada envío del DHT11 son 2 filas
--    con el mismo tiempoNodoMs.
-- ---------------------------------------------------------------------
INSERT INTO medicion (fechaRecepcion, tiempoNodoMs, valor, idEntrada, idVariable) VALUES
  -- DHT11: temperatura y humedad junto al inversor
  ('2026-11-10 09:00:00',   15000, 24.0, 21, 1), ('2026-11-10 09:00:00',   15000, 58.0, 21, 2),
  ('2026-11-10 10:00:00',   75000, 27.0, 21, 1), ('2026-11-10 10:00:00',   75000, 52.0, 21, 2),
  ('2026-11-10 11:00:00',  135000, 31.0, 21, 1), ('2026-11-10 11:00:00',  135000, 47.0, 21, 2),
  ('2026-11-10 12:00:00',  195000, 34.0, 21, 1), ('2026-11-10 12:00:00',  195000, 43.0, 21, 2),
  ('2026-11-10 12:30:00',  225000, 36.0, 21, 1), ('2026-11-10 12:30:00',  225000, 41.0, 21, 2),
  ('2026-11-10 12:45:00',  240000, 33.0, 21, 1), ('2026-11-10 12:45:00',  240000, 42.0, 21, 2),
  ('2026-11-10 13:00:00',  255000, 31.0, 21, 1), ('2026-11-10 13:00:00',  255000, 44.0, 21, 2),
  ('2026-11-10 14:00:00',  315000, 35.0, 21, 1), ('2026-11-10 14:00:00',  315000, 40.0, 21, 2),
  ('2026-11-10 14:30:00',  345000, 37.0, 21, 1), ('2026-11-10 14:30:00',  345000, 38.0, 21, 2),
  ('2026-11-10 15:00:00',  375000, 31.0, 21, 1), ('2026-11-10 15:00:00',  375000, 41.0, 21, 2),
  ('2026-11-10 16:00:00',  435000, 30.0, 21, 1), ('2026-11-10 16:00:00',  435000, 45.0, 21, 2),
  ('2026-11-10 18:00:00',  555000, 26.0, 21, 1), ('2026-11-10 18:00:00',  555000, 53.0, 21, 2),
  -- Panel solar: voltaje (sigue la luz del día)
  ('2026-11-10 09:00:00',   15000, 3.1, 22, 6),
  ('2026-11-10 11:00:00',  135000, 5.2, 22, 6),
  ('2026-11-10 12:00:00',  195000, 5.9, 22, 6),
  ('2026-11-10 14:00:00',  315000, 5.6, 22, 6),
  ('2026-11-10 16:00:00',  435000, 4.0, 22, 6),
  ('2026-11-10 18:00:00',  555000, 1.2, 22, 6);

-- ---------------------------------------------------------------------
-- 4. Actuaciones del ventilador (tipo_accion 2 VENTILADOR: 1 = ON, 0 = OFF)
--    Solo se registran cuando el ventilador CAMBIA de estado.
-- ---------------------------------------------------------------------
INSERT INTO actuacion (fechaRecepcion, valorOrdenado, idActuador, idTipoAccion, idSolicitud) VALUES
  ('2026-11-10 12:30:01', 1, 21, 2, NULL),   -- 36 °C > 35 °C → ON
  ('2026-11-10 13:00:01', 0, 21, 2, NULL),   -- 31 °C < 32 °C → OFF
  ('2026-11-10 14:30:01', 1, 21, 2, NULL),   -- 37 °C → ON
  ('2026-11-10 15:00:01', 0, 21, 2, NULL);   -- 31 °C → OFF

-- ---------------------------------------------------------------------
-- 5. Eventos del Nodo 2, ligados al DHT11 que los provocó
-- ---------------------------------------------------------------------
INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('TEMP_ALTA', 'Inversor a 36.0 °C (> 35 °C): ventilador encendido', '2026-11-10 12:30:01', 2);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 21);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('TEMP_NORMAL', 'Inversor a 31.0 °C (< 32 °C): ventilador apagado', '2026-11-10 13:00:01', 2);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 21);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('TEMP_ALTA', 'Inversor a 37.0 °C (> 35 °C): ventilador encendido', '2026-11-10 14:30:01', 2);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 21);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('TEMP_NORMAL', 'Inversor a 31.0 °C (< 32 °C): ventilador apagado', '2026-11-10 15:00:01', 2);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 21);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('FALLA_SENSOR', 'DHT11 sin lectura válida (NaN) 3 veces seguidas; no se envía dato', '2026-11-10 17:10:00', 2);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 21);


-- =====================================================================
--  datos_prueba_N3_A00843852.sql
--  Datos de prueba del Nodo 3 (Limpieza / tanque) · Sol Vaccarezza Cano
--  Ejecutar DESPUÉS de ScriptCreacionBaseDatos_iot_Equipo4.sql
-- =====================================================================
-- Versión 2: sin tabla instalacion; los umbrales del nodo están en la tabla umbral.

-- Tanque impreso en 3D de 10 cm de alto. El HC-SR04 va en la tapa y no mide
-- bien a menos de ~3 cm, así que el nivel útil máximo es 7 cm.
-- El nivel mínimo (2 cm), el pulso (3 s) y el consumo mínimo (0.3 cm) ya vienen
-- en la tabla umbral del script común (idUmbral 31, 32 y 33).
INSERT INTO tanque (idTanque, alturaUtilCm, idNodoLimpieza) VALUES
  (1, 7.0, 3);
SELECT setval(pg_get_serial_sequence('tanque', 'idtanque'), (SELECT MAX(idTanque) FROM tanque));

INSERT INTO dispositivo_entrada (idEntrada, tipo, modelo, estado, idNodo) VALUES
  (31, 'ULTRASONICO', 'HC-SR04', 'ACTIVO', 3);

INSERT INTO actuador (idActuador, tipo, descripcion, estado, idNodo) VALUES
  (31, 'BOMBA', 'Mini bomba 5 V conmutada por módulo de relé (D1)', 'APAGADO', 3);

-- ---------------------------------------------------------------------
-- Historial simulado de 3 días para que los indicadores tengan datos.
-- (Las lecturas reales del NodeMCU se agregan solas vía API.)
-- ---------------------------------------------------------------------
INSERT INTO medicion (fechaRecepcion, tiempoNodoMs, valor, idEntrada, idVariable) VALUES
  ('2026-11-02 09:00:00',  15000, 6.8, 31, 3), ('2026-11-02 09:00:00',  15000, 97.1, 31, 4),
  ('2026-11-02 12:00:00',  30000, 6.7, 31, 3), ('2026-11-02 12:00:00',  30000, 95.7, 31, 4),
  ('2026-11-02 12:05:10',  45000, 5.2, 31, 3), ('2026-11-02 12:05:10',  45000, 74.3, 31, 4),
  ('2026-11-02 18:00:00',  60000, 5.1, 31, 3), ('2026-11-02 18:00:00',  60000, 72.9, 31, 4),
  ('2026-11-03 09:00:00',  15000, 5.1, 31, 3), ('2026-11-03 09:00:00',  15000, 72.9, 31, 4),
  ('2026-11-03 11:30:08',  30000, 3.6, 31, 3), ('2026-11-03 11:30:08',  30000, 51.4, 31, 4),
  ('2026-11-03 16:00:06',  45000, 2.1, 31, 3), ('2026-11-03 16:00:06',  45000, 30.0, 31, 4),
  ('2026-11-03 19:00:00',  60000, 1.8, 31, 3), ('2026-11-03 19:00:00',  60000, 25.7, 31, 4),
  ('2026-11-04 08:00:00',  15000, 6.9, 31, 3), ('2026-11-04 08:00:00',  15000, 98.6, 31, 4),
  ('2026-11-04 10:15:07',  30000, 5.4, 31, 3), ('2026-11-04 10:15:07',  30000, 77.1, 31, 4),
  ('2026-11-04 13:00:06',  45000, 5.4, 31, 3), ('2026-11-04 13:00:06',  45000, 77.1, 31, 4);

-- Solicitudes de lavado, cada una con su pulso de bomba y su evento.
-- No se escriben ids a mano: currval(...) toma el id que asignó PostgreSQL,
-- así el script funciona aunque otros nodos ya hayan insertado datos.
INSERT INTO solicitud_lavado (fechaCreacion, origen, estado, motivoRechazo, idUsuario) VALUES
  ('2026-11-02 12:05:00', 'DASHBOARD', 'EJECUTADA', NULL, 1);
INSERT INTO actuacion (fechaRecepcion, valorOrdenado, idActuador, idTipoAccion, idSolicitud) VALUES
  ('2026-11-02 12:05:09', 3.0, 31, 1, currval(pg_get_serial_sequence('solicitud_lavado', 'idsolicitud')));
INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('LAVADO_OK', 'Lavado ejecutado: consumo 1.5 cm', '2026-11-02 12:05:10', 3);

INSERT INTO solicitud_lavado (fechaCreacion, origen, estado, motivoRechazo, idUsuario) VALUES
  ('2026-11-03 11:30:00', 'AUTOMATICA', 'EJECUTADA', NULL, NULL);
INSERT INTO actuacion (fechaRecepcion, valorOrdenado, idActuador, idTipoAccion, idSolicitud) VALUES
  ('2026-11-03 11:30:07', 3.0, 31, 1, currval(pg_get_serial_sequence('solicitud_lavado', 'idsolicitud')));
INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('LAVADO_OK', 'Lavado ejecutado: consumo 1.5 cm', '2026-11-03 11:30:08', 3);

INSERT INTO solicitud_lavado (fechaCreacion, origen, estado, motivoRechazo, idUsuario) VALUES
  ('2026-11-03 16:00:00', 'AUTOMATICA', 'EJECUTADA', NULL, NULL);
INSERT INTO actuacion (fechaRecepcion, valorOrdenado, idActuador, idTipoAccion, idSolicitud) VALUES
  ('2026-11-03 16:00:05', 3.0, 31, 1, currval(pg_get_serial_sequence('solicitud_lavado', 'idsolicitud')));
INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('LAVADO_OK', 'Lavado ejecutado: consumo 1.5 cm', '2026-11-03 16:00:06', 3);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('NIVEL_BAJO', 'Nivel 1.8 cm bajo el mínimo 2.0 cm', '2026-11-03 19:00:00', 3);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 31);

INSERT INTO solicitud_lavado (fechaCreacion, origen, estado, motivoRechazo, idUsuario) VALUES
  ('2026-11-03 19:00:05', 'DASHBOARD', 'RECHAZADA', 'Nivel 1.8 cm < mínimo 2.0 cm', 1);   -- sin pulso
INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('LAVADO_RECHAZADO', 'Solicitud rechazada: nivel insuficiente', '2026-11-03 19:00:06', 3);

INSERT INTO solicitud_lavado (fechaCreacion, origen, estado, motivoRechazo, idUsuario) VALUES
  ('2026-11-04 10:15:00', 'DASHBOARD', 'EJECUTADA', NULL, 1);
INSERT INTO actuacion (fechaRecepcion, valorOrdenado, idActuador, idTipoAccion, idSolicitud) VALUES
  ('2026-11-04 10:15:06', 3.0, 31, 1, currval(pg_get_serial_sequence('solicitud_lavado', 'idsolicitud')));
INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('LAVADO_OK', 'Lavado ejecutado: consumo 1.5 cm', '2026-11-04 10:15:07', 3);

INSERT INTO solicitud_lavado (fechaCreacion, origen, estado, motivoRechazo, idUsuario) VALUES
  ('2026-11-04 13:00:00', 'AUTOMATICA', 'FALLIDA', 'Nivel no bajó tras el pulso (bomba en seco u obstruida)', NULL);
INSERT INTO actuacion (fechaRecepcion, valorOrdenado, idActuador, idTipoAccion, idSolicitud) VALUES
  ('2026-11-04 13:00:05', 3.0, 31, 1, currval(pg_get_serial_sequence('solicitud_lavado', 'idsolicitud')));
INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('FALLA_BOMBA', 'El nivel no bajó tras el pulso (0.0 cm)', '2026-11-04 13:00:06', 3);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 31);

-- El rellenado manual del tanque queda como intervención de mantenimiento.
INSERT INTO intervencion_mantenimiento (tipoTrabajo, fechaInicio, fechaFin, descripcion, idUsuario) VALUES
  ('RELLENADO_TANQUE', '2026-11-04 07:50:00', '2026-11-04 07:55:00', 'Tanque rellenado a 6.9 cm tras alerta NIVEL_BAJO', 1);


-- =====================================================================
--  datos_prueba_N5_A01724333.sql
--  Datos de prueba del Nodo 5 (Gateway de control) · Catalina Maiz Carrillo
--  Ejecutar DESPUÉS de ScriptCreacionBaseDatos_iot_Equipo4.sql
--  Si también corres el N4, corre este (N5) ANTES que el N4.
--
--  Convención del equipo: idNodo = 5 · sensores y actuadores = 50 + n
--  Qué hace el N5: con el DIP switch el usuario elige el modo de operación
--  de la instalación; con el potenciómetro, el nivel de suciedad a partir
--  del cual se pide un lavado; un LED RGB muestra el modo activo.
--
--  Códigos usados:
--    DIP (modo_dip):  0 = AUTOMATICO · 1 = MANUAL · 2 = MANTENIMIENTO · 3 = EMERGENCIA
--    LED (COLOR_LED): 0 = verde      · 1 = azul   · 2 = amarillo      · 3 = rojo
-- =====================================================================
-- Versión 2: sin tabla instalacion; los umbrales del nodo están en la tabla umbral.

-- ---------------------------------------------------------------------
-- 1. Catálogos que necesita el N5 (en la v2 ya vienen en el script común;
--    ON CONFLICT DO NOTHING evita el error si ya existen).
-- ---------------------------------------------------------------------
INSERT INTO variable (idVariable, nombre, unidad) VALUES
  (9,  'modo_dip',      'código'),
  (10, 'potenciometro', 'ADC')
ON CONFLICT DO NOTHING;

INSERT INTO tipo_accion (idTipoAccion, nombre, unidad) VALUES
  (4, 'COLOR_LED', 'código')
ON CONFLICT DO NOTHING;

-- ---------------------------------------------------------------------
-- 2. Dispositivos del Nodo 5
-- ---------------------------------------------------------------------
INSERT INTO dispositivo_entrada (idEntrada, tipo, modelo, estado, idNodo) VALUES
  (51, 'DIP',           'DIP switch 2 posiciones', 'ACTIVO', 5),
  (52, 'POTENCIOMETRO', 'Potenciómetro 10 kΩ',     'ACTIVO', 5);

INSERT INTO actuador (idActuador, tipo, descripcion, estado, idNodo) VALUES
  (51, 'LED_RGB', 'LED RGB cátodo común: indica el modo de operación', 'ENCENDIDO', 5);

-- ---------------------------------------------------------------------
-- 3. Historial de modos de operación (lo escribe el gateway)
--    El script común deja un periodo AUTOMATICO abierto; se cierra aquí.
-- ---------------------------------------------------------------------
UPDATE periodo_modo SET fechaFin = '2026-11-09 09:00:00'
 WHERE fechaFin IS NULL;

INSERT INTO periodo_modo (modo, fechaInicio, fechaFin) VALUES
  ('MANUAL',        '2026-11-09 09:00:00', '2026-11-09 11:30:00'),
  ('MANTENIMIENTO', '2026-11-09 11:30:00', '2026-11-09 12:15:00'),
  ('AUTOMATICO',    '2026-11-09 12:15:00', '2026-11-09 18:40:00'),
  ('EMERGENCIA',    '2026-11-09 18:40:00', '2026-11-09 18:55:00'),
  ('AUTOMATICO',    '2026-11-09 18:55:00', NULL);   -- vigente

-- La etapa de mantenimiento queda registrada como intervención
INSERT INTO intervencion_mantenimiento (tipoTrabajo, fechaInicio, fechaFin, descripcion, idUsuario) VALUES
  ('REVISION_PANEL', '2026-11-09 11:30:00', '2026-11-09 12:15:00',
   'Modo MANTENIMIENTO activado desde el DIP del gateway para revisar el panel', 1);

-- ---------------------------------------------------------------------
-- 4. Mediciones: posición del DIP y lectura del potenciómetro
--    tiempoNodoMs = millis() del NodeMCU
-- ---------------------------------------------------------------------
INSERT INTO medicion (fechaRecepcion, tiempoNodoMs, valor, idEntrada, idVariable) VALUES
  -- DIP switch (cambios de modo)
  ('2026-11-09 09:00:02',   12000, 1, 51, 9),
  ('2026-11-09 11:30:01',  158000, 2, 51, 9),
  ('2026-11-09 12:15:03',  204000, 0, 51, 9),
  ('2026-11-09 18:40:02',  589000, 3, 51, 9),
  ('2026-11-09 18:55:01',  604000, 0, 51, 9),
  -- Potenciómetro (umbral de suciedad, 0–1023)
  ('2026-11-09 09:00:02',   12000, 512, 52, 10),
  ('2026-11-09 10:00:00',   72000, 640, 52, 10),
  ('2026-11-09 11:00:00',  132000, 655, 52, 10),
  ('2026-11-09 13:00:00',  252000, 820, 52, 10),
  ('2026-11-09 15:00:00',  372000, 815, 52, 10),
  ('2026-11-09 17:00:00',  492000, 410, 52, 10),
  ('2026-11-09 19:00:00',  612000, 405, 52, 10),
  ('2026-11-10 09:00:00',   15000, 600, 52, 10);

-- ---------------------------------------------------------------------
-- 5. Actuaciones del LED RGB (cada cambio de modo cambia el color)
-- ---------------------------------------------------------------------
INSERT INTO actuacion (fechaRecepcion, valorOrdenado, idActuador, idTipoAccion, idSolicitud) VALUES
  ('2026-11-09 09:00:03', 1, 51, 4, NULL),   -- azul: MANUAL
  ('2026-11-09 11:30:02', 2, 51, 4, NULL),   -- amarillo: MANTENIMIENTO
  ('2026-11-09 12:15:04', 0, 51, 4, NULL),   -- verde: AUTOMATICO
  ('2026-11-09 18:40:03', 3, 51, 4, NULL),   -- rojo: EMERGENCIA
  ('2026-11-09 18:55:02', 0, 51, 4, NULL);   -- verde: AUTOMATICO

-- ---------------------------------------------------------------------
-- 6. Solicitudes de lavado creadas por el gateway
--    En MANUAL el usuario la pide con el DIP; en AUTOMATICO la genera el
--    sistema cuando la suciedad supera el umbral del potenciómetro.
--    El Nodo 3 es quien las ejecuta; si sus datos ya están cargados, se
--    registra también el pulso de bomba correspondiente.
-- ---------------------------------------------------------------------
INSERT INTO solicitud_lavado (fechaCreacion, origen, estado, motivoRechazo, idUsuario) VALUES
  ('2026-11-09 10:05:00', 'MANUAL', 'EJECUTADA', NULL, 1);
-- Pulso de bomba que la atendió (solo si ya existe el actuador 31 del N3)
INSERT INTO actuacion (fechaRecepcion, valorOrdenado, idActuador, idTipoAccion, idSolicitud)
  SELECT '2026-11-09 10:05:06', 3.0, 31, 1, currval(pg_get_serial_sequence('solicitud_lavado', 'idsolicitud')) FROM actuador WHERE idActuador = 31;

INSERT INTO solicitud_lavado (fechaCreacion, origen, estado, motivoRechazo, idUsuario) VALUES
  ('2026-11-09 13:00:05', 'AUTOMATICA', 'EJECUTADA', NULL, NULL);
INSERT INTO actuacion (fechaRecepcion, valorOrdenado, idActuador, idTipoAccion, idSolicitud)
  SELECT '2026-11-09 13:00:11', 3.0, 31, 1, currval(pg_get_serial_sequence('solicitud_lavado', 'idsolicitud')) FROM actuador WHERE idActuador = 31;

INSERT INTO solicitud_lavado (fechaCreacion, origen, estado, motivoRechazo, idUsuario) VALUES
  ('2026-11-09 18:45:00', 'MANUAL', 'RECHAZADA', 'Modo EMERGENCIA activo: lavado bloqueado', 1);   -- sin pulso

-- ---------------------------------------------------------------------
-- 7. Eventos del Nodo 5 (ligados al dispositivo que los generó)
-- ---------------------------------------------------------------------
INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('CAMBIO_MODO', 'AUTOMATICO → MANUAL (DIP = 1)', '2026-11-09 09:00:02', 5);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 51);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('LAVADO_SOLICITADO', 'Solicitud manual desde el gateway', '2026-11-09 10:05:00', 5);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('CAMBIO_MODO', 'MANUAL → MANTENIMIENTO (DIP = 2)', '2026-11-09 11:30:01', 5);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 51);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('CAMBIO_MODO', 'MANTENIMIENTO → AUTOMATICO (DIP = 0)', '2026-11-09 12:15:03', 5);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 51);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('UMBRAL_AJUSTADO', 'Umbral de suciedad cambiado de 655 a 820', '2026-11-09 13:00:00', 5);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 52);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('CAMBIO_MODO', 'AUTOMATICO → EMERGENCIA (DIP = 3)', '2026-11-09 18:40:02', 5);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 51);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('CAMBIO_MODO', 'EMERGENCIA → AUTOMATICO (DIP = 0)', '2026-11-09 18:55:01', 5);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 51);


-- =====================================================================
--  datos_prueba_N4_MATRICULA.sql   (cambia MATRICULA por la del responsable)
--  Datos de prueba del Nodo 4 (Seguridad) · Eco-Tracker IoT · Equipo 4
--  Versión 2: sin tabla instalacion; umbrales en la tabla umbral.
--  Ejecutar DESPUÉS de ScriptCreacionBaseDatos_iot_Equipo4.sql
--  Si también corres el N5, corre el N5 ANTES que este (ambos escriben
--  periodo_modo y este cierra el periodo que el N5 deja abierto).
--
--  Convención del equipo: idNodo = 4 · sensores = 40 + n
--  Qué hace el N4: el PIR detecta a una persona en el techo y pone la
--  instalación en modo EMERGENCIA (el N1 pone el panel plano y el N3 bloquea
--  la bomba). Sale de EMERGENCIA tras TIEMPO_SIN_PRESENCIA segundos sin
--  movimiento (umbral 41, 30 s).
--
--  Tablas que usa: umbral, dispositivo_entrada, variable, medicion,
--  evento, evento_dispositivo, periodo_modo
-- =====================================================================

-- ---------------------------------------------------------------------
-- 1. Dispositivo del Nodo 4 (no tiene actuador propio: actúa a través
--    del modo EMERGENCIA que leen los demás nodos)
-- ---------------------------------------------------------------------
INSERT INTO dispositivo_entrada (idEntrada, tipo, modelo, estado, idNodo) VALUES
  (41, 'PIR', 'HC-SR501', 'ACTIVO', 4);

-- ---------------------------------------------------------------------
-- 2. Mediciones de presencia (variable 8 presencia: 1 = movimiento, 0 = nada)
--    Solo se envía cuando el PIR cambia de estado y un latido cada hora.
-- ---------------------------------------------------------------------
INSERT INTO medicion (fechaRecepcion, tiempoNodoMs, valor, idEntrada, idVariable) VALUES
  ('2026-11-10 09:00:00',   20000, 0, 41, 8),
  ('2026-11-10 10:00:00',   80000, 0, 41, 8),
  ('2026-11-10 11:00:00',  140000, 0, 41, 8),
  ('2026-11-10 12:00:00',  200000, 0, 41, 8),
  ('2026-11-10 13:20:04',  280004, 1, 41, 8),   -- persona detectada
  ('2026-11-10 13:21:10',  346010, 0, 41, 8),   -- deja de detectar
  ('2026-11-10 14:00:00',  380000, 0, 41, 8),
  ('2026-11-10 16:42:30',  542500, 1, 41, 8),   -- falso positivo (1 lectura)
  ('2026-11-10 16:42:33',  542503, 0, 41, 8),
  ('2026-11-10 18:00:00',  620000, 0, 41, 8);

-- ---------------------------------------------------------------------
-- 3. Cambio de modo provocado por el PIR
--    Cierra el periodo vigente y abre EMERGENCIA; al pasar 30 s sin
--    presencia vuelve a AUTOMATICO.
-- ---------------------------------------------------------------------
UPDATE periodo_modo SET fechaFin = '2026-11-10 13:20:05'
 WHERE fechaFin IS NULL;

INSERT INTO periodo_modo (modo, fechaInicio, fechaFin) VALUES
  ('EMERGENCIA', '2026-11-10 13:20:05', '2026-11-10 13:21:40'),
  ('AUTOMATICO', '2026-11-10 13:21:40', NULL);   -- vigente

-- ---------------------------------------------------------------------
-- 4. Eventos del Nodo 4, ligados al PIR
-- ---------------------------------------------------------------------
INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('INTRUSION', 'Movimiento detectado en el techo: modo EMERGENCIA', '2026-11-10 13:20:05', 4);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 41);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('FIN_EMERGENCIA', '30 s sin movimiento: vuelve a modo AUTOMATICO', '2026-11-10 13:21:40', 4);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 41);

INSERT INTO evento (tipo, descripcion, fechaRecepcion, idNodo) VALUES
  ('FALSO_POSITIVO', 'Una sola lectura de 3 s; no confirma presencia, no se activa EMERGENCIA', '2026-11-10 16:42:33', 4);
INSERT INTO evento_dispositivo (idEvento, idEntrada) VALUES (currval(pg_get_serial_sequence('evento', 'idevento')), 41);
