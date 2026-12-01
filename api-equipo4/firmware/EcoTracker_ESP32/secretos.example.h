// secretos.example.h · plantilla (sí se sube a GitHub)
// 1) Copia este archivo como secretos.h en la misma carpeta
// 2) Pon el nombre y la contraseña de la red, y la IP de la laptop que corre la API
#pragma once
const char* WIFI_SSID = "NOMBRE_DE_LA_RED";
const char* WIFI_PASS = "CONTRASENA_DE_LA_RED";
const char* API_BASE  = "http://192.168.1.100:3000/api";   // IP de la laptop: ipconfig getifaddr en0
