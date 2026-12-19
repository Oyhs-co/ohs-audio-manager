#include "theme.hpp"

#include "themed_control.hpp"

namespace ohs::ui {

void ApplyTheme(wxWindow* window)
{
    ApplyTheme(window, kDefaultTheme.window_bg, kDefaultTheme.text_primary);
}

void ApplyTheme(wxWindow* window, std::uint32_t bg, std::uint32_t fg)
{
    if (window == nullptr) {
        return;
    }
    window->SetBackgroundColour(Theme::Color(bg));
    window->SetForegroundColour(Theme::Color(fg));
}

void ApplyThemeTree(wxWindow* window, const std::uint32_t bg, const std::uint32_t fg)
{
    if (window == nullptr) {
        return;
    }
    ApplyTheme(window, bg, fg);
    window->SetFont(kDefaultTheme.BaseFont(*window));
    for (auto* child : window->GetChildren()) {
        if (dynamic_cast<ThemedControl*>(child) != nullptr) {
            continue; // los controles personalizados se dibujan con su Render
        }
        ApplyThemeTree(child, bg, fg);
    }
}

} // namespace ohs::ui
