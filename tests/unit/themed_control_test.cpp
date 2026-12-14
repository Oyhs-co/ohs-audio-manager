#include "themed_state.hpp"

#include <gtest/gtest.h>
#include <limits>

// VS-08.2/08.3: pruebas de la lógica pura de los controles temáticos (sin wx).
// El render y los eventos quedan cubiertos por los manuales del checklist.

namespace {

using ohs::ui::ClampNormalized;
using ohs::ui::ControlState;
using ohs::ui::InteractiveState;

TEST(ThemedState, DerivaEstadoPorPrioridad)
{
    InteractiveState s;
    EXPECT_EQ(s.state(), ControlState::kNormal);
    s.hovered = true;
    EXPECT_EQ(s.state(), ControlState::kHover);
    s.pressed = true;
    EXPECT_EQ(s.state(), ControlState::kPressed);
    s.enabled = false;
    EXPECT_EQ(s.state(), ControlState::kDisabled);
}

TEST(ThemedState, SetEnabledLimpiaTransitorios)
{
    InteractiveState s;
    s.Press();
    EXPECT_TRUE(s.SetEnabled(false));
    EXPECT_EQ(s.state(), ControlState::kDisabled);
    EXPECT_FALSE(s.hovered);
    EXPECT_FALSE(s.pressed);
    EXPECT_FALSE(s.armed);
    // Idempotente: sin cambio no hay repintado.
    EXPECT_FALSE(s.SetEnabled(false));
    EXPECT_TRUE(s.SetEnabled(true));
    EXPECT_EQ(s.state(), ControlState::kNormal);
}

TEST(ThemedState, DisabledIgnoraEntrada)
{
    InteractiveState s;
    EXPECT_TRUE(s.SetEnabled(false));
    EXPECT_FALSE(s.Press());
    EXPECT_FALSE(s.SetPressed(true));
    EXPECT_FALSE(s.TrackHover(true));
    EXPECT_FALSE(s.Release(true));
    EXPECT_EQ(s.state(), ControlState::kDisabled);
}

TEST(ThemedState, ClickValidoActiva)
{
    InteractiveState s;
    EXPECT_TRUE(s.Press());
    EXPECT_EQ(s.state(), ControlState::kPressed);
    EXPECT_TRUE(s.Release(true));
    // El ratón sigue dentro tras el click: queda hover, no armed.
    EXPECT_EQ(s.state(), ControlState::kHover);
    EXPECT_FALSE(s.armed);
    // Segunda release sin press previo no vuelve a activar.
    EXPECT_FALSE(s.Release(true));
}

TEST(ThemedState, SoltarFueraNoActiva)
{
    InteractiveState s;
    s.Press();
    // Salir del área con el botón pulsado des-presiona pero mantiene armed.
    EXPECT_TRUE(s.TrackHover(false));
    EXPECT_FALSE(s.pressed);
    EXPECT_TRUE(s.armed);
    EXPECT_EQ(s.state(), ControlState::kNormal);
    EXPECT_FALSE(s.Release(false));
}

TEST(ThemedState, ReentradaRepresiona)
{
    InteractiveState s;
    s.Press();
    s.TrackHover(false);
    EXPECT_TRUE(s.TrackHover(true));
    EXPECT_TRUE(s.pressed);
    EXPECT_EQ(s.state(), ControlState::kPressed);
    EXPECT_TRUE(s.Release(true));
}

TEST(ThemedState, CapturaPerdidaCancela)
{
    InteractiveState s;
    s.Press();
    EXPECT_TRUE(s.CancelCapture());
    EXPECT_FALSE(s.armed);
    // La captura perdida nunca activa, ni siquiera soltando dentro.
    EXPECT_FALSE(s.Release(true));
    EXPECT_FALSE(s.CancelCapture());
}

TEST(ThemedState, TecladoPresionaSinArmar)
{
    InteractiveState s;
    EXPECT_TRUE(s.SetPressed(true));
    EXPECT_EQ(s.state(), ControlState::kPressed);
    EXPECT_FALSE(s.armed);
    EXPECT_TRUE(s.SetPressed(false));
    EXPECT_EQ(s.state(), ControlState::kNormal);
    // Sin armed nunca hubo captura: Release no activa.
    EXPECT_FALSE(s.Release(true));
    // Idempotente para el repintado.
    EXPECT_FALSE(s.SetPressed(false));
}

TEST(ThemedState, TrackHoverIdempotente)
{
    InteractiveState s;
    EXPECT_TRUE(s.TrackHover(true));
    EXPECT_FALSE(s.TrackHover(true));
    EXPECT_TRUE(s.TrackHover(false));
    EXPECT_FALSE(s.TrackHover(false));
}

TEST(ClampNormalized, SaneaNoFinitosYBordes)
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(ClampNormalized(nan), 0.0);
    EXPECT_EQ(ClampNormalized(-std::numeric_limits<double>::infinity()), 0.0);
    EXPECT_EQ(ClampNormalized(-0.5), 0.0);
    EXPECT_EQ(ClampNormalized(0.0), 0.0);
    EXPECT_EQ(ClampNormalized(0.25), 0.25);
    EXPECT_EQ(ClampNormalized(1.0), 1.0);
    EXPECT_EQ(ClampNormalized(1.5), 1.0);
    EXPECT_EQ(ClampNormalized(std::numeric_limits<double>::infinity()), 1.0);
}

} // namespace
