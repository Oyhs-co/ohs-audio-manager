#pragma once

#include "themed_button.hpp"

namespace ohs::ui {

// VS-08.5 etapa 8: botón de transporte con iconografía simple del tema
// (triángulo/barras/cuadrado con wxGraphicsContext). El cuerpo, los estados
// interactivos y el anillo de foco son los de ThemedButton; aquí solo se añade
// el glifo. Sin texto visible: el label con &mnemónico se conserva como nombre
// accesible y tooltip; la activación por teclado es la del botón base
// (foco + Space/Enter).
class TransportButton final : public ThemedButton
{
public:
    enum class Symbol
    {
        kPlay,
        kPause,
        kStop,
    };

    TransportButton(wxWindow* parent, Symbol symbol, const wxString& accessible_label,
                    wxWindowID id = wxID_ANY, const wxPoint& pos = wxDefaultPosition,
                    const wxSize& size = wxDefaultSize, const Theme& theme = kDefaultTheme);

    // Actualiza el nombre accesible; sin texto visible no afecta al tamaño.
    void SetLabel(const wxString& label) override;

    // Cambia el glifo (Pausar↔Reanudar) sin tocar el nombre accesible.
    void SetSymbol(Symbol symbol);

protected:
    void Render(wxGraphicsContext& gc, const wxSize& size) override;
    [[nodiscard]] wxString DisplayLabel() const override { return wxString(); }

private:
    Symbol symbol_;
};

} // namespace ohs::ui
