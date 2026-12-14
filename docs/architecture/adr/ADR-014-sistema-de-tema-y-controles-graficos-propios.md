# ADR-014 — Sistema de tema propio y controles gráficos propios sobre wxWidgets

- Estado: aceptado
- Fecha: 2026-12-13
- Slice: VS-08.1 / VS-08.2

## Contexto

La Fase 08 exige una superficie DJ con identidad visual coherente (decks A/B, mixer, medidores, waveform, knobs) que los controles nativos de wxWidgets no representan bien. El plan ya descartó migrar de stack (§4.1: JUCE descartado por su esquema AGPL/comercial; Qt 6 viable pero no seleccionado; Dear ImGui no como GUI principal) y definió una arquitectura híbrida (§12, Fase 08). Hay que decidir cómo se combina wxWidgets con controles personalizados sin acoplar los paneles entre sí ni volver a un `main.cpp` monolítico (VS-07.5 ya modularizó la UI en `ohs::ui`). Se mantiene wxWidgets 3.3.4 (evaluación completa en `docs/architecture/wxwidgets-3.3-evaluation.md`); las APIs gráficas necesarias (`wxGraphicsContext`, `FromDIP`/`ToDIP`, `wxAutoBufferedPaintDC`) existen también en la rama estable 3.2.x, por lo que esta decisión no depende de APIs exclusivas de 3.3.

## Decisión

Mantener wxWidgets y construir sobre él una arquitectura híbrida de dos capas:

1. **Capa propia de tema** (`apps/desktop/ui/theme.*`): paleta, tipografía, escala de espaciado, radios y métricas DPI centralizados; única fuente de colores y medidas para todo control nuevo (VS-08.1). Conversiones DIP hechas con `FromDIP`/`ToDIP`, nunca a ojo.
2. **Controles personalizados** (`ThemedButton`, `ThemedSlider`, `RotaryKnob`, `LevelMeter`, `Crossfader`, `DeckStatus`, `WaveformControl`, `TransportControl`…) **dibujados con `wxGraphicsContext`** para la superficie DJ, separando modelo/valor, estado interactivo, render y entrada (VS-08.2). Los controles propios **emiten eventos wx estándar** (p. ej. `wxEVT_BUTTON`, `wxEVT_SLIDER`) en lugar de API propia, para que los paneles no se acoplen a la implementación del control.

Los **controles nativos se conservan** donde bastan: formularios, listas, diálogos, checkboxes, spin controls y paneles secundarios. Sin reescritura única: migración incremental por etapas (VS-08.5).

## Alternativas

- **Solo controles nativos:** mínimo coste de mantenimiento, pero limita la superficie DJ (sin knobs, medidores ni waveform con la identidad visual requerida) y la deja dependiente del look&feel de cada puerto (MSW vs GTK3).
- **Migrar a Qt 6 o JUCE:** descartado por licencias y obligaciones de distribución (plan §4.1); reabriría la selección del stack sin un impedimento técnico concreto.
- **Dear ImGui como GUI principal:** descartado por el plan §4.1 (no es una GUI de escritorio con widgets nativos ni accesibilidad de plataforma); no aporta ventaja para formularios/listas.

## Consecuencias

- Positivas: identidad visual coherente y centralizada en el tema; superficie DJ expresiva (knobs, medidores, waveform); desacoplamiento — un panel solo conoce eventos wx estándar, de modo que un control propio puede reemplazarse por uno nativo (o al contrario) sin tocar los paneles; sin dependencia de APIs exclusivas de 3.3.x.
- Negativas: coste recurrente de mantener y probar controles propios que wxWidgets daría gratis (foco, teclado, doble buffer); dos estilos visuales conviviendo durante la migración incremental (nativo en formularios, tema propio en la superficie DJ).
- Neutras/obligaciones: cada control dibujado debe cumplir accesibilidad, operación por teclado y escalado DPI por sí mismo, no "heredada" del puerto (VS-08.3); el repintado (coste de crear `wxGraphicsContext` por frame, caché de pinceles, `RefreshRect`, elección `wxAutoBufferedPaintDC` vs `wxBufferedPaintDC`) se decide con **mediciones**, no por intuición (VS-08.4). Ningún control toca el motor de audio: la regla del callback (§6) no cambia.
