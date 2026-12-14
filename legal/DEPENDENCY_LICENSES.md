# Inventario de licencias de dependencias

Fecha de registro: 2026-12-10
Estado: inventario inicial (VS-00.4). Auditoría completa con ScanCode Toolkit pendiente para el primer empaquetado.

## wxWidgets

- **Nombre y versión exacta:** wxWidgets 3.3.4 (tag `v3.3.4`, release 2026-10-10)
- **URL del proyecto original:** https://github.com/wxWidgets/wxWidgets
- **Identificador SPDX:** `wxWindows`
- **Licencia y texto aplicable:** wxWindows Library Licence 3.1 (LGPLv2 con excepción). El texto completo está en `docs/licence.txt` dentro del código fuente de wxWidgets.
- **Modificaciones locales:** ninguna (consumido por tag, sin parches).
- **Dependencias transitivas relevantes:** wxWidgets compila sus propias copias de zlib, libpng, libjpeg, libtiff, expat, pcre2 y sqlite3 (licencias permisivas: zlib, libpng-2.0, IJG, libtiff, MIT, BSD-3-Clause, Public Domain). Su inventario detallado se hará al preparar distribución.
- **Forma de integración:** CMake FetchContent, descarga desde GitHub y compilación desde fuente junto con el proyecto (mismo toolchain, estático).
- **Redistribución:** al distribuir binarios, la licencia wxWindows exige acompañarlos con el texto de la licencia y los avisos correspondientes. No obliga a publicar el código propietario de la aplicación.
- **Nota sobre la serie 3.3:** el propio proyecto la describe como rama con cambios de API/ABI no garantizados entre releases; por eso se fija el tag exacto y las actualizaciones se registran aquí.
- **Nota de evaluación (VS-08.6, 2026-12-13):** la evaluación de la rama 3.3 y la política de actualización están en `docs/architecture/wxwidgets-3.3-evaluation.md`; la decisión de tema y controles gráficos propios sobre wx, en `docs/architecture/adr/ADR-014-sistema-de-tema-y-controles-graficos-propios.md`.

## GoogleTest

- **Nombre y versión exacta:** GoogleTest 1.18.0 (tag `v1.18.0`, release 2026-08-10)
- **URL del proyecto original:** https://github.com/google/googletest
- **Identificador SPDX:** `BSD-3-Clause`
- **Licencia y texto aplicable:** BSD-3-Clause. El texto completo está en `LICENSE` dentro del repositorio de googletest.
- **Modificaciones locales:** ninguna (consumido por tag, sin parches).
- **Dependencias transitivas relevantes:** ninguna.
- **Forma de integración:** CMake FetchContent, compilación desde fuente; solo se enlaza en los ejecutables de prueba, no en la aplicación distribuida.
- **Redistribución:** al ser una dependencia de tiempo de desarrollo (no se distribuye con la aplicación), no genera obligaciones sobre los binarios finales.

## miniaudio

- **Nombre y versión exacta:** miniaudio 0.11.26 (tag `0.11.26`, release 2026-10-31)
- **URL del proyecto original:** https://github.com/mackron/miniaudio
- **Identificador SPDX:** `MIT-0` (alternativa elegida; el proyecto ofrece también dedicación al dominio público — Unlicense)
- **Licencia y texto aplicable:** MIT No Attribution / dominio público, a elección. Texto en `LICENSE` del repositorio de miniaudio.
- **Modificaciones locales:** ninguna (consumido por tag, sin parches).
- **Dependencias transitivas relevantes:** ninguna (header-only, autocontenido). El amalgamado incluye decodificadores integrados para WAV, MP3 (dr_mp3), FLAC y Vorbis bajo la misma doble licencia (dominio público / MIT-0, mismo autor). Formatos en uso decididos por slice: WAV y MP3 (VS-01.4).
- **Forma de integración:** CMake FetchContent; la implementación amalgamada se compila en un único TU dentro de `modules/audio_engine`.
- **Redistribución:** sin obligaciones de aviso exigidas (MIT-0); se incluye el aviso de todos modos en THIRD_PARTY_NOTICES.md por buenas prácticas.

## SQLite

- **Nombre y versión exacta:** SQLite 3.55.0 (amalgamation oficial `sqlite-amalgamation-3550000.zip`)
- **URL del proyecto original:** https://www.sqlite.org/
- **Identificador SPDX:** `blessing` (dominio público; SQLite no exige licencia)
- **Licencia y texto aplicable:** Public Domain ("blessing"). Texto en https://www.sqlite.org/blessing.html.
- **Modificaciones locales:** ninguna (amalgamation oficial sin parches, compilada como estática).
- **Dependencias transitivas relevantes:** ninguna.
- **Forma de integración:** CMake FetchContent con URL oficial y hash SHA3-256 del zip publicado (`d1ae05ff…214`); compilación de `sqlite3.c` como librería estática.
- **Redistribución:** sin obligaciones (dominio público).
- **Nota de uso:** solo se accede desde hilos de UI/worker; jamás desde el callback de audio (§10).

## RtMidi

- **Nombre y versión exacta:** RtMidi 6.1.0 (tag `6.1.0`, release 2026-10-15)
- **URL del proyecto original:** https://github.com/thestk/rtmidi
- **Identificador SPDX:** `MIT`
- **Licencia y texto aplicable:** MIT. Texto en `LICENSE` del repositorio de RtMidi.
- **Modificaciones locales:** ninguna (consumido por tag, sin parches).
- **Dependencias transitivas relevantes:** ninguna (WinMM en Windows, ALSA/JACK opcionales en Linux).
- **Forma de integración:** CMake FetchContent, estática; enumeración de dispositivos (VS-03.7). Nota: RtMidi 6.1 activa `BUILD_SHARED_LIBS` en su CMakeLists — el proyecto fuerza estático globalmente.
- **Redistribución:** incluir el aviso de copyright MIT con las distribuciones.

## nlohmann/json

- **Nombre y versión exacta:** nlohmann/json 3.12.0 (tag `v3.12.0`, release 2025-04-11)
- **URL del proyecto original:** https://github.com/nlohmann/json
- **Identificador SPDX:** `MIT`
- **Licencia y texto aplicable:** MIT. Texto en `LICENSE.MIT` del repositorio.
- **Modificaciones locales:** ninguna (consumido por tag, sin parches).
- **Dependencias transitivas relevantes:** ninguna (header-only).
- **Forma de integración:** CMake FetchContent, header-only; usado para el JSON de mappings MIDI (VS-03.9).
- **Redistribución:** incluir el aviso de copyright MIT con las distribuciones.

## Toolchains y herramientas de build

CMake, MSVC, GCC y Ninja se usan solo para compilar; no se redistribuyen con la aplicación. Sus licencias no generan obligaciones sobre los binarios resultantes. GitHub Actions se rige por sus términos de servicio.
