#pragma once

#include "themed_slider.hpp"

namespace ohs::ui {

// VS-08.5 etapa 4: crossfader del tema — slider horizontal especializado con
// marcas A/B y punto central visual. El valor [0,1] es POSICIÓN (0 = solo A,
// 1 = solo B); la curva equal-power real vive en mixer_engine, así que el
// control solo reporta la posición (service_.set_crossfader) y nunca calcula
// ganancias (sin lógica de dominio en la UI).
class Crossfader final : public ThemedSlider
{
public:
    Crossfader(wxWindow* parent, wxWindowID id = wxID_ANY, const wxPoint& pos = wxDefaultPosition,
               const wxSize& size = wxDefaultSize, const Theme& theme = kDefaultTheme);

protected:
    void Render(wxGraphicsContext& gc, const wxSize& size) override;
};

} // namespace ohs::ui
