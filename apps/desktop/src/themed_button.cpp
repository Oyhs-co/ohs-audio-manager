#include "themed_button.hpp"

#include <algorithm>

namespace ohs::ui {

ThemedButton::ThemedButton(wxWindow* parent, const wxString& label, wxWindowID id,
                           const wxPoint& pos, const wxSize& size, const Theme& theme)
    : ThemedControl(parent, id, pos, size, theme)
{
    SetLabel(label);
}

void ThemedButton::SetLabel(const wxString& label)
{
    SetAccessibleLabel(label);
    UpdateMinSize();
    Refresh();
}

void ThemedButton::OnActivated() { EmitCommandEvent(wxEVT_BUTTON); }

wxString ThemedButton::DisplayLabel() const
{
    return wxControl::GetLabelText(GetLabel());
}

void ThemedButton::UpdateMinSize()
{
    const wxString text = DisplayLabel();
    int text_w = 0;
    int text_h = 0;
    if (!text.empty()) {
        const wxFont font = theme_.BaseFont(*this);
        GetTextExtent(text, &text_w, &text_h, nullptr, nullptr, &font);
    }
    const wxSize padding = Theme::Dips(*this, wxSize(2 * theme_.button_pad_x, 2 * theme_.button_pad_y));
    const wxSize floor_size = Theme::Dips(*this, wxSize(theme_.min_control_size, theme_.min_control_size));
    SetMinSize(wxSize(std::max(text_w + padding.x, floor_size.x),
                      std::max(text_h + padding.y, floor_size.y)));
}

void ThemedButton::Render(wxGraphicsContext& gc, const wxSize& size)
{
    const ControlState st = state_.state();

    std::uint32_t surface = theme_.surface_raised;
    switch (st) {
    case ControlState::kPressed:
        surface = theme_.Pressed(theme_.surface_raised);
        break;
    case ControlState::kHover:
        surface = theme_.Hover(theme_.surface_raised);
        break;
    case ControlState::kDisabled:
        surface = theme_.DisabledSurface(theme_.surface_raised);
        break;
    case ControlState::kNormal:
        break;
    }
    const std::uint32_t border = st == ControlState::kHover ? theme_.BorderHover() : theme_.border;

    // Fondo completo: el buffer no se auto-inicializa.
    gc.SetBrush(Theme::Brush(theme_.window_bg));
    gc.SetPen(*wxTRANSPARENT_PEN);
    gc.DrawRectangle(0, 0, size.x, size.y);

    const double radius = Theme::Dips(*this, theme_.radius_control);
    gc.SetBrush(Theme::Brush(surface));
    gc.SetPen(Theme::Pen(border, theme_.border_width, *this));
    gc.DrawRoundedRectangle(0, 0, size.x, size.y, radius);

    // Anillo de foco inset para no salir del cuerpo (solo con foco y activo).
    if (HasFocus() && st != ControlState::kDisabled) {
        const double inset = Theme::Dips(*this, theme_.focus_width);
        gc.SetBrush(*wxTRANSPARENT_BRUSH);
        gc.SetPen(Theme::Pen(theme_.accent, theme_.focus_width, *this));
        gc.DrawRoundedRectangle(inset, inset, size.x - 2.0 * inset, size.y - 2.0 * inset,
                                std::max(0.0, radius - inset));
    }

    // Texto centrado; los mnemónicos (&) se pintan sin el ampersand.
    const wxString text = DisplayLabel();
    if (!text.empty()) {
        const std::uint32_t text_color = st == ControlState::kDisabled
                                             ? theme_.DisabledText(theme_.text_primary)
                                             : theme_.text_primary;
        gc.SetFont(theme_.BaseFont(*this), Theme::Color(text_color));
        double text_w = 0.0;
        double text_h = 0.0;
        gc.GetTextExtent(text, &text_w, &text_h);
        gc.DrawText(text, (size.x - text_w) / 2.0, (size.y - text_h) / 2.0);
    }
}

} // namespace ohs::ui
