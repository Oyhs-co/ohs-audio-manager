# Evaluación de wxWidgets 3.3.4 (VS-08.6)

- Estado: registrado
- Fecha: 2026-12-13
- Slice: VS-08.6
- Relacionados: `legal/DEPENDENCY_LICENSES.md` (sección wxWidgets), `docs/architecture/adr/ADR-014-sistema-de-tema-y-controles-graficos-propios.md`, `PROJECT_PLAN.md` §4, §12, §26.5/§26.6

---

## 1. Versión en uso

| Dato | Valor | Fuente |
|---|---|---|
| Versión | wxWidgets 3.3.4 | `CMakeLists.txt`: `FetchContent_Declare(wxWidgets … GIT_TAG v3.3.4)` |
| Fecha de release | 2026-10-10 | `legal/DEPENDENCY_LICENSES.md`; confirmada en la página de release oficial (https://github.com/wxWidgets/wxWidgets/releases/tag/v3.3.4, "released this 10 Oct") |
| Integración | CMake FetchContent, compilación desde fuente, estática, junto con el proyecto | `CMakeLists.txt`, `legal/DEPENDENCY_LICENSES.md` |
| Bibliotecas enlazadas | `wx::core` + `wx::base`, solo en el ejecutable de escritorio | `apps/desktop/CMakeLists.txt` |

La rama 3.3 es **rama de desarrollo**: la propia release 3.3.4 se describe como "the fifth release in the 3.3 development branch", "suitable to be used in production", con la salvedad de que "API and ABI compatibility are not guaranteed for the releases in this series. In practice, however, backwards-incompatible API changes are expected to be rare" (fuente: página de la release v3.3.4 en GitHub, citada arriba). El proyecto ya anota este riesgo en `legal/DEPENDENCY_LICENSES.md` y por eso fija el tag exacto.

## 2. Qué usa el proyecto de wxWidgets

Verificado por inspección del código (`apps/desktop/src/`, Fase 07): `wxApp`/`wxIMPLEMENT_APP`, `wxFrame` (a través de `MainFrame`), `wxString` (con `FromUTF8`/`ToStdString(wxConvUTF8)` tras VS-07.1), `wxFileConfig` (persistencia de configuración), `wxTimer` (`status_timer_`, sondeo de estado), sizers (`wxBoxSizer`), controles nativos (`wxSlider`, `wxStaticText`, `wxSpinCtrl`, checkbox, checkbox de modo evento), eventos estándar (`wxEVT_BUTTON`, `wxEVT_TEXT`, `wxEVT_PAINT`, `wxEVT_TIMER`, `wxEVT_CLOSE_WINDOW`), `Bind` y `CallAfter`, y `wxBufferedPaintDC` en `WaveformPanel`.

Para la Fase 08 (tema y controles propios, ADR-014) el plan prevé además usar `wxGraphicsContext`, `FromDIP`/`ToDIP` y evaluar `wxAutoBufferedPaintDC` (VS-08.1/08.2/08.4).

### 2.1. Verificación contra wxWidgets 3.2.x (documentación oficial online)

La pregunta de VS-08.6 era si algún API usado o planeado **exclusa** el proyecto de la rama estable 3.2.x. Verificado contra la documentación oficial de la 3.2.9 (última estable publicada) en `https://docs.wxwidgets.org/3.2.9/`:

| API | ¿Existe en 3.2.x? | Fuente verificada (2026-12-13) |
|---|---|---|
| `wxGraphicsContext` (wx/graphics.h) | **Sí** (con `FromDIP`/`ToDIP` propios, gradientes, paths) | https://docs.wxwidgets.org/3.2.9/classwx_graphics_context.html |
| `FromDIP`/`ToDIP` en `wxWindow` (instancia y estáticos) | **Sí** | https://docs.wxwidgets.org/3.2.9/classwx_window.html |
| `FromDIP`/`ToDIP` en `wxDC` | **Sí** | https://docs.wxwidgets.org/3.2.9/classwx_auto_buffered_paint_d_c.html (miembros heredados de `wxDC`) |
| `wxAutoBufferedPaintDC` (wx/dcbuffer.h) | **Sí** (typedef de `wxPaintDC` donde hay double-buffering nativo; si no, de `wxBufferedPaintDC`) | https://docs.wxwidgets.org/3.2.9/classwx_auto_buffered_paint_d_c.html |

Resultado: **no se identificó ninguna API exclusiva de 3.3.x en uso ni en lo planeado para la Fase 08**; el rediseño visual (ADR-014) es viable también sobre 3.2.x.

Advertencia de alcance: la verificación online se limitó a los tres APIs señalados arriba. El resto de lo que usa el proyecto (`wxString`, `wxFileConfig`, `wxTimer`, sizers, sliders, spin controls) son clases fundacionales de la API estable presentes desde mucho antes de 3.2, pero **no se verificó página por página en la 3.2.9**; lo que sí está verificado es que ese código compila y pasa la CI **con 3.3.4** en ambos jobs.

## 3. Motivo para mantener 3.3.4

- **No hay bloqueo de API:** nada de lo que usa o planea usar el proyecto falta en 3.2.x (§2.1). La elección de 3.3.4 no viene de una necesidad técnica exclusiva de esa rama.
- **Ya integrada y validada:** v3.3.4 está fijada por tag, compila y pasa la CI en Windows/MSVC y Linux/GCC (§4). Bajar de versión reabriría una validación que hoy está en verde sin un beneficio concreto.
- **Soporte oficial en producción:** el propio proyecto wxWidgets declara las releases 3.3.x aptas para producción.
- **Misma licencia:** wxWindows Library Licence 3.1, idéntica en ambas ramas; sin impacto en `legal/`.
- Coste actual conocido de la rama: la falta de garantía API/ABI entre releases 3.3.x (§5).

## 4. Compatibilidad observada (evidencia)

Registrada en `PROJECT_PLAN.md` §26.5 y §26.6; v3.3.4 en ambos casos:

| Run de CI | Fecha (fase) | Windows (`windows-latest`, MSVC 19.x vía msvc-dev-cmd) | Linux (`ubuntu-latest`, GCC 14 + GTK3) |
|---|---|---|---|
| `49013733976` | 2026-12-12 (cierre Fase 06, VS-06.0) | ✓ (11 min) | ✓ (19 min) |
| `49152723031` | 2026-12-13 (cierre Fase 07) | ✓ (13 min 27 s) | ✓ (24 min 5 s) |

Lo observado es **compilación y `ctest` en verde** (build + 174 pruebas en el pipeline). No hay registro en CI de ejecución de la GUI (las pruebas unitarias no instancian la interfaz); la validación visual manual del operador sigue pendiente de las Fases 07/08. La revisión menor exacta del MSVC del runner no quedó registrada en los runs citados.

## 5. Riesgos de la rama 3.3.x

- **Sin garantía API/ABI entre releases de la serie** (texto oficial citado en §1). Con FetchContent compilando desde fuente junto al proyecto, el riesgo ABI es irrelevante (no se consumen binarios precompilados); el riesgo real es **API**: una futura subida de tag puede no compilar o cambiar comportamiento.
- Mitigación ya en marcha: tag exacto fijado (`GIT_TAG v3.3.4`), sin parches locales, actualizaciones registradas en `legal/DEPENDENCY_LICENSES.md` y política de §7.
- El proyecto declara oficialmente los cambios incompatibles "raros en la práctica", lo que reduce (no elimina) el riesgo.
- Riesgo residual aceptado y anotado en `legal/DEPENDENCY_LICENSES.md` y en §21 del plan ("wxWidgets 3.3.x (rama de desarrollo) — Tag fijado + política de actualización (VS-08.6)").

## 6. Diferencias de renderizado y comportamiento por plataforma

- **Windows (port MSW):** widgets nativos Win32; `wxGraphicsContext` usa renderizador GDI+ o Direct2D (los renderizadores nativos se exponen en `wxGraphicsContext::GetNativeContext`: GDI+, cairo, Core Graphics según puerto — fuente: página de `wxGraphicsContext` en docs 3.2.9). La documentación de `wxAutoBufferedPaintDC` confirma que hay double-buffering nativo en algunos puertos, donde la clase se degrada a `wxPaintDC`.
- **Linux (port GTK3, como en CI):** widgets GTK3; `wxGraphicsContext` sobre cairo. El comportamiento visual (métricas, antialiasing, focus, escalado) **no es idéntico** al MSW; no se espera pixel-parity.
- **Estado de la observación:** lo único observado y registrado es que ambos ports **compilan y pasan las pruebas** (§4). **No existe aún validación visual comparada MSW vs GTK3** (pendiente del operador, Fases 07/08); cualquier afirmación sobre diferencias concretas de apariencia queda fuera de este documento hasta esa validación (VS-08.1/08.3 incluyen revisión visual en Windows y Linux).
- **Wayland: NO verificado.** CI y las validaciones locales usan X11/GTK3 (runner `ubuntu-latest`) o Windows. No se ejecutó la aplicación en una sesión Wayland, por lo que no hay ninguna evidencia de comportamiento (renderizado, escalado fraccional, entrada de teclado/ratón, decoraciones) bajo Wayland. Qué haría falta para validarlo: una sesión Wayland real (o emulada con `weston`/máquina virtual) ejecutando la aplicación con el port GTK3 forzado al backend Wayland (p. ej. `GDK_BACKEND=wayland`), y una checklist de interacción (VS-08.3/VS-10.4) que cubra escalado DPI, foco y arrastre. Mientras eso no ocurra, el proyecto se declara **solo verificado en X11/GTK3 y Windows/MSW**.

## 7. Estrategia de actualización

1. **Tag fijado por FetchContent:** no se consume `master` ni releases flotantes; cualquier cambio de versión es una edición explícita de `GIT_TAG` en `CMakeLists.txt`.
2. **Evaluar cada nueva release 3.3.x antes de subir:** leer el changelog oficial (`docs/changes.txt` de la release, en particular la sección "INCOMPATIBLE CHANGES") y comprobar que no afecta a los APIs en uso (§2) ni a los planes de la Fase 08.
3. **NO bajar a 3.2.x automáticamente** para "ganar estabilidad": primero comparar la ventaja (garantía API/ABI de la rama estable) contra los costes (revalidación completa, posibles APIs de 3.3 en uso para entonces, cambios de comportamiento). Hoy (§2.1) no existe ninguna API de 3.3 en uso, así que una bajada sería *viable*, pero no hay motivo que la justifique: CI verde + rama declarada apta para producción.
4. **Registro:** cualquier cambio de versión se anota en `legal/DEPENDENCY_LICENSES.md` (sección wxWidgets) y, si la decisión lo amerita, en un ADR nuevo.
5. **Validación:** toda subida o bajada de versión exige CI verde en **ambos jobs** (Windows/MSVC y Linux/GCC) y la validación manual del operador cuando afecte a la UI (VS-10.4).

## 8. No verificado (honestidad del documento)

- Comportamiento de la aplicación bajo **Wayland** (§6): sin evidencia.
- Comportamiento en **otras distribuciones/toolchains** distintos de `ubuntu-latest` + GCC 14 y `windows-latest` + MSVC 19.x: sin evidencia (p. ej., GCC 16.x/Clang, versiones de GTK distintas).
- Validación visual comparada de renderizado MSW vs GTK3: pendiente del operador (Fases 07/08).
- Existencia en 3.2.9 de los APIs usados **distintos** de los tres verificados online (§2.1): no comprobada página por página; solo verificado que el código actual compila con 3.3.4.
