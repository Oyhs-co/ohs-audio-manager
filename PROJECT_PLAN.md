# OHS AudioManager — Plan maestro de ingeniería

>
> **Documento de referencia para agentes de desarrollo y colaboradores**
>
> Estado: Fases 00–05 implementadas (v0.8.0); Fases 06–11 planificadas
> Versión del documento: 2.0
> Última revisión contra el código: commit `d4a93e6561072fd62385100db786439b41e00821` (`main`, 2026-12-12)
> Plataforma objetivo: Windows y Linux
> Idioma de documentación: español
> Lenguaje principal: C++23

---

## 1. Propósito del documento

Este documento define la visión, el alcance, las decisiones arquitectónicas, el stack tecnológico, las restricciones técnicas, la estrategia de calidad y el plan de implementación de **OHS AudioManager**.

Está escrito para que agentes de programación puedan trabajar sobre el repositorio sin inventar requisitos, introducir dependencias innecesarias ni implementar módulos fuera de orden.

### 1.1. Instrucción principal para agentes

Trata este documento como el baseline del proyecto. Antes de modificar código:

1. Inspecciona el estado real del repositorio y sus instrucciones locales (`AGENTS.md`, `README.md` y documentación relacionada). **Nota:** `AGENTS.md` está desactualizado (describe el repositorio como baseline vacío); este plan y el código mandan.
2. Identifica la fase y el vertical slice activo (§12 y §26).
3. Lee los ADR aplicables (§20).
4. Comprueba las versiones y licencias reales de las dependencias existentes (§4, `legal/DEPENDENCY_LICENSES.md`).
5. Implementa únicamente el alcance solicitado y sus dependencias directas.
6. Añade o actualiza pruebas y documentación.
7. Ejecuta las verificaciones que permita el entorno y comunica cuáles no se pudieron ejecutar.

**No asumas que este documento describe código que ya existe.** El repositorio y sus pruebas son la fuente de verdad sobre el estado implementado. La sección §26 registra, con evidencia, qué está verificado y qué no.

### 1.2. Prioridades de ingeniería

En caso de conflicto, prioriza en este orden:

1. Seguridad operacional y estabilidad de audio.
2. Correctitud funcional.
3. Separación de responsabilidades y testabilidad.
4. Portabilidad Windows/Linux.
5. Mantenibilidad y claridad.
6. Rendimiento medido.
7. Amplitud de funcionalidades.

No sacrifiques estabilidad de audio por efectos visuales, funciones secundarias o abstracciones prematuras.

### 1.3. Convención de estados de las tareas

Este plan distingue explícitamente:

- **Implementado**: integrado, con pruebas automatizadas ejecutadas y evidencia registrada.
- **Implementado parcialmente**: existe código que cubre parte del alcance; falta el resto.
- **Integrado sin validación suficiente**: existe y se usa, pero faltan pruebas o validación (p. ej., sin hardware real).
- **Pendiente**: no iniciado.
- **Bloqueado**: no puede iniciarse hasta resolver una dependencia (indicada).
- **Requiere investigación**: la solución no está decidida; primero medir/probar.

---

## 2. Visión del producto

OHS AudioManager es una aplicación de escritorio multiplataforma para reproducción y mezcla de audio, orientada a evolucionar hacia una herramienta de gestión audiovisual para eventos (operación DJ, iluminación, inventario y operación comercial).

### 2.1. Objetivos del producto

- Reproducir archivos de audio con estabilidad.
- Gestionar dos decks independientes.
- Mezclar señales mediante un mixer digital.
- Aplicar procesamiento DSP.
- Administrar bibliotecas musicales, listas y metadatos.
- Integrar controladores MIDI comerciales y personalizados.
- Gestionar perfiles de dispositivos y configuraciones de hardware.
- Incorporar iluminación de forma desacoplada del motor de audio.
- Administrar configuraciones y perfiles operativos de eventos.
- Distribuir versiones para Windows y Linux.

### 2.2. Alcance inicial (cumplido) y extensiones

Las capacidades que el baseline original declaraba "fuera del primer hito" (iluminación sACN, sincronización por beats, perfiles audiovisuales, modo evento, inventario) **están implementadas como módulos headless con pruebas** (Fase 04–05). Lo que sigue pendiente es su **integración en la interfaz y validación con hardware** (Fases 06–09), no su diseño.

El producto no pretende replicar todas las funciones de VirtualDJ, Mixxx o Ableton; crece por slices validados.

### 2.3. Escenario de hardware conocido

- Computador Windows o Linux.
- Salida de audio integrada del computador.
- Parlantes activos y pasivos, amplificador externo para los pasivos.
- Sin interfaz de audio dedicada, sin fixtures DMX, sin bridge sACN→DMX todavía.
- Interés en controles de software y controladores MIDI comerciales.

**Limitación vigente:** con una única salida estéreo integrada existe un bus Master lógico y un bus Cue lógico (pre-fader/PFL calculado, VS-02.7), pero no una preescucha físicamente independiente. Requiere interfaz con al menos dos pares estéreo.

---

## 3. Principios de desarrollo

### 3.1. Modularidad pragmática

- Cada módulo tiene una responsabilidad clara; dependencias hacia interfaces estables.
- Evitar dependencias circulares. **Excepción vigente a corregir:** ciclo CMake entre `audio_engine` y `mixer_engine` (§26, VS-11.3).
- No crear módulos vacíos por anticipado.
- Mantener el núcleo de dominio independiente de wxWidgets, miniaudio, RtMidi y SQLite.

### 3.2. Vertical slices como unidad de entrega

El desarrollo se organiza en vertical slices: incrementos pequeños que atraviesan las capas necesarias y entregan una capacidad observable y verificable. Cada slice define problema, resultado observable, alcance incluido/excluido, contratos, pruebas, criterios de aceptación y documentación afectada (fichas en `docs/development/slices/`).

### 3.3. Calidad antes de expansión

- Advertencias altas (`/W4 /permissive-` en MSVC, `-Wall -Wextra -Wpedantic` en GCC).
- Probar lógica de dominio sin hardware; medir antes de optimizar.
- Registrar decisiones importantes en ADR.
- **CI debe estar verde** (§26: actualmente roja — VS-06.0).

### 3.4. Documentación como parte del código

Markdown para guías y decisiones; CMake para configuración reproducible; fichas de slice por entrega. Los comentarios de código solo aclaran decisiones no evidentes.

---

## 4. Stack tecnológico aprobado

No reabrir la selección del stack sin evidencia de un impedimento técnico, incompatibilidad o problema de licencia concreto. Versiones verificadas en `CMakeLists.txt` (FetchContent, tags fijados) y registradas en `legal/DEPENDENCY_LICENSES.md`:

| Responsabilidad | Tecnología | Versión exacta (verificada) | Licencia | Uso |
|---|---|---|---|---|
| Lenguaje | C++23 | `CMAKE_CXX_STANDARD 23`, sin extensiones | ISO/IEC 14882:2024 | Código principal |
| GUI | wxWidgets | 3.3.4 (tag `v3.3.4`) | wxWindows Library Licence 3.1 | Interfaz de escritorio |
| Audio I/O | miniaudio | 0.11.26 | MIT-0 / dominio público | Dispositivos y streams |
| MIDI | RtMidi | 6.1.0 | MIT | Entrada/salida MIDI |
| Persistencia | SQLite | 3.55.0 (amalgamation, SHA3-256 verificado) | Dominio público (`blessing`) | Metadatos y configuración |
| JSON | nlohmann/json | 3.12.0 | MIT | Mappings MIDI y perfiles |
| Build | CMake | ≥ 3.28 + Ninja | BSD-3-Clause | Construcción |
| Testing | GoogleTest | 1.18.0 | BSD-3-Clause | Pruebas unitarias y soak |
| CI | GitHub Actions | — | Términos del servicio | Automatización |
| DSP | Implementación propia en C++ | — | Código del proyecto | EQ, limitador |
| Packaging | CPack (ZIP) | proyecto 0.8.0 | — | Distribución |
| Empaquetado de licencias | `legal/DEPENDENCY_LICENSES.md`, `legal/THIRD_PARTY_NOTICES.md` | — | — | Inventario |

### 4.1. Decisiones sobre tecnologías evaluadas

- **JUCE:** descartado como dependencia central por su esquema AGPL/comercial.
- **Qt 6:** viable, no seleccionado para reducir obligaciones de distribución.
- **wxWidgets:** GUI principal por su modelo de licencia. La rama 3.3.x es de desarrollo; el proyecto fija el tag exacto y documenta los riesgos en VS-08.6.
- **Dear ImGui:** no como GUI principal.
- **PortAudio:** no sustituir miniaudio sin prueba comparativa que demuestre un impedimento.
- **FFmpeg:** no incorporar automáticamente; auditar codecs y licencias antes.

### 4.2. Política de dependencias

Antes de añadir una dependencia: confirmar que no existe capacidad equivalente, identificar el problema concreto, verificar mantenimiento y versión, identificar licencia SPDX, revisar transitivas, evaluar impacto en binarios, registrar la decisión y añadirla al inventario de terceros.

### 4.3. Auditoría de licencias

El proyecto aspira a distribuirse como software propietario. Mantener `legal/` con `DEPENDENCY_LICENSES.md` (existe, actualizado 2026-12-10) y `THIRD_PARTY_NOTICES.md` (existe). Pendiente (VS-11.1/VS-10.5): auditoría automatizada (ScanCode Toolkit como herramienta externa, nunca dependencia del producto), copia de textos de licencia junto al instalador y verificación de términos de redistribución de codecs integrados de miniaudio (dr_mp3, dr_flac, dr_wav).

### 4.4. C++23 y optimización de procesos

C++23 es el estándar estable publicado. Usar sus características (`std::expected`, `std::span`/`std::string_view`, `std::ranges`, `std::format`, `std::jthread`, etc.) cuando reduzcan código o errores.

Restricciones vigentes:

- Sin módulos C++ (`import std`); usar headers.
- Sin `std::stacktrace` en el callback de audio.
- Sin `-march=native` en binarios distribuidos.
- Medir antes de optimizar; LTO/PGO solo con comparación reproducible.
- CMake Presets + Ninja; caché de compilación (ccache/sccache) por incorporar en CI.

---

## 5. Arquitectura

### 5.1. Estilo arquitectónico

**Monolito modular** con capas lógicas (Presentation → Application → Domain/Hardware → Infrastructure). La separación es lógica, no en bibliotecas dinámicas ni procesos.

### 5.2. Estado real de la arquitectura (verificado)

| Elemento del plan original | Estado real |
|---|---|
| `core/domain`, `core/common` | **No existen.** La lógica de dominio vive dentro de los módulos (`playback_core` en `audio_engine`, `deck` en `deck_engine`, `mixer` en `mixer_engine`, DSP en `dsp_engine`) |
| `core/application` | Existe: `PlaybackService` (caso de uso de reproducción sobre dos decks) |
| `infrastructure/logging` | Existe: `Logger` asíncrono |
| `infrastructure/{audio,midi,persistence,filesystem}` | **No existen como capas**: la persistencia SQLite vive dentro de `library_manager` y `lighting_engine` (desviación pragmática documentada en las fichas VS-03.1/VS-04.1) |
| `modules/device_manager` | No existe como módulo; la lógica está en `audio_engine` (`device_selection.cpp`) |
| `modules/profile_manager` | No existe; configuración en `wxFileConfig` y perfiles en `lighting_engine`/`event_manager` |
| `third_party/`, `resources/` | No existen (dependencias por FetchContent) |

Esta desviación es aceptable y se mantiene; no reorganizar "de nombre" sin un motivo técnico (VS-11.1 la documentará).

### 5.3. Módulos implementados

| Módulo | Responsabilidad | Estado |
|---|---|---|
| `audio_engine` | Ciclo de vida del motor, streams miniaudio, buses, decodificación WAV/MP3, selección de dispositivos | Implementado |
| `deck_engine` | Estado y transporte por deck + EQ de tres bandas | Implementado |
| `mixer_engine` | Canales (fuente+fader+EQ), crossfader, buses master/cue | Implementado |
| `dsp_engine` | EQ biquad RBJ, limitador master | Implementado |
| `library_manager` | Biblioteca SQLite (migraciones v1→v5), playlists, cue/loops, waveform+cache, BPM | Implementado |
| `midi_engine` | Enumeración, parser, mapping a comandos, JSON de mappings | Implementado |
| `lighting_engine` | Fixtures, escenas, secuencias, BeatSync, sACN/E1.31 (UDP), repositorio SQLite, perfiles JSON | Implementado **headless** (sin UI) |
| `event_manager` | Perfiles de evento, inventario, checklist (JSON por evento) | Implementado **headless** (sin UI) |
| `infrastructure/logging` | Logger asíncrono | Implementado e integrado |
| `apps/desktop` | `Frame` única con toda la UI (~51 KB) | Implementado; **refactorización pendiente** (VS-07.5) |

### 5.4. Reglas de dependencia

- Presentation depende de Application; nunca al revés.
- Domain sin dependencia de frameworks gráficos, audio, BD ni SO.
- El motor de audio no depende de wxWidgets.
- MIDI traduce mensajes a comandos de aplicación; no muta decks/mixer directamente (verificado: `MidiCommand` + `CallAfter` en UI).
- Lighting Engine desacoplado del audio (verificado: sin referencias cruzadas; la sincronización consumirá métricas/eventos, VS-09.3).
- Evitar un Event Bus genérico dentro del callback de audio.

---

## 6. Reglas críticas del motor de audio

El audio en tiempo real tiene requisitos diferentes al resto de la aplicación.

### 6.1. Audio callback

El callback debe realizar trabajo acotado y predecible.

**No hacer dentro del callback:** filesystem, SQLite, red, UI, logging síncrono, esperas/locks bloqueantes, asignaciones dinámicas repetidas, decodificación pesada, operaciones de duración impredecible.

**Preferir:** buffers preasignados, atomics con el modelo de memoria correcto, colas de comandos no bloqueantes, DSP acotado, snapshots con ciclo de vida controlado, telemetría atómica.

No asumir que cualquier estructura lock-free es correcta: documentar y probar el modelo de concurrencia (§26 hallazgo VS-06.1).

### 6.2. Workers

Fuera del callback: lectura/decodificación de archivos, análisis BPM, generación de waveform, acceso a BD, logging, operaciones de dispositivo bloqueantes.

### 6.3. Control de ciclo de vida

Definir explícitamente inicialización, enumeración, apertura, configuración, inicio/parada, cambio de dispositivo, desconexión inesperada, recuperación y cierre ordenado. La UI nunca destruye recursos que el callback esté usando sin protocolo de cierre seguro. (Verificado: el dispositivo permanece abierto y en silencio cuando no hay decks sonando; `ma_device_uninit` solo desde control.)

### 6.4. Formatos y audio

WAV y MP3 (decodificadores integrados de miniaudio, VS-01.4). FLAC/Vorbis disponibles en el amalgamado pero no habilitados en la UI; auditar antes de ampliar. No asumir que soporte de I/O equivale a todos los formatos.

### 6.5. Master y Cue

Buses Master y Cue lógicos implementados (VS-02.7). La preescucha independiente física queda condicionada a hardware con salidas independientes (§2.3).

---

## 7. Gestión de dispositivos y perfiles

### 7.1. Dispositivos de audio

Enumeración con capacidades nativas (canales, rangos de sample rate), identificador estable (`backend_id` hexadecimal del `ma_device_id`), persistencia de la selección y fallback al predeterminado con aviso en UI (VS-01.3, VS-01.9). No persistir índices de enumeración.

### 7.2. Parlantes y amplificación

El software ayuda a configurar ruteo y niveles (limitador master, clamp de ganancias), no asume modelos ni potencias eléctricas.

### 7.3. Perfiles de hardware

Perfiles de evento e inventario implementados como datos (VS-05.1/05.2). Pendiente su integración en UI (VS-09.2) y su vinculación con el estado vivo del motor.

---

## 8. MIDI

Flujo implementado (VS-03.7–03.9): dispositivo → RtMidi → parser → mapping (datos, persistente, import/export JSON validado) → comando de aplicación → UI via `CallAfter`. El mixer y los decks no conocen el origen del comando.

Alcance pendiente: aprendizaje de controles, múltiples puertos, gestión de desconexión/reconexión (VS-10.2), envío MIDI.

---

## 9. Iluminación y operación de eventos

### 9.1. Lighting Engine (implementado headless)

sACN/E1.31 sobre UDP elegido como primer protocolo (ADR-013, unicast). Fixtures, escenas, secuencias, BeatSync y perfiles audiovisuales implementados con pruebas unitarias y receptor de loopback UDP. **Sin UI y sin hardware DMX real** (ficha VS-04.1-VS-04.6).

### 9.2. Sincronización

`BeatSync` sondea posición/BPM en hilo propio y dispara por frontera de beat (fuera del callback de audio). Pendiente: validar NaN/infinitos (VS-06.4) y conectar con el motor a través del bus de aplicación (VS-09.3).

### 9.3. Event Manager (implementado headless)

Perfiles de evento (JSON por evento), inventario, checklist. Pendiente integración en UI (VS-09.2). El "modo evento" actual de la UI (VS-05.4) solo oculta controles avanzados; no está vinculado a `event_manager`.

---

## 10. Persistencia y archivos

SQLite almacena metadatos musicales (migraciones v1→v5 en `library_manager`), playlists, cue points, loops, waveform cacheada y BPM; y tablas independientes de fixtures/escenas en `lighting_engine`. Los archivos musicales permanecen en el filesystem (solo referencias y metadatos). Configuración de usuario en `wxFileConfig`. Perfiles de evento en JSON por evento. No acceder a SQLite desde el callback de audio (verificado).

---

## 11. Estructura del repositorio (real)

```text
ohs-audio-manager/
├── AGENTS.md                    # desactualizado (VS-11.1); sin trackear en git
├── PROJECT_PLAN.md              # este documento; sin trackear en git
├── README.md
├── CMakeLists.txt               # FetchContent de todas las dependencias; CPack ZIP
├── CMakePresets.json            # windows-msvc/linux-gcc × debug/release
├── .github/workflows/ci.yml     # Windows/MSVC + Linux/GCC (Release)
├── apps/desktop/                # main.cpp (~51 KB, Frame única), version.hpp
├── core/application/            # PlaybackService
├── infrastructure/logging/      # Logger asíncrono
├── modules/
│   ├── audio_engine/  deck_engine/  dsp_engine/  mixer_engine/
│   ├── library_manager/  midi_engine/
│   ├── lighting_engine/         # headless
│   └── event_manager/           # headless
├── tests/unit/                  # 25 TUs GoogleTest
├── tests/soak/                  # soak_test (~60 s, backend null, CTest)
├── docs/
│   ├── architecture/adr/        # solo ADR-013 (ADR-001..012 pendientes como archivos)
│   ├── development/slices/      # 29 fichas VS-00.x … VS-05.x
│   └── operations/release_checklist.md
└── legal/                       # DEPENDENCY_LICENSES.md, THIRD_PARTY_NOTICES.md
```

### 11.1. Convenciones de código

- C++23 sin extensiones; `std::expected` para errores recuperables; `std::span`/`std::string_view` para vistas.
- Advertencias `/W4 /permissive- /Zc:__cplusplus` (MSVC) y `-Wall -Wextra -Wpedantic` (GCC).
- **Pendiente:** `.clang-format`, `.clang-tidy` y `CONTRIBUTING.md` no existen todavía (VS-11.1).
- RAII y ownership explícito; sin raw owning pointers; excepciones no escapan del callback de audio.

---

## 12. Roadmap

### Fases 00–05 — Implementadas (v0.8.0)

| Fase | Alcance | Estado | Evidencia |
|---|---|---|---|
| 00 — Fundación | CMake, CI, wx, dependencias, GoogleTest | Implementado | fichas VS-00.1–00.5; historial git |
| 01 — Audio Foundation | Motor, dispositivos, WAV, transporte, volumen, telemetría, recuperación | Implementado | fichas VS-01.1–01.9; `tests/unit` |
| 02 — DJ Core | Decks A/B, mixer, faders, crossfader, EQ, buses, limitador | Implementado | fichas VS-02.1–02.8 |
| 03 — Biblioteca y MIDI | Biblioteca SQLite, playlists, cue/loops, waveform, BPM, MIDI completo | Implementado | fichas VS-03.1–03.9 |
| 04 — Integración audiovisual | Fixtures, escenas, sACN, secuencias, BeatSync, perfiles (headless) | Implementado sin UI ni hardware | ficha VS-04.1–04.6; ADR-013 |
| 05 — Operación comercial | Logging, perfiles de evento, inventario, checklist, modo evento (ocultar controles), ZIP, soak, 0.8.0 | Implementado (modo evento parcial) | ficha VS-05.1–05.7; checklist release |

**Salvedades verificadas de las Fases 00–05** (detalle en §26):

- CI roja en `main` desde 2026-12-12 (fallo de compilación GCC) — VS-06.0.
- Defectos de concurrencia y robustez en la ruta de audio — VS-06.1/06.2.
- Iluminación y eventos no accesibles desde la aplicación — VS-06.5/09.1/09.2.
- UI funcional pero con defectos de codificación, waveform y estructura — VS-07.x.
- Sin validación con hardware real — VS-06.6.

### Fase 06 — Seguridad y robustez del motor

#### VS-06.0 — Restaurar CI verde

- **Prioridad:** crítica (bloqueante de todo el plan). **Estado:** Implementado y **verificado**: CI verde en Windows/MSVC (11m) y Linux/GCC (19m) — run `49013733976`.
- **Descripción:** `main` no compila en Linux/GCC 14: `wav_loader.cpp:142` usa `std::sqrt` sin `#include <cmath>` (MSVC lo resuelve por include transitivo; GCC no). Runs fallidos: `48998394175` (HEAD `d4a93e6`) y `48978337447`. Windows/MSVC verde.
- **Justificación:** ningún slice puede declararse cerrado con "CI verde" si la CI está roja; el fallo demuestra que solo compilar en MSVC no garantiza portabilidad.
- **Archivos:** `modules/audio_engine/src/wav_loader.cpp` (añadir `<cmath>`), `tests/unit` (compilación).
- **Dependencias:** ninguna. Bloquea VS-10.5 y el cierre de cualquier slice nuevo.
- **Criterios de aceptación:** build y `ctest` verdes en los dos jobs de CI sobre `main`; incluir `<cmath>` (o el header estándar correcto) en cada TU que use `std::` matemáticas.
- **Pruebas:** CI completa en verde; build local GCC (si hay WSL/entorno) opcional.
- **Evidencia:** enlace al run de CI verde sobre el commit del fix.

#### VS-06.1 — Seguridad del ciclo de vida de buffers de audio

- **Prioridad:** crítica. **Estado:** Implementado (triple buffer con CAS exclusivos; 174/174 local).
- **Descripción:** `PlaybackState::prepare()` (`modules/audio_engine/src/playback_core.cpp`) escribe el buffer inactivo con `vector::assign` (puede realojar) y alterna `active_buffer`. El callback toma `my_index` al inicio del bloque y solo evita escribir `read_frame` si el índice cambió a mitad de bloque. **Riesgo confirmado por inspección:** dos `prepare()` rápidos dentro del mismo bloque (cambio de pista en cadena) hacen que el segundo escriba/realoje el buffer que el callback sigue leyendo vía la referencia `samples` → carrera de datos y posible use-after-free. El check de mitad de bloque protege `read_frame`, no la lectura en curso.
- **Justificación:** corrupción de memoria audible/crash en operación DJ real; viola §6.1.
- **Archivos:** `modules/audio_engine/{include/ohs/audio/playback_core.hpp, src/playback_core.cpp}`, `modules/audio_engine/src/audio_engine.cpp`, `core/application` (carga), `tests/unit/{audio_engine_test.cpp, playback_service_test.cpp}`.
- **Dependencias:** VS-06.0 (CI verde para validar).
- **Restricción:** sin mutex ni asignaciones ni esperas en el callback. Opciones a evaluar (decidir con medición): triple buffer con índice de "buffer en uso por el callback" reclamado/liberado con atomics (acquire/release), o copia del bloque a buffer del motor con reclamo posterior; documentar propiedad y reclamación.
- **Criterios de aceptación:** el callback nunca accede a memoria invalidada; cargas repetidas y cambios rápidos de pista sin carreras (TSan o prueba de estrés determinista); el hilo de audio no se bloquea; el modelo de propiedad y reclamación de buffers queda documentado en el contrato de `PlaybackState`.
- **Pruebas:** cambios de pista durante reproducción (repetidos, deterministas), stop/pause/shutdown durante bloque, recuperación de dispositivo con pista cargada.
- **Evidencia:** prueba nueva que falle con la implementación actual (o que TSan detecte) y pase con la corrección; ADR o sección en `playback_core.hpp` con el modelo de concurrencia.

#### VS-06.2 — Robustez del callback ante tamaños variables

- **Prioridad:** crítica. **Estado:** Implementado (render por tramos con centinela NaN probado hasta 16384; 174/174 local).
- **Descripción:** en `playback_data_callback` (`modules/audio_engine/src/audio_engine.cpp`) el mixer renderiza `frames = min(frame_count, EngineTelemetry::kCueFrames)` (8192), pero el limitador recorre el `frame_count` completo: si el backend entrega más de 8192 frames, el resto de la salida contiene memoria sin inicializar (el limiter la procesa tal cual). El bus cue sí está acotado al límite.
- **Justificación:** salida corrupta y comportamiento indefinido con backends de bloques grandes.
- **Archivos:** `modules/audio_engine/src/audio_engine.cpp`, `modules/mixer_engine`, `tests/unit/audio_engine_test.cpp`.
- **Dependencias:** VS-06.0.
- **Criterios de aceptación:** todo el bloque recibido se procesa (procesamiento por segmentos o estrategia equivalente); sin muestras sin inicializar; el bus cue sin accesos fuera de límites; pruebas con tamaños variables incluidos > 8192 frames; sin asignaciones dinámicas en el callback; tiempo de procesamiento acotado.
- **Pruebas:** callback simulado con 128/256/512/8192/16384 frames verificando que toda la salida es numéricamente definida.
- **Evidencia:** prueba nueva con bloque > 8192 que falle antes y pase después.

#### VS-06.3 — Importación transaccional de perfiles

- **Prioridad:** alta. **Estado:** Implementado (guard RAII `Transaction`; prueba de rollback en verde).
- **Descripción:** `load_profile_json` (`modules/lighting_engine/src/profile.cpp`) valida todo el JSON antes de insertar, pero las inserciones de fixtures y escenas se ejecutan sentencia a sentencia **sin transacción SQLite** (`repository.cpp` no tiene BEGIN/COMMIT/ROLLBACK): un fallo a mitad (UNIQUE residual, E/S) deja una importación parcial.
- **Justificación:** la BD puede quedar inconsistentes con "fixture (importado)" duplicados o escenas sin canales.
- **Archivos:** `modules/lighting_engine/{src/repository.cpp, src/profile.cpp, include/ohs/lighting/repository.hpp}`.
- **Dependencias:** VS-06.0.
- **Criterios de aceptación:** la importación completa se confirma con COMMIT; cualquier fallo produce ROLLBACK; no quedan fixtures o escenas parciales; la aplicación conserva su estado anterior tras un fallo.
- **Pruebas:** import válida; JSON inválido; duplicados con sufijo; fallo de persistencia simulado a mitad (p. ej., fixture que fuerza error) verificando que la BD queda como antes.
- **Evidencia:** prueba de import interrumpida que demuestre atomicidad.

#### VS-06.4 — Robustez de BeatSync y SequencePlayer

- **Prioridad:** alta. **Estado:** Implementado (NaN/inf, excepciones de frontera, arranque concurrente y secuencia atómica; 174/174 local).
- **Descripción / hallazgos verificados:**
  - `BeatSync::run()` (`modules/lighting_engine/src/beat_sync.cpp`): `bpm < 30.0` **no captura NaN** ni infinito; un BPM no finito mientras el hilo corre produce `period = NaN/0` y el cast `position/period → uint64_t` es comportamiento indefinido.
  - `on_beat_` es un `std::function` invocado desde el hilo de BeatSync: una excepción del callback termina el proceso (`std::terminate`).
  - `SequencePlayer::run()` puede lanzar implícitamente (`std::bad_alloc` en `list_scenes()`) y terminaría el hilo sin diagnóstico.
  - `SacnSender::sequence_` **no es atómico**: si UI y secuencia envían a la vez (posible desde VS-09.1) hay carrera sobre el contador de secuencia E1.31.
- **Justificación:** UB numérico y crashes en el subsistema de iluminación.
- **Archivos:** `modules/lighting_engine/{src/beat_sync.cpp, src/sequence.cpp, src/sacn.cpp, include/ohs/lighting/{beat_sync.hpp, sequence.hpp, sacn.hpp}}`, `tests/unit/{beat_sync_test.cpp, sequence_test.cpp, sacn_test.cpp}`.
- **Dependencias:** VS-06.0.
- **Criterios de aceptación:** ningún valor no finito provoca operaciones numéricas inválidas (NaN/inf rechazados o saneados en `set_bpm` y en el bucle); rango de BPM válido definido y probado; un error en un callback no termina el hilo (captura en la frontera, registro del error); `stop()`/destrucción sin carreras; pausa/resume y cambios de tempo resincronizan sin disparar en ráfaga; conversión tiempo↔beat↔índice con pruebas deterministas.
- **Pruebas:** BPM NaN/inf/0/1000; callbacks que lanzan; stop durante ejecución; seek con salto mayor que `kMaxBurst`; acceso concurrente a `SacnSender` (si se decide hacerlo seguro).
- **Evidencia:** pruebas unitarias nuevas deterministas en verde.

#### VS-06.5 — Integración real de iluminación en la aplicación

- **Prioridad:** alta. **Estado:** Implementado (fachada `LightingService` + `LightingPanel` provisional; pruebas de loopback en verde). Validación con receptor sACN real pendiente (VS-06.6).
- **Descripción:** `lighting_engine` no está enlazado ni referenciado por `apps/desktop` (verificado: `main.cpp` sin include ni uso; CMake del ejecutable sin `lighting_engine`). El usuario no puede gestionar fixtures, escenas ni secuencias. La ficha VS-04 lo declara "headless".
- **Justificación:** el módulo existe y está probado, pero no entrega valor al usuario; la Fase 04 no puede considerarse "integrada".
- **Alcance mínimo de cierre:** enlazar `lighting_engine` al ejecutable; servicios de aplicación (fachada) para CRUD de fixtures/escenas, ejecución de secuencias y envío sACN; **panel provisional mínimo** (lista de fixtures, botones crear/eliminar escena, iniciar/detener secuencia, host:puerto sACN) que VS-09.1 reemplazará por el panel definitivo; estados de error visibles y recuperables en UI; sin dependencia del callback de audio.
- **Archivos:** `apps/desktop/src/main.cpp` (o los paneles resultantes de VS-07.5), `apps/desktop/CMakeLists.txt`, `core/application` (nueva fachada de iluminación, p. ej. `LightingService`), `modules/lighting_engine`.
- **Dependencias:** VS-06.0; coordinación con VS-07.5 (no hacerlo dentro de un `main.cpp` ya de por sí monolítico más de lo imprescindible); VS-09.3 para la parte de sincronización con música.
- **Criterios de aceptación:** el usuario puede consultar/gestionar fixtures, crear/aplicar escenas, iniciar/detener secuencias y configurar host:puerto sACN desde la aplicación; los errores de red (envío fallido, host inalcanzable) son visibles y recuperables; la sincronización con música queda tras VS-09.3; el motor de audio no depende del transporte de iluminación (verificar con un test de compilación/deps).
- **Pruebas:** unitarias de la fachada; prueba de integración de transmisión contra receptor UDP de loopback.
- **Evidencia:** captura o prueba manual documentada en la ficha del slice + receptor sACN de loopback en pruebas.

#### VS-06.6 — Validación física

- **Prioridad:** alta. **Estado:** Parcial (protocolo completo en `docs/operations/hardware_validation.md`; sección de audio ejecutable con la salida integrada; MIDI y sACN bloqueados por hardware).
- **Descripción:** el backend null y el loopback UDP prueban lógica, no hardware. Plan de pruebas físicas: dispositivos de audio reales (varios sample rates y tamaños de buffer), desconexión/reconexión de dispositivo durante reproducción, sesiones prolongadas (>1 h), receptor sACN compatible (bridge sACN→DMX o software tipo sACNView), controladores MIDI reales (enumeración, CC, notas, desconexión).
- **Justificación:** ninguna prueba automatizada demuestra latencia, calidad percibida ni interoperabilidad.
- **Dependencias:** VS-06.1, VS-06.2 (validar sobre la ruta de audio corregida, no sobre la actual); hardware disponible.
- **Criterios de aceptación:** protocolo de prueba documentado (dispositivo, backend, sample rate, buffer, duración, resultado reproducible); registro de resultados en `docs/` o en la ficha del slice. **No marcar como completada sin evidencia reproducible.**
- **Evidencia:** plantilla de resultados completada por cada prueba física ejecutada.

### Fase 07 — Usabilidad y estructura de interfaz

#### VS-07.1 — Corregir codificación UTF-8

- **Prioridad:** alta. **Estado:** Implementado (`/utf-8` global + `FromUTF8`/`wxConvUTF8` en todo el código extraído; validación visual manual del operador pendiente en Windows/Linux).
- **Descripción:** la captura de v0.8.0 muestra `AÃ±adir pista`, `Marcar cue aquÃ­`, `Descontrol â€“ 02:53`. Mecanismos verificados por inspección:
  1. **Literales estrechos**: los botones/diálogos usan literales `char*` UTF-8 en el fuente, pero **ningún CMakeLists define `/utf-8`** (MSVC asume codepage del sistema, 1252) y `wxString(const char*)` decodifica con el locale ANSI → mojibake en toda la UI estática. En la misma UI los datos (nombres de dispositivo, títulos de biblioteca) sí usan `wxString::FromUTF8` explícito y se muestran bien.
  2. **Nombres de pista**: `name.ToStdString()` (conversión dependiente del locale) al cargar → `wxString::FromUTF8(view.track_name)` al mostrar (§PollPlaybackStatus): doble conversión incompatible que corrompe "–", tildes, etc.
  3. La persistencia SQLite guarda UTF-8 correcto (`stem_as_title` usa `u8string`); el daño es de conversión en memoria/UI, no de BD.
- **Justificación:** texto ilegible en Windows; riesgo equivalente en Linux según locale.
- **Archivos:** `apps/desktop/CMakeLists.txt` (y módulos si aplica) para `/utf-8`; `apps/desktop/src/main.cpp` (construcción de `wxString`); `core/application`/`deck_engine` si el nombre de pista cambia a UTF-8 explícito; `tests/unit` no aplica (UI), validar manualmente.
- **Dependencias:** VS-06.0.
- **Criterios de aceptación:** tildes, eñes, «–» y Unicode general correctos en botones, diálogos, lista de biblioteca, etiquetas de estado y nombres de pista; los nombres se conservan en SQLite; la búsqueda funciona con texto acentuado; validado en Windows y Linux; **sin reemplazo manual de caracteres**.
- **Pruebas:** manual en Windows con nombre de archivo con «ñ», tildes y «–»; verificar búsqueda; comprobar en Linux (locale UTF-8) que nada se rompe.
- **Evidencia:** captura antes/después + nota en la ficha del slice; grep del repositorio que confirme que no queda construcción de `wxString` desde `char*` sin conversión explícita.

#### VS-07.2 — Rediseño de la superficie DJ

- **Prioridad:** alta. **Estado:** Implementado (layout A|Mixer|B, paridad auditada, CLIP del master; validación visual manual pendiente).
- **Descripción:** la UI concentra todos los controles en filas horizontales con un solo selector de deck A/B. Rediseñar en decks visuales independientes (A y B con identidad y estado propios) + mixer central (fader A, fader B, crossfader, EQ, master, cue/PFL, medidores) + biblioteca con acción "cargar en A"/"cargar en B". Mostrar por deck: pista, estado, tiempo transcurrido/restante, BPM, posición, cues, loops, waveform, transporte.
- **Justificación:** operar DJ requiere ver ambos decks a la vez; el estado compartido actual es fuente de errores en vivo.
- **Archivos:** `apps/desktop/src/main.cpp` y los paneles resultantes de VS-07.5; `core/application/playback_service.*` (ya expone `snapshot(deck_index)` por deck; no requiere cambios de motor salvo telemetría faltante).
- **Dependencias:** VS-07.1 (texto correcto), VS-07.5 (paneles separados para no crecer el monolito).
- **Criterios de aceptación:** ambos decks visibles simultáneamente con su estado; mixer separado visualmente; la biblioteca permite cargar directamente en A o B; ninguna funcionalidad existente se pierde (checklist de paridad: dispositivo, biblioteca, búsqueda, playlists, cues, loops, BPM, MIDI import/export, limitador, modo evento).
- **Pruebas:** manuales de interacción + checklist de paridad; automatizables los modelos si se extraen (VS-08.2).
- **Evidencia:** capturas antes/después; checklist de paridad completado.

#### VS-07.3 — Waveform visible y sincronizada

- **Prioridad:** alta. **Estado:** Implementado (visible por deck con altura mínima, playhead sincronizado a 50 ms, worker persistente + cola de 1 sin congelar UI; validación manual pendiente).
- **Descripción / hallazgos verificados:**
  - `WaveformPanel` se añade con **proporción 0** y **sin `SetMinSize`/altura mínima** → el sizer le da altura casi nula (no es un problema de repintado: el panel dibuja, pero no hay región visible).
  - El panel **no recibe la posición de reproducción** (solo `buckets`): no hay playhead.
  - Reasignar `waveform_thread_ = std::jthread(...)` con un análisis en curso **bloquea la UI** (el destructor hace join) al cambiar de pista rápidamente.
- **Justificación:** la waveform es información crítica de DJ y hoy es prácticamente invisible y estática.
- **Archivos:** `apps/desktop/src/main.cpp` (`WaveformPanel`, `EnsureWaveform`, sizer), `core/application` (posición por deck ya disponible en `snapshot`).
- **Dependencias:** VS-07.2 (colocación) puede integrarse en el rediseño; el fix de altura/posición es independiente y puede hacerse antes.
- **Criterios de aceptación:** la waveform es visible con pista cargada; altura mínima razonable y comportamiento correcto al redimensionar; refleja la posición de reproducción (playhead) del deck seleccionado y se actualiza al cambiar de deck; sin repintados excesivos (ya usa `wxBufferedPaintDC`); el cambio rápido de pista no congela la UI (corte/join controlado o worker reutilizable).
- **Pruebas:** manual (resize, cambio de deck, cambio rápido de pista); posible prueba de modelo si se separa el cálculo de coordenadas (VS-08.2).
- **Evidencia:** captura con playhead + prueba de resize documentada.

#### VS-07.4 — Estado individual por deck

- **Prioridad:** alta. **Estado:** Implementado (estado completo por deck sin selector; picos por deck requieren telemetría nueva del mixer — excluido de la fase).
- **Descripción:** hoy una única etiqueta `status_` muestra el estado **solo del deck seleccionado** (sondeo cada 50 ms). Cada deck debe mostrar de forma permanente: nombre de pista, duración, tiempo transcurrido/restante, BPM, estado, posición, cue, loop e indicadores de nivel/clipping. `PlaybackService::snapshot(deck_index)` ya expone la mayor parte; falta exponer BPM del deck cargado y estado de cue/loop por deck en la vista.
- **Justificación:** operar sin ver el deck no seleccionado es inviable en directo.
- **Archivos:** `apps/desktop/src/main.cpp` (o `DeckPanel` de VS-07.5), `core/application/playback_service.hpp` (extensión de `PlaybackView` si falta dato).
- **Dependencias:** VS-07.2 (misma entrega visual), VS-07.5.
- **Criterios de aceptación:** los datos mínimos listados son visibles por deck sin seleccionarlo; los indicadores no sustituyen al selector (el selector puede seguir existiendo para EQ/cue de edición).
- **Pruebas:** manual por sondeo (cambiar estado de un deck y observar el otro).
- **Evidencia:** captura; verificación de que la etiqueta compartida ya no es la única fuente de estado.

#### VS-07.5 — Modularización de `main.cpp`

- **Prioridad:** alta. **Estado:** Implementado (`main.cpp` 1520→123 líneas; `MainFrame` + 7 componentes en `apps/desktop/src/` bajo `ohs::ui`; paridad verificada).
- **Descripción:** `apps/desktop/src/main.cpp` tiene **51.271 bytes** con toda la UI, hilos de trabajo, biblioteca, playlists, BPM, MIDI, configuración y modo evento en una única clase `Frame`. Extraer componentes: `MainFrame`, `DeckPanel`, `MixerPanel`, `LibraryPanel`, `PlaylistPanel`, `WaveformPanel` (ya existe), `MidiPanel`, `LightingPanel` (VS-09.1), `EventPanel` (VS-09.2), `SettingsPanel` (nombres propuestos, no obligatorios). La lógica de negocio queda fuera de los paneles; los paneles se comunican por servicios/modelos/eventos, sin acoplamientos.
- **Justificación:** mantenibilidad y testabilidad; prerrequisito del rediseño (VS-07.2) y de la UI moderna (Fase 08).
- **Archivos:** `apps/desktop/src/main.cpp` → nuevos `.hpp/.cpp` en `apps/desktop/`; `apps/desktop/CMakeLists.txt`.
- **Dependencias:** VS-06.0; hacer de forma incremental (cada extracción compila y no cambia comportamiento).
- **Criterios de aceptación:** `main.cpp` reduce su tamaño a la composición de la app (goal orientativo < 10 KB); ninguna regla de dominio en paneles; comportamiento idéntico tras cada extracción (checklist de paridad).
- **Pruebas:** paridad manual tras cada extracción; los modelos extraídos (si los hay) con pruebas unitarias.
- **Evidencia:** lista de archivos nuevos; tamaño final; checklist.

### Fase 08 — Sistema visual y controles personalizados

Decisión: **mantener wxWidgets** (no migrar a Qt/JUCE/ImGui) y modernizar con arquitectura híbrida: controles nativos para formularios/diálogos, controles personalizados dibujados con `wxGraphicsContext` para la superficie DJ, lógica de interacción separada del render, tema centralizado.

#### VS-08.1 — Sistema visual y temas

- **Prioridad:** alta. **Estado:** Implementado (tema oscuro DJ: paleta ámbar/azul-A/naranja-B, variantes derivadas, espaciado, DIP; validación visual del operador pendiente).
- **Descripción:** definir paleta, tipografía, escala de espaciado, radios, sombras, estados interactivos, iconografía, tamaños mínimos, contraste y escalado DPI en un único módulo de tema (`apps/desktop/ui/theme.*`). Referencias de diseño: claridad de decks de VirtualDJ y organización de Ableton Live, sin copiar recursos ni identidad.
- **Dependencias:** VS-07.5. **Criterios:** el tema es la única fuente de colores/métricas; los controles nuevos lo consumen; contraste y DPI evaluados. **Evidencia:** módulo de tema + capturas.
- **Pruebas:** revisión visual en Windows y Linux; contraste verificado.

#### VS-08.2 — Infraestructura de controles personalizados

- **Prioridad:** alta. **Estado:** Implementado (`ThemedControl` con modelo/estado/render/entrada separados + `ThemedButton`, `ThemedSlider`, `Crossfader`, `LevelMeter`, `TransportButton`; `JogWheel` no confirmado — excluido; 10 pruebas de lógica pura).
- **Descripción:** base reutilizable (clase base o patrón común) para: `ThemedButton`, `ThemedSlider`, `RotaryKnob`, `LevelMeter`, `Crossfader`, `DeckStatus`, `WaveformControl`, `TransportControl` (y `JogWheel` solo si su utilidad se confirma). Cada control separa: modelo/valor, estado interactivo, render, entrada, eventos y accesibilidad. Render con `wxGraphicsContext`; sin lógica de negocio en `OnPaint`.
- **Dependencias:** VS-08.1. **No implementar todos en una sola iteración** (seguir el orden de VS-08.5).
- **Criterios:** los controles se pueden instanciar y probar fuera de la app (para tests de interacción); cada control documenta su contrato (valor, rango, eventos).
- **Pruebas:** por control: cambios de valor por ratón/teclado, límites, disabled/hover/pressed.
- **Evidencia:** fichas por control + pruebas.

#### VS-08.3 — Interacción y accesibilidad

- **Prioridad:** alta. **Estado:** Implementado en base y controles (ratón/captura, teclado, foco, estados, DIP, label accesible; `wxUSE_ACCESSIBILITY=1` verificado en el build MSVC). Verificación operativa Tab/arrows en GTK pendiente (CI no prueba interacción).
- **Descripción:** mouse down/up/move, captura y liberación, teclado, foco, navegación, estados disabled/hover/pressed, límites, eventos de cambio, escalado DPI, accesibilidad (aceleradores, `wxAccessible` cuando aplique).
- **Dependencias:** VS-08.2. **Criterios:** un control dibujado no está terminado si solo se ve bien: operable por teclado y con feedback. **Pruebas:** interacción por control (manual + automatizada donde sea viable). **Evidencia:** checklist por control.

#### VS-08.4 — Renderizado y rendimiento

- **Prioridad:** alta. **Estado:** Revisión estática completada (doble buffer, render barato, repintado condicionado al cambio, paths agregados en waveform); medición en runtime pendiente del operador (validado visualmente fluidez de medidores/waveform en 1280×720).
- **Descripción:** evaluar `wxAutoBufferedPaintDC` vs `wxBufferedPaintDC`, coste de crear `wxGraphicsContext` por frame, repintados parciales (`RefreshRect`), caché de recursos (pinceles, paths), evitar cálculos costosos en `OnPaint`, DIP y renderizadores por plataforma (GDI+/Direct2D en Windows, GTK en Linux). Medir con cronómetro de repintado antes de optimizar.
- **Dependencias:** VS-08.2. **Criterios:** repintado fluido con medidores a 50 ms y waveform en movimiento; sin bloquear el callback de audio (nada de UI toca el motor salvo atómicos). **Evidencia:** mediciones registradas.

#### VS-08.5 — Migración visual incremental

- **Prioridad:** alta. **Estado:** Implementado (tema oscuro en toda la ventana, pestañas en zona inferior, transporte con glifos, waveform con acento por deck, botones migrados a ThemedButton; 184/184 local + CI verde; validación visual con capturas en 1280×720).
- **Descripción:** migrar en este orden conservando funcionalidad y con pruebas de interacción por etapa: 1) tema y contenedores, 2) botones principales, 3) sliders de volumen/faders, 4) crossfader, 5) EQ, 6) medidores, 7) waveform, 8) controles de deck, 9) biblioteca, 10) paneles secundarios. Sin reescritura única.
- **Dependencias:** VS-08.1, VS-08.2, VS-07.5. **Criterios:** cada etapa es un slice con paridad funcional y revisión visual. **Evidencia:** una ficha por etapa.

#### VS-08.6 — Evaluar wxWidgets 3.3.4

- **Prioridad:** media. **Estado:** Implementado (`docs/architecture/wxwidgets-3.3-evaluation.md` + ADR-014; APIs gráficas necesarias verificadas también en 3.2.x — la decisión no depende de APIs exclusivas de 3.3; Wayland no verificado, declarado).
- **Descripción:** wxWidgets 3.3.x es rama de desarrollo (no estable 3.2.x): API/ABI no garantizada entre releases de la rama. Documentar en `legal/DEPENDENCY_LICENSES.md`/ADR: versión exacta ya registrada; motivo para mantenerla (necesidades de 3.3: verificar si algún API usado no existe en 3.2 antes de decidir); riesgos de actualización; comportamiento MSVC/GCC; diferencias de renderizado; Wayland vs X11 vs Windows. Estrategia: mantener el tag fijado; evaluar cada nueva release 3.3.x antes de subir; no bajar a 3.2 automáticamente — comparar primero.
- **Dependencias:** ninguna. **Criterios:** documento con la evaluación y política de actualización. **Evidencia:** ADR o sección legal.

### Fase 09 — Integración de iluminación y eventos en la UI

#### VS-09.1 — Panel de iluminación

- **Prioridad:** media-alta. **Estado:** Pendiente.
- **Descripción:** panel definitivo (reemplaza el provisional de VS-06.5) para: enumerar/configurar fixtures (universo, dirección, canales), crear/aplicar escenas, crear/ejecutar/detener secuencias, sincronización por BPM, estado de transmisión sACN. El transporte UDP nunca vive en la capa gráfica: el panel solo habla con la fachada de aplicación.
- **Archivos:** `apps/desktop` (panel nuevo), `core/application` (fachada), `modules/lighting_engine`.
- **Dependencias:** VS-06.5 (fachada y enlazado), VS-07.5, VS-09.3 (para la pestaña de sincronización).
- **Criterios:** todas las operaciones listadas operables desde la UI; errores de red visibles; sin mezclar socket con UI.
- **Pruebas:** interacción manual + receptor loopback; unitarias de la fachada.
- **Evidencia:** capturas + pruebas.

#### VS-09.2 — Panel de eventos

- **Prioridad:** media. **Estado:** Pendiente.
- **Descripción:** integrar `event_manager` (hoy headless, verificado sin referencias en `main.cpp`): crear/seleccionar perfil de evento, inventario de equipo (rellenable desde los engines), checklist marcable, registro de actividad, y conectar el "modo evento simplificado" actual (ocultar controles, VS-05.4) con el perfil, sin ocultar estados críticos.
- **Archivos:** `apps/desktop`, `core/application`, `modules/event_manager`.
- **Dependencias:** VS-07.5; VS-06.5 para rellenar el inventario desde los engines.
- **Criterios:** perfil de evento persiste y se recarga; checklist completo validado (`checklist_complete`); el modo simplificado no oculta errores de dispositivo ni estados de reproducción.
- **Pruebas:** unitarias existentes de `event_manager` + interacción manual.
- **Evidencia:** capturas + ficha.

#### VS-09.3 — Arquitectura de eventos entre audio e iluminación

- **Prioridad:** media-alta. **Estado:** Pendiente.
- **Descripción:** definir el bus de aplicación (productor: motor de audio/servicio; consumidor: iluminación) con eventos de alto nivel: BPM, posición de beat, play/pause/stop (y nivel si hace falta). Implementación sugerida: publicador en el hilo de UI/telemetría (los datos ya son atómicos y se sondean cada 50 ms), nunca en el callback de audio. Documentar garantías temporales, pérdida y retraso de eventos.
- **Archivos:** `core/application` (bus/fachada), `modules/audio_engine` (telemetría existente), `modules/lighting_engine` (`BeatSync` como consumidor), `docs/architecture/event-flow.md` (VS-11.1).
- **Dependencias:** VS-06.4 (BeatSync robusto); VS-06.5.
- **Criterios:** la iluminación consume eventos sin invocar operaciones bloqueantes en el callback de audio (verificable por inspección + pruebas); pausa/stop detienen los beats; el bus no pierde el estado de "reproduciendo" tras una ráfaga.
- **Pruebas:** deterministas con posición simulada; integración con BeatSync real.
- **Evidencia:** documento de flujo de eventos + pruebas.

### Fase 10 — Calidad y pruebas

#### VS-10.1 — Fortalecer pruebas de audio

- **Prioridad:** alta (tras P0/P1). **Estado:** Parcial (existe cobertura base; ver `tests/unit/audio_engine_test.cpp`, `playback_service_test.cpp`, `limiter_test.cpp`, `mixer_test.cpp` y `tests/soak`).
- **Descripción:** añadir: tamaños variables de callback (incluido > 8192, con VS-06.2), cargas y cambios rápidos de pista durante reproducción (con VS-06.1), pausa/reanudación/stop, buffers vacíos, clipping, reproducción prolongada y desconexión/recuperación automatizada (backend null).
- **Dependencias:** VS-06.0; co-diseño con VS-06.1/06.2.
- **Criterios/Evidencia:** pruebas nuevas en verde; cobertura de casos listados registrada en la ficha.

#### VS-10.2 — Fortalecer pruebas MIDI

- **Prioridad:** alta. **Estado:** Parcial (enumeración, parser, mapping, JSON probados).
- **Descripción:** añadir: mensajes incompletos/inválidos (ya parcial), cambio de mapping en caliente, import/export inválidos, concurrencia callback↔aplicación, y **vida del handler**: verificado que `stop_capture()` no se llama nunca en `main.cpp`; el handler captura `this` del `Frame`, que muere antes que `MidiEngine` (miembro de `App`) → riesgo de use-after-free al cerrar con mensajes MIDI en vuelo. Corregir el ciclo de vida (p. ej., `stop_capture` en el destructor/cierre del Frame o `wxWindow DestroyEvent`) y probarlo.
- **Dependencias:** VS-06.0, VS-07.5.
- **Criterios:** sin manipulación de wxWidgets desde el callback MIDI (despacho seguro ya en uso: `CallAfter`); el cierre de la app con captura activa no produce acceso a memoria muerta.
- **Evidencia:** prueba de ciclo de vida o verificación con sanitizadores.

#### VS-10.3 — Fortalecer pruebas de iluminación

- **Prioridad:** alta. **Estado:** Parcial (fixtures, escenas, sACN estructural + loopback, secuencias, BeatSync, perfiles).
- **Descripción:** añadir: errores UDP (envío a host inalcanzable), cambios de secuencia en caliente, detención ante fallo de repositorio a mitad, validación sACN contra un parser de referencia si se dispone, e importación transaccional (con VS-06.3).
- **Dependencias:** VS-06.3, VS-06.4.
- **Evidencia:** pruebas en verde + ficha.

#### VS-10.4 — Pruebas de interfaz

- **Prioridad:** alta. **Estado:** Pendiente (no existe ninguna prueba de UI).
- **Descripción:** definir estrategia viable para wxWidgets: pruebas de modelos/lógica extraída (VS-07.5/08.2) con GoogleTest, y pruebas de interacción manuales scripted (checklist) para teclado, redimensionado, DPI, Unicode, cambios de deck y estados de reproducción. Evaluar herramientas de automatización de UI solo si el coste lo justifica.
- **Dependencias:** VS-07.5, VS-08.2.
- **Evidencia:** suite de modelos + checklist ejecutado y registrado por versión.

#### VS-10.5 — CI multiplataforma

- **Prioridad:** alta. **Estado:** Parcial (2 jobs Release; roja actualmente).
- **Descripción:** sobre VS-06.0 (restaurar verde), planificar: job Debug con sanitizers (ASan/UBSan en Linux; ASan en MSVC si viable), verificación de formato (requiere adoptar clang-format, VS-11.1), clang-tidy donde corresponda, auditoría de licencias (check de que `legal/DEPENDENCY_LICENSES.md` cubre las versiones de FetchContent), y caché de dependencias (ccache) para acortar builds (~17 min hoy).
- **Dependencias:** VS-06.0.
- **Criterios:** pipeline con los jobs añadidos y verdes de forma sostenida; **no declarar el pipeline satisfactorio sin revisar la ejecución real** (evidencia de runs).
- **Evidencia:** enlaces a runs verdes.

#### VS-10.6 — Pruebas soak y separación de validaciones

- **Prioridad:** media. **Estado:** Implementado parcialmente (soak automatizado de ~60 s con backend null, registrado en CTest con timeout 600 s — commit `d4a93e6`).
- **Descripción:** separar y etiquetar explícitamente: soak automatizado (existe), pruebas de dispositivo real (VS-06.6), calidad de audio percibida, transmisión de iluminación con receptor (VS-06.6), y operación completa de evento (VS-09.2 + VS-06.6). El soak automatizado NO demuestra comportamiento físico: documentarlo así en la checklist de release.
- **Dependencias:** VS-06.6.
- **Evidencia:** sección en `docs/operations/release_checklist.md` que distinga las categorías y su estado.

### Fase 11 — Arquitectura y documentación

#### VS-11.1 — Documentación de arquitectura y saneamiento documental

- **Prioridad:** alta. **Estado:** Parcial (fichas de slice completas; falta arquitectura).
- **Descripción:** crear `docs/architecture/`: `architecture-baseline.md` (estado real según §5.2 de este plan), `component-diagram.md`, `audio-pipeline.md`, `threading-model.md` (modelo de concurrencia de VS-06.1), `ui-architecture.md` (tras VS-07.5), `lighting-architecture.md`, `event-flow.md` (con VS-09.3), `decisions/`. Además: **actualizar `AGENTS.md`** (hoy describe el repo como baseline vacío y está sin trackear), crear `.clang-format`/`.clang-tidy`/`CONTRIBUTING.md` referenciados por el plan original, y **trackear en git `PROJECT_PLAN.md` y `AGENTS.md`**. Documentar límites de módulos, dependencias permitidas y contratos públicos.
- **Dependencias:** VS-06.1 (para documentar el modelo real de buffers, no el planeado).
- **Criterios:** documentos presentes y coherentes con el código; AGENTS.md refleja el estado real; grep sin referencias a archivos inexistentes.
- **Evidencia:** documentos + commit que añade los archivos al índice.

#### VS-11.2 — ADR

- **Prioridad:** media. **Estado:** Parcial (solo ADR-013 existe como archivo).
- **Descripción:** el plan original reservó ADR-001..012 (monolito modular, C++23, wxWidgets, miniaudio, DSP propio, SQLite, RtMidi, CMake, GoogleTest, GitHub Actions, licencias, iluminación desacoplada) pero **nunca se crearon los archivos**. Escribirlos con el contexto real de las fases implementadas, respetando la numeración (no renumerar ADR-013; los nuevos parten de **ADR-014**). Añadir los ADR de decisiones nuevas cuando ocurran: modelo de concurrencia de buffers (VS-06.1), sistema de controles gráficos (Fase 08), bus de eventos (VS-09.3).
- **Dependencias:** ninguna. **Criterios:** cada ADR con contexto, decisión, alternativas, consecuencias, estado y fecha; sin números duplicados.
- **Evidencia:** archivos en `docs/architecture/adr/`.

#### VS-11.3 — Reducir acoplamiento entre audio y mixer

- **Prioridad:** media-alta. **Estado:** Confirmado el ciclo (Pendiente).
- **Descripción:** verificado en CMake: `mixer_engine` enlaza `audio_engine` (PUBLIC, por `playback_core.hpp`) y `audio_engine` enlaza `mixer_engine` (PRIVATE) → **ciclo real entre bibliotecas estáticas** (funciona porque el linker repite estáticas, pero viola §3.1 y complica pruebas independientes). Evaluar extraer los contratos compartidos (`PlaybackState`, `PlaybackSlot`, `ChannelRender`, `ChannelProcessor`) a un módulo/biblioteca base (p. ej. `audio_contracts` o dentro de `core`), o invertir la dependencia. CMake debe reflejar la arquitectura real.
- **Archivos:** `modules/{audio_engine,mixer_engine,deck_engine}/CMakeLists.txt`, headers de `playback_core.hpp`, includes de `mixer.hpp`.
- **Dependencias:** VS-06.0; hacer antes de VS-09.1 (que añade más enlaces al ejecutable).
- **Criterios:** sin ciclos entre targets; dependencias con dirección explícita; módulos compilables y testeables independientemente.
- **Pruebas:** build completo + suite en verde tras el cambio.
- **Evidencia:** grafo de dependencias CMake documentado (p. ej., en `component-diagram.md`).

#### VS-11.4 — Punto de composición de la aplicación

- **Prioridad:** media. **Estado:** Pendiente (complementa VS-07.5, sin duplicarlo).
- **Descripción:** hoy `App::OnInit` construye motor, config, biblioteca, MIDI, mapping y Frame inline. Definir un punto de composición único (composición de servicios + inyección a `MainFrame`/paneles) como responsabilidad explícita, sin trasladar lógica de negocio a los paneles. Delimitar con VS-07.5: VS-07.5 extrae paneles; VS-11.4 define quién construye y conecta qué.
- **Dependencias:** VS-07.5 (orden natural: primero paneles, luego composición; o conjunto si se planifica una extracción conjunta).
- **Criterios:** `App::OnInit` delega en el compositor; los servicios se crean una vez y se inyectan; sin singletons ocultos.
- **Evidencia:** ficha del slice + diff.

### 12.1. Versionado

| Versión | Capacidad | Estado |
|---|---|---|
| 0.1.0 | Fundación y reproducción WAV | Alcanzada |
| 0.2.0 | Dos decks | Alcanzada |
| 0.3.0 | Mixer y EQ | Alcanzada |
| 0.4.0 | Biblioteca | Alcanzada |
| 0.5.0 | MIDI | Alcanzada |
| 0.6.0 | Efectos y sincronización | (integrada en Fases 02/04) |
| 0.7.0 | Iluminación | Alcanzada como módulo headless |
| 0.8.0 | Gestión de eventos + ZIP | Alcanzada (modo evento parcial) |
| 0.9.0 | Estabilización: Fases 06–07 (motor robusto + UI usable) | Planificada |
| 1.0.0 | Validación con hardware, UI moderna, distribución | Planificada (Fases 08–11) |

---

## 13. Contrato de trabajo para cada vertical slice

Cada slice debe tener una ficha en `docs/development/slices/` antes de implementarse:

```markdown
# VS-XX.N — Nombre del slice

## Objetivo
¿Qué capacidad observable entrega?

## Contexto
¿Qué slice previo necesita y qué problema resuelve?

## Alcance
- Incluido:
- Excluido:

## Flujo de usuario / sistema
1.
2.
3.

## Contratos afectados
- Interfaces:
- Comandos:
- Eventos:
- Modelos:

## Restricciones
- Tiempo real:
- Concurrencia:
- Persistencia:
- Portabilidad:
- Licencias:

## Pruebas
- Unitarias:
- Integración:
- Audio/hardware:
- Manuales:

## Criterios de aceptación
- [ ] Resultado observable.
- [ ] Errores tratados.
- [ ] Pruebas automatizadas.
- [ ] Documentación actualizada.
- [ ] CI verde.

## Riesgos y decisiones pendientes
-
```

### 13.1. Definition of Done

Un slice no está terminado solo porque "compila":

- [ ] Alcance y criterios de aceptación satisfechos.
- [ ] Código integrado en la arquitectura existente.
- [ ] Sin dependencias circulares ni violaciones de capas.
- [ ] Pruebas pertinentes añadidas y ejecutadas.
- [ ] Errores y estados límite tratados.
- [ ] No se bloquea el callback de audio.
- [ ] Windows/Linux validados según el alcance del slice.
- [ ] Formato y análisis estático ejecutados (cuando existan, VS-11.1).
- [ ] Licencias de dependencias nuevas revisadas.
- [ ] Documentación y ADR actualizados.
- [ ] CI verde o limitaciones explicadas con evidencia.

---

## 14. Estrategia de pruebas

### 14.1. Tipos de pruebas

1. **Unitarias:** dominio, estados, mappings, mixer, DSP y validaciones (25 TUs en `tests/unit`).
2. **Integración:** adaptadores, persistencia, audio backend y casos de uso.
3. **Audio:** señales conocidas, ganancia, clipping, continuidad y ruteo.
4. **Sistema:** aplicación completa, dispositivos y ciclo de vida.
5. **Portabilidad:** Windows/MSVC y Linux/GCC (CI).
6. **Estabilidad:** soak (60 s, backend null) y pruebas prolongadas reales (VS-06.6).

### 14.2. Parámetros de validación

Buffer sizes: 128, 256, 512, 8192 y **> 8192 frames** (VS-06.2). Sample rates: 44.1 kHz y 48 kHz (el motor abre a 48 kHz). Salida estéreo. WAV/MP3. Registrar configuración, dispositivo, backend, duración y resultados.

### 14.3. Casos críticos

Archivo inexistente/corrupto; dispositivo ausente; desconexión durante reproducción; cambio de dispositivo; underrun; sample rate no soportado; cierre durante reproducción; comandos simultáneos; archivo largo o con canales inesperados; volumen extremo; clipping y discontinuidades; **cambio rápido de pista** (VS-06.1); **bloque mayor que 8192** (VS-06.2).

### 14.4. Métricas

Underruns/xruns, tiempo de callback, latencia reportada, CPU, memoria, errores de dispositivo, duración de sesiones. No prometer "latencia profesional" sin medición reproducible.

---

## 15. CI/CD y toolchains

### 15.1. Matriz actual (verificada)

| Sistema | Compilador | Configuración | Estado |
|---|---|---|---|
| Windows (`windows-latest`) | MSVC (ilammy/msvc-dev-cmd) | `windows-msvc-release`: configure/build/ctest | Verde |
| Linux (`ubuntu-latest`) | GCC 14 + Ninja + GTK3 | `linux-gcc-release`: configure/build/ctest | **Roja** (VS-06.0) |

Pendiente (VS-10.5): Debug + sanitizers, formato, análisis estático, auditoría de licencias, caché.

### 15.2. Pipeline

Checkout → instalar toolchain/dependencias → configurar (presets) → build → ctest (unit + soak) → (planificado: sanitizers, formato, tidy, licencias) → artefactos cuando corresponda. Las pruebas que requieren hardware físico se identifican como tales y no se simulan como aprobadas.

---

## 16. Logging, errores y configuración

- Logger asíncrono central (`infrastructure/logging`, VS-05.5); nunca logging síncrono en el callback.
- Errores de infraestructura como `std::expected` hacia la aplicación; UI con mensajes accionables.
- Configuración en `wxFileConfig` (`audio/volume`, `audio/fader_*`, `audio/crossfader`, `audio/limiter`, `audio/eq_*`, `audio/output_device_id`); datos en el directorio de usuario (`library.db`, `midi_mapping.json`, `ohs-audio-manager.log`, `events/`).

---

## 17. Seguridad y robustez operacional

Tratar archivos y configuraciones como entradas no confiables: validar rutas y metadatos (verificado: anti path-traversal en `event_manager`, validación estricta en JSON de mappings y perfiles), manejar archivos malformados sin bloquear, validar índices y tamaños de buffers, controlar ciclos de vida de hilos (VS-10.2: handler MIDI), sin plugins externos ni comandos de shell desde datos.

---

## 18. Instrucciones operativas para agentes de código

### 18.1. Antes de editar

- Inspecciona el repositorio; no supongas un estado previo.
- Lee este plan (§12, §26) y la ficha del slice.
- Comprueba el estado de Git (ojo: `AGENTS.md` y `PROJECT_PLAN.md` pueden estar sin trackear) y no sobrescribas trabajo ajeno.

### 18.2. Durante la implementación

- Un slice por tarea salvo indicación explícita.
- No adelantar features de fases posteriores; sin abstracciones especulativas.
- Callback de audio libre de bloqueos y asignaciones; sin lógica de dominio en ventanas wxWidgets; MIDI nunca toca decks/mixer directamente; no guardar archivos musicales en SQLite.
- **Prioridad absoluta actual: VS-06.0 → VS-06.1 → VS-06.2.** No iniciar rediseños de UI antes de resolver los P0 de audio.

### 18.3. Al finalizar

Reportar: slice, archivos, decisiones, pruebas ejecutadas y resultado, pruebas no ejecutadas y motivo, riesgos, documentación/ADR actualizados, siguiente slice desbloqueado (sin implementarlo).

### 18.4. Prohibiciones explícitas

No afirmar pruebas que no se ejecutaron; no inventar resultados de rendimiento; no cambiar licencias/versiones sin registro; no incorporar dependencias sin auditoría; sin operaciones bloqueantes en el callback; no convertir el proyecto en microservicios; no crear módulos vacíos por anticipado.

---

## 19. Objetivo 0.1.0 (cumplido)

El slice inicial (ventana wx, dispositivos, WAV, transporte, volumen, estado, medidores, errores) está implementado y supera las pruebas unitarias (Fase 01). El flujo arquitectónico previsto `UI → Application → AudioEngine → backend → dispositivo` se mantiene.

---

## 20. ADR

| ADR | Decisión | Estado |
|---|---|---|
| ADR-001..012 | Reservados por el plan v1.0 (monolito modular, C++23, wxWidgets, miniaudio, DSP propio, SQLite, RtMidi, CMake, GoogleTest, GitHub Actions, licencias, iluminación desacoplada) | **Pendientes de escribir como archivos** (VS-11.2) |
| ADR-013 | sACN (E1.31) sobre UDP como primer protocolo de iluminación | Aceptado (único archivo existente) |
| ADR-014+ | Siguientes: modelo de concurrencia de buffers (VS-06.1), controles gráficos propios (Fase 08), bus de eventos audio→iluminación (VS-09.3) | Pendientes |

No renumerar ADR-013. Cada ADR incluye contexto, decisión, alternativas, consecuencias, estado y fecha.

---

## 21. Riesgos y mitigaciones

| Riesgo | Impacto | Mitigación |
|---|---|---|
| CI roja sostenida | Alto | VS-06.0 (bloqueante); prohibido cerrar slices con CI roja |
| Carrera en buffers de audio (VS-06.1) | Alto | Corrección con modelo de reclamación documentado + pruebas de estrés + TSan |
| Bloques > 8192 frames (VS-06.2) | Alto | Procesamiento por segmentos + pruebas de tamaño variable |
| Backends con comportamiento distinto | Alto | Abstracción miniaudio + CI por SO + VS-06.6 |
| Desconexión de dispositivos | Alto | Ya implementado (VS-01.9); validar en hardware (VS-06.6) |
| wxWidgets 3.3.x (rama de desarrollo) | Medio | Tag fijado + política de actualización (VS-08.6) |
| Licencias transitivas | Alto | Inventario actual + ScanCode antes de distribuir (VS-10.5) |
| Cue sin salidas físicas | Medio | Bus lógico documentado; hardware futuro |
| Scope creep | Alto | Un slice por entrega; exclusiones explícitas |
| UI monolítica (`main.cpp` 51 KB) | Medio | VS-07.5 incremental con paridad |
| Concurrencia incorrecta en nuevos hilos (MIDI handler, waveform, BPM) | Alto | Revisión de ciclos de vida (VS-10.2, VS-07.3/07.5) |

---

## 22. Glosario

- **Deck:** reproductor independiente dentro de la aplicación DJ.
- **Mixer:** componente que combina y controla señales de audio.
- **Master:** salida principal. **Cue:** bus de preescucha (lógico hasta tener salidas físicas).
- **DSP:** procesamiento digital de señales.
- **Callback de audio:** función invocada por el backend para suministrar bloques de audio.
- **Underrun/xrun:** incapacidad de entregar/procesar audio a tiempo.
- **Fixture:** dispositivo de iluminación con personalidad y canales definidos.
- **sACN (E1.31):** transporte de datos DMX sobre UDP.
- **Vertical slice:** incremento integrado que entrega una capacidad observable de extremo a extremo.
- **ADR:** Architecture Decision Record.

---

## 23. Referencias oficiales del stack

Verificar siempre la versión y licencia de la release concreta incorporada (registradas en `legal/DEPENDENCY_LICENSES.md`):

- wxWidgets: https://github.com/wxWidgets/wxWidgets
- miniaudio: https://github.com/mackron/miniaudio
- RtMidi: https://github.com/thestk/rtmidi
- SQLite: https://www.sqlite.org/
- nlohmann/json: https://github.com/nlohmann/json
- CMake: https://cmake.org/ · GoogleTest: https://github.com/google/googletest
- ScanCode Toolkit: https://github.com/aboutcode-org/scancode-toolkit
- GCC: https://gcc.gnu.org/ · Microsoft C++: https://learn.microsoft.com/cpp/

---

## 24. Estado y siguiente paso

**Estado:** Fases 00–08 completas y verificadas (CI verde en ambos jobs). **Fase 08 completa y validada localmente y en CI** (build MSVC + 184/184; CI verde run `49250205004`): tema oscuro DJ, base de controles personalizados con eventos wx estándar, mixer y deck migrados por etapas, evaluación de wxWidgets y ADR-014. La validación visual confirmó tema coherente en toda la ventana, layout sin huecos en 1280×720, transporte funcional y pestañas funcionales.

**Siguiente trabajo recomendado, en orden estricto:**

1. **Fase 09** — Integración de iluminación y eventos en la UI (VS-09.1 panel definitivo, VS-09.2 panel de eventos, VS-09.3 bus de eventos audio→iluminación).
2. **Ejecutar la sección de audio de `hardware_validation.md`** con la salida integrada (VS-06.6 parcial).
3. Continuar por prioridad según §25 (P4 → Fases 10–11).

No implementar los rediseños de interfaz (Fases 07–08) sin la CI validada, ni declarar el producto listo para eventos reales sin VS-06.6.

El criterio rector del proyecto sigue siendo:

> Construir una capacidad funcional, integrada, probada y documentada por vez. La arquitectura debe facilitar el siguiente slice, no convertirse en un proyecto paralelo.

---

## 25. Priorización por riesgo (resumen)

| Nivel | Tareas |
|---|---|
| **P0 — Bloqueantes de confiabilidad** | VS-06.0 (CI), VS-06.1 (buffers), VS-06.2 (callback), gestión de concurrencia (parte de VS-06.1/06.4) |
| **P1 — Integridad y operación** | VS-06.3, VS-06.4, VS-06.5 (+VS-09.1 provisional), VS-06.6 (cuando haya hardware) |
| **P2 — Interfaz y experiencia DJ** | VS-07.1, VS-07.5, VS-07.3, VS-07.4, VS-07.2 |
| **P3 — Interfaz moderna** | VS-08.1, VS-08.2, VS-08.3, VS-08.4, VS-08.5, VS-08.6 |
| **P4 — Integración audiovisual completa** | VS-09.1 (definitivo), VS-09.2, VS-09.3, VS-06.6 (cierre), VS-10.x, VS-11.x |

**Dependencias duras:** el modo de operación DJ no se considera fiable hasta cerrar VS-06.1/06.2; la integración de iluminación no se cierra sin el bus de eventos (VS-09.3) validado; el rediseño de controles no se cierra sin pruebas de interacción, DPI y accesibilidad (VS-08.3); nada se declara listo para eventos reales sin VS-06.6 con evidencia.

---

## 26. Auditoría del repositorio — estado verificado por hallazgo

Basada en la inspección del commit **`d4a93e6561072fd62385100db786439b41e00821`** (`main`, 2026-12-12, idéntico al último commit referenciado por la revisión previa), del árbol de trabajo (limpio salvo `AGENTS.md` y `PROJECT_PLAN.md` sin trackear) y de los runs de CI de GitHub Actions. Sin ejecución local de builds ni pruebas: **ningún resultado de compilación o test local está inventado; solo se registra lo observado.**

### 26.1. Hallazgos de la revisión previa

| Hallazgo | Veredicto | Evidencia |
|---|---|---|
| VS-06.1 carrera en `PlaybackState::prepare()` | **Confirmado** | `playback_core.cpp:7-13` (`assign` sobre buffer inactivo) + `mix_channel_into` (referencia leída durante todo el bloque); doble `prepare` en un bloque puede realojar el buffer en lectura |
| VS-06.2 limiter sobre salida no inicializada | **Confirmado** | `audio_engine.cpp:73-80`: `frames=min(frame_count,8192)` vs bucle del limiter sobre `frame_count` completo |
| VS-06.3 importación sin transacción | **Confirmado** | `profile.cpp:230-253`: inserciones sucesivas sin BEGIN/COMMIT; `repository.cpp` sin API de transacción |
| VS-06.4 robustez BeatSync/SequencePlayer | **Confirmado (parcial)** | `beat_sync.cpp:31-42,64-74`: NaN/inf → cast UB; callback `on_beat_` sin captura de excepciones; `sacn.cpp`: `sequence_` no atómico (latente) |
| VS-06.5 iluminación no integrada | **Confirmado** | `main.cpp` sin ninguna referencia a `lighting_engine`; `apps/desktop/CMakeLists.txt` no lo enlaza; ficha VS-04: "Sin UI" |
| VS-07.1 mojibake UTF-8 | **Confirmado con causa raíz** | Sin `/utf-8` en ningún CMakeLists; literales `char*` + `wxString(char*)` por locale; `ToStdString()` → `FromUTF8()` en nombres de pista; `FromUTF8` ya se usa bien para datos de BD/dispositivos |
| VS-07.3 waveform no visible | **Confirmado con causa raíz** | `main.cpp:199` proporción 0 sin `SetMinSize`; sin playhead; reasignación de `waveform_thread_` hace join en la UI |
| VS-07.4 estado por deck ausente | **Confirmado** | Una sola etiqueta `status_` para el deck seleccionado; `snapshot(deck_index)` existe por deck |
| VS-07.5 `main.cpp` monolítico | **Confirmado** | 51.271 bytes, clase `Frame` única; solo `WaveformPanel` extraído |
| VS-11.3 ciclo audio↔mixer | **Confirmado** | `mixer_engine` → `audio_engine` (PUBLIC) y `audio_engine` → `mixer_engine` (PRIVATE) en CMake |
| Commits 006d15f/0753f05/d5695e2/dd5db3f/d4a93e6 | **Confirmados** | Presentes en `git log`; el HEAD es `d4a93e6` |

### 26.2. Hallazgos nuevos de esta revisión

| Hallazgo | Estado | Evidencia |
|---|---|---|
| CI roja en `main` (Linux/GCC) | **Confirmado** | Runs `48998394175` (HEAD) y `48978337447` fallidos; error: `wav_loader.cpp:142: 'sqrt' is not a member of 'std'`; Windows/MSVC verde |
| `event_manager` sin integrar en UI | **Confirmado** | Sin referencias en `main.cpp`; "modo evento" actual solo oculta controles (`ApplyEventMode`) |
| Handler MIDI sin `stop_capture` | **Confirmado** | `main.cpp`: captura iniciada (`start_capture`) y nunca detenida; el `Frame` muere antes que `MidiEngine` → riesgo de use-after-free al cerrar |
| `bpm_thread_` reasignable con join en UI | **Confirmado** | Mismo patrón que `waveform_thread_` |
| ADR-001..012 no existen como archivos | **Confirmado** | `docs/architecture/adr/` contiene solo ADR-013 |
| `.clang-format`, `.clang-tidy`, `CONTRIBUTING.md` inexistentes | **Confirmado** | No están en el árbol |
| `nlohmann/json 3.12.0` ausente del plan v1.0 | **Corregido en este documento** | Añadido al stack (§4) |
| Estructura real ≠ plan v1.0 (§11) | **Corregido en este documento** | Sin `core/domain|common`, sin `infrastructure/{audio,midi,persistence,filesystem}`, sin `device_manager`/`profile_manager` como módulos |

### 26.3. No verificado (honestidad del plan)

- **Ejecución local de builds/tests:** no se ejecutó en esta revisión (el alcance es planificación). Todo lo anterior se basa en lectura de código, historial y CI remota.
- **Comportamiento con hardware real:** sin evidencia (VS-06.6 pendiente).
- **Calidad del sACN contra un bridge/receptor real:** probado solo con loopback UDP y estructura de paquete (la ficha VS-04.3 menciona validación con Wireshark, no reproducible aquí).
- **Green de CI histórico por commit:** solo se revisaron los últimos 3 runs; no se audita cuándo se introdujo exactamente el fallo de `<cmath>` (entre VS-02.8 —verde— y VS-03.9 —roja—).
- **Capturas de v0.8.0:** no re-ejecutadas; se toman como descripción del estado de la UI en ese momento, coherente con el código inspeccionado.

### 26.4. Contradicciones entre README, documentación y código
1. **README/AGENTS.md vs código:** `AGENTS.md` afirma que el repositorio está en baseline (sin código, sin CMake); el código implementa las Fases 00–05. `AGENTS.md` debe actualizarse (VS-11.1). README es correcto.
2. **Plan v1.0 vs código:** el plan declaraba "siguiente paso VS-00.1" mientras el código está en 0.8.0. Corregido en esta versión 2.0.
3. **Plan v1.0 §11 (estructura) vs real:** referencias a `CONTRIBUTING.md`, `.clang-format`, `.clang-tidy`, `core/domain`, capas de infraestructura y módulos que no existen. Corregido en §5.2/§11; pendiente crear los que aporten valor (VS-11.1) en vez de borrar la intención.
4. **Checklist de release vs CI:** `docs/operations/release_checklist.md` exige "CI verde" para etiquetar 0.8.0; la CI está roja hoy. La etiqueta 0.8.0 no debe considerarse validada mientras VS-06.0 no cierre.
5. **Fichas VS-04/VS-05:** honestas ("headless", "sin UI", "sin hardware"); no se detectó sobreenumeración de capacidades en la documentación de slices.

### 26.5. Ejecución de la Fase 06 (2026-12-12)

Implementada en tres frentes paralelos (motor de audio, iluminación, integración de UI) con integración y validación del orquestador:

- **VS-06.0:** `<cmath>` en `wav_loader.cpp` y `playback_core.cpp` (auditoría grep del módulo).
- **VS-06.1:** `PlaybackState` rediseñado como triple buffer con reclamación por CAS exclusivos; contrato documentado en el header; prueba de estrés de prepares concurrentes con render.
- **VS-06.2:** `render_buses_segmented` (plantilla pura) + callback por tramos; prueba con centinela NaN hasta 16384 frames.
- **VS-06.3:** guard RAII `LightingRepository::Transaction`; prueba de rollback con choque doble de nombres.
- **VS-06.4:** saneado de BPM no finito, fronteras de excepción en hilos, `sequence_` atómico, guard de doble arranque; 5 pruebas nuevas.
- **VS-06.5:** `LightingService` (target propio en `core/application`) + `LightingPanel` provisional en `apps/desktop`; 6 pruebas de fachada con receptor UDP de loopback.
- **VS-06.6:** protocolo completo en `docs/operations/hardware_validation.md` (audio ejecutable; MIDI/sACN bloqueados por hardware).

**Validación local (MSVC 2022, Release, backend null):** build completo en verde y **174/174 pruebas** (unitarias + soak 60 s). Correcciones de integración: `#include <wx/spinctrl.h>` (tipo incompleto en el panel), helper de test convertido a prvalue (tipos no copiables), calentamiento del test de BeatSync (latencia de arranque del hilo) y ruta de BD no abrible en el test de fachada.

**Pendiente de la fase:** ejecución de las pruebas físicas de audio por el operador, receptor sACN real. CI verde confirmada tras el push (run `49013733976`: Windows/MSVC 11m ✓, Linux/GCC 19m ✓). Detalle completo en `docs/development/slices/VS-06.0-VS-06.6.md`.

### 26.6. Ejecución de la Fase 07 (2026-12-13)

Dos olas con tres agentes paralelos en la segunda, integración y validación del orquestador:

- **VS-07.5:** `main.cpp` 1520→123 líneas; `MainFrame`, `DeckPanel` (A/B), `MixerPanel`,
  `LibraryPanel`, `PlaylistPanel`, `WaveformPanel`, `LightingPanel` bajo `ohs::ui` en
  `apps/desktop/src/`. Modo evento por referencias nombradas (elimina la fragilidad de índices
  posicionales). Paridad auditada contra el Frame antiguo.
- **VS-07.1:** `/utf-8` global (MSVC) + `wxString::FromUTF8(...)` para literales con no-ASCII +
  `ToStdString(wxConvUTF8)` para datos salientes + `PathFromLibrary` (rutas UTF-8 desde la BD).
- **VS-07.2:** layout clásico A|Mixer|B, mínimo 1280×720, carga directa a A/B, indicador CLIP del
  master (≥0.995, nivel crudo), `RefreshPlaylists()` conserva la selección.
- **VS-07.3:** playhead (`SetPlayhead`, repinta solo si cambia, nada cacheado) + worker persistente
  con cola de 1 (fin del congelamiento por reasignación de `jthread` en UI).
- **VS-07.4:** estado completo por deck (pista, estado, tiempos con restante, BPM sin carrera entre
  workers, cues y loops), consumo del playhead.
- **Corrección adelantada (bug de VS-10.2):** `wxEVT_CLOSE_WINDOW` → `stop_capture()`; eliminado el
  use-after-free del handler MIDI.

**Validación local:** build MSVC Release completo + **174/174 pruebas**. Correcciones de
integración: una comparación condicional ambigua (`deck_panel.cpp`, literal sin `FromUTF8`).
**CI verde confirmada** (run `49152723031`: Windows/MSVC 13m27s ✓, Linux/GCC 24m5s ✓).
**Pendiente:** validación visual/manual del operador (layout, acentos, CLIP, resize, cambio rápido
de pista). Detalle en `docs/development/slices/VS-07.1-VS-07.5.md`.

### 26.7. Ejecución de la Fase 08 (2026-12-13/14)

- **VS-08.6:** evaluación de wxWidgets (APIs gráficas verificadas también en 3.2.x; CI como
  evidencia; Wayland no verificado) + **ADR-014** + cruce en legal. Commit `d8d1c30`.
- **VS-08.1/08.2/08.3 (base):** `theme` (paleta oscuro-DJ con variantes derivadas, DIP),
  `themed_state` (lógica pura testeable), `ThemedControl` (modelo/estado/render/entrada separados,
  eventos wx estándar), `ThemedButton` de referencia (foco, teclado, captura, WS_TABSTOP MSW),
  10 pruebas de lógica pura. Commit `f75a888`.
- **VS-08.5 (ola 2):** mixer (ThemedSlider H/V, Crossfader con marcas, LevelMeter mudo con
  cuantización heredada del decaimiento; CLIP restylado) y deck (TransportButton con glifos que
  reutilizan el cuerpo del botón, waveform con acento por deck y tramo reproducido, cabecera de
  identidad). EQ/BPM/cues del deck y biblioteca/playlists permanecen nativos deliberadamente.
- **VS-08.4:** revisión estática de pintado (doble buffer, repintado condicionado, paths
  agregados, nada cacheado); medición runtime pendiente del operador.
- **Ajustes de integración:** `ThemedControl::SetInteractive(bool)` (sustituye Unbind de handlers
  privados), `final` retirado de ThemedSlider/ThemedButton, `Disable()` no es virtual en
  wxWindow, y el enumerador correcto de wx 3.3.4 es `FromTab` (no `IsFromTab`).
- **Cierre visual VS-08.5 (2026-12-14/15):** pestañas `wxNotebook` en zona inferior (Biblioteca,
  Playlists, Dispositivos, Iluminación), botones nativos → ThemedButton, transporte con glifos,
  waveform con acento por deck, decks compactados, ventana centrada y con `SetMinSize(1280,720)`.
  Tema aplicado recursivamente a todos los paneles y diálogos (`ApplyThemeTree` recursivo).

**Validación local:** build MSVC Release completo + **184/184 pruebas**. **CI verde confirmada**
(run `49250205004`: Windows/MSVC 16m36s ✓, Linux/GCC 24m44s ✓). **Validación visual:** capturas
en 1280×720 confirman tema coherente en toda la ventana, pestañas funcionales, transporte
funcional, sin huecos. Detalle en `docs/development/slices/VS-08.1-VS-08.6.md`.
