#include "themed_control.hpp"

#include <memory>

#include <wx/dcbuffer.h>

#ifdef __WXMSW__
#include <wx/msw/wrapwin.h>
#endif

namespace ohs::ui {

ThemedControl::ThemedControl(wxWindow* parent, wxWindowID id, const wxPoint& pos,
                             const wxSize& size, const Theme& theme, const wxString& name)
    : wxPanel(parent, id, pos, size, wxWANTS_CHARS, name)
    , theme_(theme)
{
    // Fondo pintado por Render sobre el buffer (lo exige wxBG_STYLE_PAINT).
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetCanFocus(true);

    // Tamaño mínimo del tema ya convertido a píxeles (identidad sin DPI alto).
    SetMinSize(Theme::Dips(*this, wxSize(theme.min_control_size, theme.min_control_size)));

#ifdef __WXMSW__
    // Tab-stop post-creación: wxControl solo añade WS_TABSTOP durante su
    // creación y esta clase deriva de wxPanel (que nunca lo recibe); el estilo
    // se consulta en cada navegación, no se cachea, así que basta con fijarlo.
    if (HWND hwnd = GetHWND()) {
        ::SetWindowLongPtr(hwnd, GWL_STYLE, ::GetWindowLongPtr(hwnd, GWL_STYLE) | WS_TABSTOP);
    }
#endif

    Bind(wxEVT_PAINT, [this](wxPaintEvent&) { OnPaint(); });
    BindMouseHandlers();
    interactive_ = true;
    Bind(wxEVT_MOUSE_CAPTURE_LOST, &ThemedControl::OnCaptureLost, this);
    Bind(wxEVT_SET_FOCUS, &ThemedControl::OnFocusChange, this);
    Bind(wxEVT_KILL_FOCUS, &ThemedControl::OnFocusChange, this);
    Bind(wxEVT_KEY_DOWN, &ThemedControl::OnKeyDown, this);
    Bind(wxEVT_KEY_UP, &ThemedControl::OnKeyUp, this);
}

void ThemedControl::SetInteractive(bool interactive)
{
    if (interactive == interactive_) {
        return; // idempotente: medidores mudos y controles normales no repiten binds
    }
    if (interactive) {
        BindMouseHandlers();
    } else {
        ReleaseCaptureIfHeld();
        UnbindMouseHandlers();
    }
    interactive_ = interactive;
}

void ThemedControl::BindMouseHandlers()
{
    Bind(wxEVT_LEFT_DOWN, &ThemedControl::OnLeftDown, this);
    Bind(wxEVT_LEFT_UP, &ThemedControl::OnLeftUp, this);
    Bind(wxEVT_MOTION, &ThemedControl::OnMotion, this);
    Bind(wxEVT_ENTER_WINDOW, &ThemedControl::OnEnterWindow, this);
    Bind(wxEVT_LEAVE_WINDOW, &ThemedControl::OnLeaveWindow, this);
}

void ThemedControl::UnbindMouseHandlers()
{
    Unbind(wxEVT_LEFT_DOWN, &ThemedControl::OnLeftDown, this);
    Unbind(wxEVT_LEFT_UP, &ThemedControl::OnLeftUp, this);
    Unbind(wxEVT_MOTION, &ThemedControl::OnMotion, this);
    Unbind(wxEVT_ENTER_WINDOW, &ThemedControl::OnEnterWindow, this);
    Unbind(wxEVT_LEAVE_WINDOW, &ThemedControl::OnLeaveWindow, this);
}

bool ThemedControl::Enable(bool enable)
{
    const bool changed = wxPanel::Enable(enable);
    if (changed && state_.SetEnabled(enable)) {
        Refresh();
    }
    return changed;
}

void ThemedControl::SetValue(double value)
{
    const double clamped = ClampNormalized(value);
    if (clamped == value_) {
        return;
    }
    value_ = clamped;
    Refresh();
}

void ThemedControl::CommitValue(double value)
{
    const double previous = value_;
    SetValue(value);
    if (value_ != previous) {
        OnValueCommitted();
    }
}

void ThemedControl::SetAccessibleLabel(const wxString& label)
{
    // Llamada no virtual: ThemedButton sobreescribe SetLabel y aquí solo hace
    // falta el efecto (nombre nativo para lectores + label de respaldo).
    wxWindow::SetLabel(label);
    SetName(label);
}

void ThemedControl::EmitCommandEvent(wxEventType type)
{
    wxCommandEvent event(type, GetId());
    event.SetEventObject(this);
    ProcessWindowEvent(event);
}

void ThemedControl::OnPaint()
{
    // Doble buffer siempre: wxAutoBufferedPaintDC es wxBufferedPaintDC en MSW
    // (sin buffering nativo) y wxPaintDC en GTK (ya lo hace el toolkit).
    wxAutoBufferedPaintDC dc(this);
    // El buffer no se auto-inicializa: bajo el render, el fondo del tema.
    dc.SetBackground(Theme::Brush(theme_.window_bg));
    dc.Clear();

    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (gc == nullptr) {
        return;
    }
    Render(*gc, GetClientSize());
}

void ThemedControl::OnLeftDown(wxMouseEvent& event)
{
    if (!IsEnabled()) {
        event.Skip();
        return;
    }
    SetFocus();
    if (state_.Press()) {
        Refresh();
    }
    if (!capturing_) {
        CaptureMouse();
        capturing_ = true;
    }
    OnMousePressed(event.GetPosition());
}

void ThemedControl::OnLeftUp(wxMouseEvent& event)
{
    // Convención de botón wx: soltar dentro activa; fuera cancela (ya se
    // des-presionó en TrackHover al salir).
    const bool inside = ClientContains(event.GetPosition());
    ReleaseCaptureIfHeld();
    if (state_.Release(inside)) {
        OnActivated();
    }
    Refresh();
}

void ThemedControl::OnMotion(wxMouseEvent& event)
{
    const bool inside = ClientContains(event.GetPosition());
    if (state_.TrackHover(inside)) {
        Refresh();
    }
    // armed solo está activo con botón izquierdo y captura nuestros.
    if (state_.armed) {
        OnMouseDragged(event.GetPosition());
    }
}

void ThemedControl::OnEnterWindow(wxMouseEvent&)
{
    if (state_.TrackHover(true)) {
        Refresh();
    }
}

void ThemedControl::OnLeaveWindow(wxMouseEvent&)
{
    if (state_.TrackHover(false)) {
        Refresh();
    }
}

void ThemedControl::OnCaptureLost(wxMouseCaptureLostEvent&)
{
    capturing_ = false;
    if (state_.CancelCapture()) {
        Refresh();
    }
}

void ThemedControl::OnKeyDown(wxKeyEvent& event)
{
    if (!IsEnabled()) {
        event.Skip();
        return;
    }
    const int key = event.GetKeyCode();
    if (key == WXK_SPACE || key == WXK_RETURN) {
        // Visual presionado al bajar; la activación ocurre al soltar (paridad
        // con los botones nativos). key_activating_ evita repetir en auto-repeat.
        key_activating_ = state_.SetPressed(true);
        if (key_activating_) {
            Refresh();
        }
        return;
    }
    if (key == WXK_TAB) {
        // Con wxWANTS_CHARS recibimos Tab nosotros: derivamos la navegación
        // como hacen los controles wx (IsFromTab() es un método, no un flag).
        Navigate(event.ShiftDown() ? wxNavigationKeyEvent::IsBackward
                                   : wxNavigationKeyEvent::IsForward);
        return;
    }
    // Flechas y demás: los derivados las consumen en su propio KEY_DOWN.
    event.Skip();
}

void ThemedControl::OnKeyUp(wxKeyEvent& event)
{
    const int key = event.GetKeyCode();
    if (key_activating_ && (key == WXK_SPACE || key == WXK_RETURN)) {
        key_activating_ = false;
        state_.SetPressed(false);
        if (IsEnabled()) {
            OnActivated();
        }
        Refresh();
        return;
    }
    event.Skip();
}

void ThemedControl::OnFocusChange(wxFocusEvent&) { Refresh(); } // anillo de foco entra/sale

bool ThemedControl::ClientContains(const wxPoint& pos) const
{
    return wxRect(GetClientSize()).Contains(pos);
}

void ThemedControl::ReleaseCaptureIfHeld()
{
    if (capturing_) {
        // Antes de liberar: el capture-lost solo llega si el sistema roba la
        // captura, no cuando la soltamos nosotros.
        capturing_ = false;
        ReleaseMouse();
    }
}

} // namespace ohs::ui
