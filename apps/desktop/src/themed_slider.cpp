#include "themed_slider.hpp"

#include <algorithm>
#include <cmath>

namespace ohs::ui {

namespace {

// Geometría lógica (px, pasan por FromDIP): thumb de 14 y pista de 6 dejan aire
// dentro del alto mínimo del tema (23) y dan objetivo de clic sobrado (todo el
// control salta al valor).
constexpr int kThumbRadius = 7;
constexpr int kTrackThickness = 6;

// Paso de teclado: 5% del recorrido, la granularidad de las claves de config.
constexpr double kKeyStep = 0.05;

} // namespace

ThemedSlider::ThemedSlider(wxWindow* parent, const Orientation orientation, const wxWindowID id,
                           const wxPoint& pos, const wxSize& size, const Theme& theme,
                           const DeckRole accent)
    : ThemedControl(parent, id, pos, size, theme)
    , orientation_(orientation)
    , accent_(accent)
{
    // Objetivo de clic del tema en el eje corto y 4× en el eje del recorrido.
    const int side = Theme::Dips(*this, theme_.min_control_size);
    SetMinSize(orientation_ == Orientation::kVertical ? wxSize(side, 4 * side)
                                                      : wxSize(4 * side, side));
    // El KEY_DOWN propio corre antes que el de la base (LIFO de Bind): consume
    // las flechas y delega el resto con Skip() al fallback de ThemedControl.
    Bind(wxEVT_KEY_DOWN, &ThemedSlider::OnKeyDown, this);
}

double ThemedSlider::ValueFromPos(const wxPoint& pos) const
{
    const wxSize size = GetClientSize();
    const double r = Theme::Dips(*this, kThumbRadius);
    double t = 0.0;
    if (orientation_ == Orientation::kVertical) {
        // Arriba = 1 (convención de fader vertical).
        const double span = std::max(1.0, static_cast<double>(size.y) - 2.0 * r);
        t = 1.0 - (static_cast<double>(pos.y) - r) / span;
    } else {
        const double span = std::max(1.0, static_cast<double>(size.x) - 2.0 * r);
        t = (static_cast<double>(pos.x) - r) / span;
    }
    return ClampNormalized(t);
}

void ThemedSlider::OnMousePressed(const wxPoint& pos)
{
    CommitValue(ValueFromPos(pos));
}

void ThemedSlider::OnMouseDragged(const wxPoint& pos)
{
    CommitValue(ValueFromPos(pos));
}

void ThemedSlider::OnValueCommitted()
{
    // Evento estándar: los paneles conservan su Bind(wxEVT_SLIDER) intacto.
    EmitCommandEvent(wxEVT_SLIDER);
}

void ThemedSlider::OnKeyDown(wxKeyEvent& event)
{
    if (!IsEnabled()) {
        event.Skip();
        return;
    }
    switch (const int key = event.GetKeyCode()) {
    case WXK_RIGHT:
    case WXK_UP:
        // Redondeo a 2 decimales: los pasos repetidos no acumulan error binario.
        CommitValue(std::round((Value() + kKeyStep) * 100.0) / 100.0);
        return;
    case WXK_LEFT:
    case WXK_DOWN:
        CommitValue(std::round((Value() - kKeyStep) * 100.0) / 100.0);
        return;
    case WXK_HOME:
        CommitValue(0.0);
        return;
    case WXK_END:
        CommitValue(1.0);
        return;
    default:
        event.Skip(); // Tab/Space/Enter y demás: fallback de ThemedControl
    }
}

void ThemedSlider::Render(wxGraphicsContext& gc, const wxSize& size)
{
    const ControlState st = state_.state();
    const double r = Theme::Dips(*this, kThumbRadius);
    const double thickness = Theme::Dips(*this, kTrackThickness);

    // Fondo completo: el buffer no se auto-inicializa.
    gc.SetBrush(Theme::Brush(theme_.window_bg));
    gc.SetPen(*wxTRANSPARENT_PEN);
    gc.DrawRectangle(0, 0, size.x, size.y);

    // Pista con márgenes del radio del thumb: el thumb nunca se sale del cliente.
    double track_x = 0.0;
    double track_y = 0.0;
    double track_w = 0.0;
    double track_h = 0.0;
    double thumb_cx = 0.0;
    double thumb_cy = 0.0;
    const double t = Value();
    if (orientation_ == Orientation::kVertical) {
        track_x = (size.x - thickness) / 2.0;
        track_y = r;
        track_w = thickness;
        track_h = std::max(0.0, size.y - 2.0 * r);
        thumb_cx = size.x / 2.0;
        thumb_cy = r + (1.0 - t) * track_h;
    } else {
        track_x = r;
        track_y = (size.y - thickness) / 2.0;
        track_w = std::max(0.0, size.x - 2.0 * r);
        track_h = thickness;
        thumb_cx = r + t * track_w;
        thumb_cy = size.y / 2.0;
    }

    const std::uint32_t track_fill = st == ControlState::kDisabled
                                         ? theme_.DisabledSurface(theme_.surface_raised)
                                         : theme_.surface_raised;
    gc.SetBrush(Theme::Brush(track_fill));
    gc.SetPen(Theme::Pen(theme_.border, theme_.border_width, *this));
    gc.DrawRoundedRectangle(track_x, track_y, track_w, track_h, thickness / 2.0);

    std::uint32_t thumb = theme_.Accent(accent_);
    switch (st) {
    case ControlState::kPressed:
        thumb = theme_.Pressed(thumb);
        break;
    case ControlState::kHover:
        thumb = theme_.Hover(thumb);
        break;
    case ControlState::kDisabled:
        thumb = theme_.DisabledSurface(thumb);
        break;
    case ControlState::kNormal:
        break;
    }
    gc.SetBrush(Theme::Brush(thumb));
    gc.SetPen(Theme::Pen(theme_.border, theme_.border_width, *this));
    gc.DrawEllipse(thumb_cx - r, thumb_cy - r, 2.0 * r, 2.0 * r);

    // Anillo de foco inset, igual que ThemedButton.
    if (HasFocus() && st != ControlState::kDisabled) {
        const double inset = Theme::Dips(*this, theme_.focus_width);
        gc.SetBrush(*wxTRANSPARENT_BRUSH);
        gc.SetPen(Theme::Pen(theme_.accent, theme_.focus_width, *this));
        gc.DrawRoundedRectangle(inset, inset, size.x - 2.0 * inset, size.y - 2.0 * inset,
                                std::max(0.0, Theme::Dips(*this, theme_.radius_control) - inset));
    }
}

} // namespace ohs::ui
