#pragma once

#include "themed_control.hpp"

namespace ohs::ui {

// VS-08.3: botón redondeado del tema, referencia completa de la infraestructura.
// Comportamiento de ratón idéntico a wxButton: presionar, salir del área lo
// des-presiona, reentrar con el botón pulsado lo vuelve a presionar, y soltar
// dentro activa (soltar fuera cancela). Space/Enter con foco activan al soltar.
// Emite wxEVT_BUTTON estándar, así que los paneles migran sin cambiar sus Bind.
// No `final`: TransportButton es una especialización legítima (VS-08.5, etapa 8).
class ThemedButton : public ThemedControl
{
public:
    ThemedButton(wxWindow* parent, const wxString& label, wxWindowID id = wxID_ANY,
                 const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize,
                 const Theme& theme = kDefaultTheme);

    // Actualiza texto visible, nombre accesible y tamaño mínimo.
    void SetLabel(const wxString& label) override;

protected:
    void OnActivated() override;
    void Render(wxGraphicsContext& gc, const wxSize& size) override;

    // Texto visible; TransportButton lo anula para dibujar solo el glifo y
    // conservar el nombre accesible sin pintarlo encima del icono.
    [[nodiscard]] virtual wxString DisplayLabel() const;

private:
    // Texto + padding del tema, con piso en min_control_size (objetivo de clic).
    void UpdateMinSize();
};

} // namespace ohs::ui
