#pragma once

#include "themed_control.hpp"

namespace ohs::ui {

// VS-08.5 etapa 3: slider del tema, horizontal o vertical, con valor [0,1] (la
// conversión a ganancia/porcentaje la hace el panel). Render con
// wxGraphicsContext: pista redondeada + thumb circular con los estados
// hover/pressed/disabled del tema y anillo de foco.
//
// Interacción (VS-08.3) heredada de ThemedControl: presionar salta al valor de
// la posición, el arrastre con captura confirma (CommitValue) y cada cambio emite
// wxEVT_SLIDER, así que los paneles siguen leyendo GetValue() y Bind(wxEVT_SLIDER)
// sin cambios de semántica. Teclado: ←→/↑↓ mueven el valor (paso 0.05),
// Home/End van a los extremos; Tab/Space/Enter quedan en el fallback de la base.
// No `final`: Crossfader es una especialización legítima (VS-08.5, etapa 4).
class ThemedSlider : public ThemedControl
{
public:
    enum class Orientation
    {
        kHorizontal,
        kVertical,
    };

    ThemedSlider(wxWindow* parent, Orientation orientation = Orientation::kHorizontal,
                 wxWindowID id = wxID_ANY, const wxPoint& pos = wxDefaultPosition,
                 const wxSize& size = wxDefaultSize, const Theme& theme = kDefaultTheme,
                 DeckRole accent = DeckRole::kNone);

    // Paridad con wxSlider: los paneles migrados siguen leyendo GetValue()
    // (ahora en [0,1] en vez de un entero del rango).
    [[nodiscard]] double GetValue() const noexcept { return Value(); }

protected:
    void OnMousePressed(const wxPoint& pos) override;
    void OnMouseDragged(const wxPoint& pos) override;
    void OnValueCommitted() override;
    void Render(wxGraphicsContext& gc, const wxSize& size) override;

private:
    void OnKeyDown(wxKeyEvent& event);

    // Valor [0,1] que corresponde a una posición del cliente (proyectada al eje
    // del slider; el perpendicular se ignora).
    [[nodiscard]] double ValueFromPos(const wxPoint& pos) const;

    Orientation orientation_;
    DeckRole accent_; // color del thumb (faders A/B usan el acento del deck)
};

} // namespace ohs::ui
