#include "transport_button.hpp"

namespace ohs::ui {

TransportButton::TransportButton(wxWindow* parent, const Symbol symbol, const wxString& accessible_label,
                                 const wxWindowID id, const wxPoint& pos, const wxSize& size,
                                 const Theme& theme)
    : ThemedButton(parent, wxString(), id, pos, size, theme)
    , symbol_(symbol)
{
    SetLabel(accessible_label);
    SetToolTip(wxControl::GetLabelText(accessible_label));
    // Piso propio del transporte: glifo + aire de clic (≥ min_control_size).
    SetMinSize(Theme::Dips(*this, wxSize(36, 28)));
}

void TransportButton::SetLabel(const wxString& label)
{
    // Sin texto visible el tamaño mínimo lo fija el glifo, no el texto; el
    // label solo alimenta el nombre accesible de ThemedControl.
    SetAccessibleLabel(label);
    Refresh();
}

void TransportButton::SetSymbol(const Symbol symbol)
{
    if (symbol == symbol_) {
        return;
    }
    symbol_ = symbol;
    Refresh();
}

void TransportButton::Render(wxGraphicsContext& gc, const wxSize& size)
{
    // Superficie, estados y foco del botón base; encima, solo el glifo.
    ThemedButton::Render(gc, size);

    const ControlState st = state_.state();
    const std::uint32_t glyph = st == ControlState::kDisabled
                                    ? theme_.DisabledText(theme_.text_primary)
                                    : theme_.text_primary;
    gc.SetBrush(Theme::Brush(glyph));
    gc.SetPen(*wxTRANSPARENT_PEN);

    // Semi-extensión del glifo en px lógicos, centrado en el cliente.
    const double s = Theme::Dips(*this, 7);
    const double cx = size.x / 2.0;
    const double cy = size.y / 2.0;

    switch (symbol_) {
    case Symbol::kPlay: {
        wxGraphicsPath path = gc.CreatePath();
        path.MoveToPoint(cx - s * 0.8, cy - s);
        path.AddLineToPoint(cx - s * 0.8, cy + s);
        path.AddLineToPoint(cx + s, cy);
        path.CloseSubpath();
        gc.FillPath(path);
        break;
    }
    case Symbol::kPause:
        gc.DrawRectangle(cx - s * 0.85, cy - s, s * 0.7, 2 * s);
        gc.DrawRectangle(cx + s * 0.15, cy - s, s * 0.7, 2 * s);
        break;
    case Symbol::kStop:
        gc.DrawRectangle(cx - s * 0.8, cy - s * 0.8, 1.6 * s, 1.6 * s);
        break;
    }
}

} // namespace ohs::ui
