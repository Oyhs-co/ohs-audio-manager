# Protocolo de validación física (VS-06.6)

> Distingue las validaciones con hardware/software real del soak automatizado (backend null, `tests/soak`).
> **El soak automatizado no demuestra comportamiento físico.** Ninguna casilla de este documento se marca
> sin ejecución real y evidencia registrada.

Fecha de creación: 2026-12-12 (Fase 06)
Hardware declarado disponible: **únicamente salida de audio integrada del PC**.
MIDI y sACN con hardware real: **bloqueados** hasta disponer de equipo.

## Cómo ejecutar

```sh
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release          # automatizado (unit + soak) — prerrequisito
start build\windows-msvc-release\ohs-audio-manager.exe
```

Registro de cada prueba: completar la tabla con fecha, resultado y evidencia (captura, grabación o nota).
Una prueba "aprobada" sin evidencia no cuenta.

---

## 1. Audio (ejecutable ahora con salida integrada)

| # | Prueba | Pasos | Criterio de aceptación | Resultado | Evidencia |
|---|---|---|---|---|---|
| A1 | Reproducción básica 48 kHz | Cargar WAV/MP3 a 48 kHz, reproducir 2 min | Sin ruidos, cortes ni glitches audibles; medidores responden | ☐ | |
| A2 | Resampleo 44.1 kHz | Cargar pista a 44.1 kHz (el motor abre a 48 kHz) | Sin pitch/velocidad audible anómala; sin artefactos | ☐ | |
| A3 | Mezcla de dos decks | Cargar y reproducir A y B; mover faders y crossfader | Transición continua, sin clics al mover controles | ☐ | |
| A4 | EQ y limitador | Bajar graves a 0, subir master con pista fuerte | EQ audible; el limitador evita clipping audible (techo 0.95) | ☐ | |
| A5 | Desconexión de dispositivo | Reproducir y deshabilitar el dispositivo en Windows (Configuración → Sonido) | Aviso visible de pérdida; recuperación automática o manual exitosa; sin crash | ☐ | |
| A6 | Reconexión | Rehabilitar el dispositivo; pulsar "Usar dispositivo" | La reproducción reanuda sin crash; selección persistida funciona | ☐ | |
| A7 | Reproducción prolongada | 30–60 min continuos con playlist | Sin degradación, fugas visibles (uso de RAM estable) ni errores en `ohs-audio-manager.log` | ☐ | |
| A8 | Cierre durante reproducción | Cerrar la app reproduciendo | Cierre limpio; sin entradas de error inesperadas en el log | ☐ | |

**Limitación conocida:** el tamaño de buffer no es configurable desde la UI hoy (miniaudio usa sus
valores por defecto). La prueba con buffers pequeños/grandes queda condicionada a exponer esa
configuración (pendiente de planificar; no forma parte de VS-06.6).

## 2. MIDI (bloqueado — requiere controlador físico)

| # | Prueba | Criterio | Resultado |
|---|---|---|---|
| M1 | Enumeración | El controlador aparece en la lista de dispositivos | ☐ |
| M2 | Notas | Note 60/61 disparan play/pause A/B (mapping por defecto) | ☐ |
| M3 | CC | CC 18/19/20/21 mueven faders A/B, crossfader y master | ☐ |
| M4 | Mapping personalizado | Importar mapping JSON y verificar respuesta | ☐ |
| M5 | Desconexión | Desconectar USB durante uso; reconectar | Sin crash; recuperación razonable |

## 3. sACN / iluminación (bloqueado — requiere receptor)

Opciones válidas cuando se disponga: bridge sACN→DMX real con fixture, o receptor software
(p. ej. sACNView) escuchando el host:puerto configurado. Sin receptor, la transmisión solo está
validada por loopback UDP en pruebas unitarias.

| # | Prueba | Criterio | Resultado |
|---|---|---|---|
| S1 | Recepción de paquete | El receptor muestra el universo con los valores de la escena | ☐ |
| S2 | Secuencia | Los pasos llegan en orden y con la duración configurada | ☐ |
| S3 | Host inalcanzable | Configurar host inexistente | Error visible en la UI; la app no se degrada |
| S4 | Beat sync | (Tras VS-09.3) Los beats disparan cambios al tempo | ☐ |

## 4. Operación completa de evento (bloqueada — requiere 1–3 + VS-09.x)

Ensayo de un evento completo con checklist operativo (`event_manager`). Pendiente de definir
cuando las categorías anteriores estén ejecutadas.

---

## Estado al cierre de Fase 06

- [ ] Sección 1 (audio) ejecutada con evidencia.
- [ ] Sección 2 (MIDI) — bloqueada por hardware.
- [ ] Sección 3 (sACN) — bloqueada por receptor.
- [ ] VS-06.6 se cierra solo cuando las secciones aplicables tengan evidencia; las bloqueadas
      quedan declaradas como tales, no como aprobadas.
