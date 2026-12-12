# Checklist de release (VS-05.8)

Versión candidata: **0.8.0** (Fases 00-04 + Fase 05 completas; 1.0.0 requiere CI validada y pruebas prolongadas en hardware real).

## Antes de etiquetar

- [ ] CI verde en Windows/MSVC y Linux/GCC (incluye soak test).
- [ ] `ctest` completo en local sin fallos (unit + soak).
- [ ] Instalador ZIP generado y probado en una máquina LIMPIA (sin runtime de Visual Studio instalado, sin dependencias):
  - [ ] La aplicación arranca.
  - [ ] Carga pista, reproduce, pausa, volumen, faders, crossfader, EQ.
  - [ ] Import de biblioteca y persistencia (`library.db` se crea en el directorio de datos).
  - [ ] Playlists, cues, export/import de mapping MIDI.
- [ ] `legal/DEPENDENCY_LICENSES.md` actualizado con las versiones exactas empaquetadas (wxWidgets, RtMidi, SQLite, nlohmann/json, miniaudio).
- [ ] Avisos de terceros (`THIRD_PARTY_NOTICES.md`) incluidos en el paquete.
- [ ] Sin TODOs bloqueantes en las fichas de slice de la versión.
- [ ] Etiqueta git `v0.8.0` sobre el commit validado.

## Procedimiento de empaquetado

```sh
cmake --preset windows-msvc-release   # o linux-gcc-release
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
cpack -G ZIP                          # genera ohs-audio-manager-0.8.0-<sistema>.zip
```

## Pendiente para 1.0.0

- CI validada de forma continua (verde sostenida, no puntual).
- Pruebas prolongadas sobre hardware real (audio + controlador MIDI + bridge sACN).
- Auditoría de licencias con ScanCode sobre el árbol de dependencias final.
- Instalador con accesos directos y desinstalación limpia.
