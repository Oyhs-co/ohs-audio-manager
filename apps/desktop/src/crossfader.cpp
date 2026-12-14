#include "crossfader.hpp"

namespace ohs::ui {

namespace {

// Réplica de la geometría del slider base (px lógicos) para dibujar los topes
// del centro fuera de la pista. shortcut: duplicada de themed_slider.cpp
// mientras este sea el único especializado; unirlas si aparece otro.
constexpr int kThumbRadius = 7;
constexpr int kStub = 3;

} // namespace

Crossfader::Crossfader(wxWindow* parent, const wxWindowID id, const wxPoint& pos,
                       const wxSize& size, const Theme& theme)
    : ThemedSlider(parent, Orientation::kHorizontal, id, pos, size, theme)
{
    // Alto extra para las marcas A/B bajo la pista (el slider base reserva solo
    // la altura del recorrido).
    SetMinSize(Theme::Dips(*this, wxSize(4 * theme.min_control_size, 48)));
}

void Crossfader::Render(wxGraphicsContext& gc, const wxSize& size)
{
    // Pista y thumb del slider base; encima, solo las marcas.
    ThemedSlider::Render(gc, size);

    // Punto central: dos topes arriba/abajo de la pista, sin pisar el thumb
    // (que la base ya dibujó), así la referencia A|B sigue visible con el
    // thumb en el centro.
    const double r = Theme::Dips(*this, kThumbRadius);
    const double cx = size.x / 2.0;
    const double cy = size.y / 2.0;
    gc.SetPen(Theme::Pen(theme_.text_secondary, theme_.border_width, *this));
    gc.StrokeLine(cx, cy - r - Theme::Dips(*this, kStub), cx, cy - r + 1.0);
    gc.StrokeLine(cx, cy + r - 1.0, cx, cy + r + Theme::Dips(*this, kStub));

    // Marcas A/B bajo los extremos (0 = A, 1 = B).
    gc.SetFont(Theme::Font(theme_.text_size_small, *this), Theme::Color(theme_.text_secondary));
    double w = 0.0;
    double h = 0.0;
    gc.GetTextExtent("A", &w, &h);
    gc.DrawText("A", 1.0, size.y - h);
    gc.DrawText("B", size.x - w - 1.0, size.y - h);
}

} // namespace ohs::ui
