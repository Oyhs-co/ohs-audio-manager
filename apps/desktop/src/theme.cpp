#include "theme.hpp"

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

} // namespace ohs::ui
