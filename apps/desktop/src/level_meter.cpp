#include "level_meter.hpp"

#include <algorithm>

namespace ohs::ui {

LevelMeter::LevelMeter(wxWindow* parent, const wxWindowID id, const wxPoint& pos,
                       const wxSize& size, const Theme& theme)
    : ThemedControl(parent, id, pos, size, theme)
{
    // Mudo: sin foco y sin ratón (SetInteractive suelta los handlers de la
    // base; los eventos suben al padre, que no reacciona al medidor).
    SetCanFocus(false);
    SetMinSize(Theme::Dips(*this, wxSize(14, 80)));
    SetInteractive(false);
}

void LevelMeter::Render(wxGraphicsContext& gc, const wxSize& size)
{
    // Fondo completo: el buffer no se auto-inicializa.
    gc.SetBrush(Theme::Brush(theme_.window_bg));
    gc.SetPen(*wxTRANSPARENT_PEN);
    gc.DrawRectangle(0, 0, size.x, size.y);

    // Canal vertical con margen; el relleno crece desde abajo.
    const double inset = Theme::Dips(*this, 3);
    const double trough_w = std::max(0.0, size.x - 2.0 * inset);
    const double trough_h = std::max(0.0, size.y - 2.0 * inset);
    gc.SetBrush(Theme::Brush(theme_.surface_raised));
    gc.SetPen(Theme::Pen(theme_.border, theme_.border_width, *this));
    gc.DrawRoundedRectangle(inset, inset, trough_w, trough_h, inset);

    // Relleno con el color por umbrales del tema (verde→amarillo→rojo, frontera
    // 0.6); un solo rectángulo con el color del nivel actual.
    const double level = ClampNormalized(Value());
    const double bw = Theme::Dips(*this, theme_.border_width);
    const double fill_h = level * std::max(0.0, trough_h - 2.0 * bw);
    if (fill_h > 0.0) {
        gc.SetBrush(Theme::Brush(theme_.MeterColor(level)));
        gc.SetPen(*wxTRANSPARENT_PEN);
        gc.DrawRectangle(inset + bw, inset + trough_h - bw - fill_h,
                         std::max(0.0, trough_w - 2.0 * bw), fill_h);
    }
}

} // namespace ohs::ui
