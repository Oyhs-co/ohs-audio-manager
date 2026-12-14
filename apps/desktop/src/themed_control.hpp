#pragma once

#include "theme.hpp"
#include "themed_state.hpp"

#include <wx/graphics.h>
#include <wx/wx.h>

namespace ohs::ui {

// VS-08.2: base de los controles personalizados de la superficie DJ. Separa
// modelo/valor (valor normalizado [0,1] con clamp de themed_state.hpp), estado
// interactivo (InteractiveState), entrada (ratón con captura + teclado) y
// render (Render virtual con wxGraphicsContext sobre doble buffer siempre).
// Sin lógica de negocio: los derivados mapean su geometría y emiten sus
// eventos wx estándar (wxEVT_BUTTON/wxEVT_SLIDER...) para que los paneles
// migren sin cambiar sus Bind.
//
// Contrato de coordenadas: GetClientSize y las posiciones de los eventos
// comparten el mismo espacio; las métricas del tema son px lógicos y pasan
// por Theme::Dips (FromDIP) en render y hit-test.
//
// Accesibilidad (VS-08.3): wxUSE_ACCESSIBILITY está a 1 en el build MSVC de
// 3.3.4 (setup.h de _deps), así que cada ventana wx ya expone MSAA básico y
// los lectores leen el label/name nativo: SetAccessibleLabel es el gancho
// mínimo y no declaramos IAccessible propio (compila igual si un build futuro
// viene con wxUSE_ACCESSIBILITY 0). shortcut: sin roles/estados MSAA finos
// por control (wxAccessible), cuando el checklist de VS-08.3 los pida.
class ThemedControl : public wxPanel
{
public:
    ThemedControl(wxWindow* parent, wxWindowID id = wxID_ANY,
                  const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize,
                  const Theme& theme = kDefaultTheme, const wxString& name = wxPanelNameStr);

    // Repinta con el estado desactivado (SetEnabled limpia hover/pressed/armed).
    // Nota: wxWindow::Disable() no es virtual — no se puede sobreescribir;
    // quien quiera deshabilitar usa Enable(false).
    bool Enable(bool enable = true) override;

    // Valor normalizado [0,1]: NaN→0, fuera de rango→borde. No emite evento
    // (paridad con wxSlider::SetValue: los cambios programáticos son mudos).
    void SetValue(double value);
    [[nodiscard]] double Value() const noexcept { return value_; }

    // Nombre que anuncian los lectores de pantalla (label/name nativos); sirve
    // también como etiqueta de controles sin texto visible (medidor, waveform).
    void SetAccessibleLabel(const wxString& label);

    // Controles mudos (medidores): desactiva los handlers de ratón de la base
    // sin exponer sus nombres privados. Idempotente.
    void SetInteractive(bool interactive);

protected:
    const Theme& theme_;
    InteractiveState state_;

    // Activación válida (soltar el ratón dentro, o Space/Enter con foco): los
    // derivados emiten aquí su evento estándar.
    virtual void OnActivated() {}
    // Valor cambiado por interacción de usuario (los derivados emiten aquí).
    virtual void OnValueCommitted() {}
    // Botón izquierdo presionado (los sliders saltan al valor de la posición).
    virtual void OnMousePressed(const wxPoint&) {}
    // Arrastre con botón izquierdo y captura activos.
    virtual void OnMouseDragged(const wxPoint&) {}
    // Render puro: debe cubrir todo el cliente (el buffer no se inicializa).
    virtual void Render(wxGraphicsContext& gc, const wxSize& size) = 0;

    // Commit por interacción: clamp + repintado + OnValueCommitted (solo si
    // el valor cambió, como wxSlider).
    void CommitValue(double value);

    // Emite un evento de comando estándar con este control como origen: llega
    // a los Bind hechos sobre el control y propaga hacia los padres.
    void EmitCommandEvent(wxEventType type);

private:
    void OnPaint();
    void OnLeftDown(wxMouseEvent& event);
    void OnLeftUp(wxMouseEvent& event);
    void OnMotion(wxMouseEvent& event);
    void OnEnterWindow(wxMouseEvent& event);
    void OnLeaveWindow(wxMouseEvent& event);
    void OnCaptureLost(wxMouseCaptureLostEvent& event);
    void OnKeyDown(wxKeyEvent& event);
    void OnKeyUp(wxKeyEvent& event);
    void OnFocusChange(wxFocusEvent& event);

    [[nodiscard]] bool ClientContains(const wxPoint& pos) const;
    void ReleaseCaptureIfHeld();
    void BindMouseHandlers();
    void UnbindMouseHandlers();

    double value_ = 0.0;
    bool interactive_ = false;
    // Evita ReleaseMouse sin captura (wx lo permite, pero no es gratis).
    bool capturing_ = false;
    // Space/Enter presionado con foco: presiona al bajar y activa al soltar.
    bool key_activating_ = false;
};

} // namespace ohs::ui
