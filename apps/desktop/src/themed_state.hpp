#pragma once

// Lógica pura de los controles temáticos (VS-08.2): sin wxWidgets, testeable
// sin UI (tests/unit/themed_control_test.cpp). Aquí viven la máquina de
// estados interactivos y el mapeo de valor del futuro slider; el render y wx
// quedan fuera a propósito.

namespace ohs::ui {

// Estado visual de un control temático; deriva de enabled/hovered/pressed.
enum class ControlState
{
    kNormal,
    kHover,
    kPressed,
    kDisabled,
};

// Estado interactivo común (VS-08.3). `armed` marca que el botón izquierdo
// quedó presionado con captura activa: al salir del área con el botón pulsado,
// `pressed` se apaga pero `armed` persiste (comportamiento estándar de botón:
// soltar fuera no activa y reentrar lo vuelve a presionar).
struct InteractiveState
{
    bool enabled = true;
    bool hovered = false;
    bool pressed = false;
    bool armed = false;

    [[nodiscard]] ControlState state() const noexcept
    {
        if (!enabled) {
            return ControlState::kDisabled;
        }
        if (pressed) {
            return ControlState::kPressed;
        }
        if (hovered) {
            return ControlState::kHover;
        }
        return ControlState::kNormal;
    }

    // Transiciones: devuelven true si algo cambió (el control repinta).
    bool SetEnabled(bool on) noexcept
    {
        if (enabled == on) {
            return false;
        }
        enabled = on;
        if (!enabled) {
            hovered = false;
            pressed = false;
            armed = false;
        }
        return true;
    }

    // Ratón dentro/fuera del área: los eventos enter/leave y el motion se
    // reducen aquí (idempotente). Con captura activa re-deriva `pressed`
    // según `inside`.
    bool TrackHover(bool inside) noexcept
    {
        if (!enabled) {
            inside = false;
        }
        bool changed = hovered != inside;
        hovered = inside;
        if (armed) {
            changed |= pressed != inside;
            pressed = inside;
        }
        return changed;
    }

    bool Press() noexcept
    {
        if (!enabled || armed) {
            return false;
        }
        armed = true;
        hovered = true;
        pressed = true;
        return true;
    }

    // Pressed visual sin captura (teclado: Space presiona al bajar y activa
    // al soltar, como los botones nativos).
    bool SetPressed(bool on) noexcept
    {
        if (!enabled) {
            on = false;
        }
        if (pressed == on) {
            return false;
        }
        pressed = on;
        return true;
    }

    // Soltar el botón izquierdo: `inside` decide si cuenta como activación.
    [[nodiscard]] bool Release(bool inside) noexcept
    {
        const bool click = enabled && armed && inside;
        armed = false;
        pressed = false;
        hovered = inside && enabled;
        return click;
    }

    // Otro control robó la captura (wxEVT_MOUSE_CAPTURE_LOST): soltar sin
    // activar; el hover lo refrescará el siguiente evento de entrada.
    bool CancelCapture() noexcept
    {
        if (!armed) {
            return false;
        }
        armed = false;
        pressed = false;
        return true;
    }
};

// Valor normalizado [0,1] del futuro ThemedSlider (VS-08.5): clamp con
// saneado de no-finitos (NaN→0, ±inf→borde). Sin <cmath>: NaN falla toda
// comparación, así que `!(v > 0)` lo captura junto a los negativos.
[[nodiscard]] constexpr double ClampNormalized(double value) noexcept
{
    if (!(value > 0.0)) {
        return 0.0;
    }
    if (value > 1.0) {
        return 1.0;
    }
    return value;
}

} // namespace ohs::ui
