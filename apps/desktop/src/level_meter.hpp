#pragma once

#include "themed_control.hpp"

namespace ohs::ui {

// VS-08.5 etapa 6: medidor de nivel vertical, NO interactivo (mudo): sin foco
// (fuera del Tab) y sin manejadores de ratón (no roba clics ni capturas).
//
// El nivel [0,1] vive en el valor de la base: SetValue(level) heredado repinta
// SOLO si el valor cambió (comparación directa, mismo criterio que el playhead
// de la waveform) para que el sondeo de 50 ms no provoque repintados ociosos.
// El color del relleno sale de los umbrales del tema (meter_low/mid/high con la
// frontera en theme.meter_mid_point = 0.6); la suavización del nivel la hace el
// panel dueño, no el medidor.
class LevelMeter final : public ThemedControl
{
public:
    LevelMeter(wxWindow* parent, wxWindowID id = wxID_ANY, const wxPoint& pos = wxDefaultPosition,
               const wxSize& size = wxDefaultSize, const Theme& theme = kDefaultTheme);

protected:
    void Render(wxGraphicsContext& gc, const wxSize& size) override;
};

} // namespace ohs::ui
