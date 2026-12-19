#pragma once

#include <wx/wx.h>

#include <cstdint>

namespace ohs::ui {

// Deck dueño de un control (VS-08.1): define el acento A/B; kNone usa el
// acento primario.
enum class DeckRole : int
{
    kNone = -1,
    kA = 0,
    kB = 1,
};

// VS-08.1: tema oscuro tipo DJ — única fuente de colores y métricas de la
// superficie DJ (referencias: claridad de VirtualDJ, organización de Ableton;
// paleta propia, sin recursos de terceros). Sin estado mutable: los datos son
// constexpr y las variantes interactivas (hover/pressed/disabled) se derivan
// con funciones (Mix), nunca con valores duplicados.
//
// Nota para los consumidores (VS-08.4): los pinceles/plumas se crean bajo
// demanda vía Brush()/Pen() en cada OnPaint; shortcut: construcción por
// repintado (objetos wx refcounted, barato a 50 ms), cachear por valor por
// control si VS-08.4 mide repintados caros — nunca un static mutable global
// (el tema no tiene singletons mutables).
struct Theme
{
    // --- Paleta (0xRRGGBB) --------------------------------------------------
    std::uint32_t window_bg = 0x14161A;      // fondo de ventana (casi negro azulado)
    std::uint32_t surface_bg = 0x1D2026;     // paneles y contenedores
    std::uint32_t surface_raised = 0x282C33; // controles elevados (botones, faders)
    std::uint32_t text_primary = 0xE8EAED;
    std::uint32_t text_secondary = 0x9AA0A6;
    std::uint32_t text_disabled = 0x5F6368;
    std::uint32_t accent = 0xE8A33D;         // ámbar: acción principal y anillo de foco
    std::uint32_t deck_a = 0x3D9BE9;         // deck A: azul
    std::uint32_t deck_b = 0xE8683A;         // deck B: naranja-rojo (distinguible del clip)
    std::uint32_t meter_low = 0x3FA34D;      // medidor: nivel bajo (verde)
    std::uint32_t meter_mid = 0xE0B530;      // medidor: nivel medio (amarillo)
    std::uint32_t meter_high = 0xD64545;     // medidor: nivel alto (rojo)
    std::uint32_t clip = 0xFF3B30;           // clip/peligro (más saturado que meter_high)
    std::uint32_t border = 0x3A3F46;

    // --- Tipografía (px lógicos; FromDIP los escala por ventana) ------------
    int text_size_small = 11;
    int text_size_base = 12;
    int text_size_large = 15;

    // --- Métricas (px lógicos) ----------------------------------------------
    int spacing_xs = 4; // escala de espaciado 4/8/12/16/24
    int spacing_s = 8;
    int spacing_m = 12;
    int spacing_l = 16;
    int spacing_xl = 24;
    int radius_control = 6;   // radio de borde de controles redondeados
    int radius_panel = 8;     // radio de borde de superficies
    int border_width = 1;
    int focus_width = 2;      // grosor del anillo de foco
    // Objetivo de clic ≥ 23 px lógicos (VS-08.3): altura mínima de control.
    int min_control_size = 23;
    int button_pad_x = 12;    // padding horizontal del botón
    int button_pad_y = 5;     // padding vertical del botón
    double meter_mid_point = 0.6; // frontera verde→amarillo del medidor

    // --- Derivadas centrales (contrato de Mix: t en [0,1]) ------------------
    // Mezcla lineal RGB; base de todas las variantes interactivas.
    [[nodiscard]] static constexpr std::uint32_t Mix(std::uint32_t a, std::uint32_t b, double t) noexcept
    {
        const auto channel = [t](std::uint32_t x, std::uint32_t y, std::uint32_t shift) {
            const double from = static_cast<double>((x >> shift) & 0xFFu);
            const double to = static_cast<double>((y >> shift) & 0xFFu);
            double mixed = from + (to - from) * t;
            mixed = mixed < 0.0 ? 0.0 : (mixed > 255.0 ? 255.0 : mixed);
            return static_cast<std::uint32_t>(mixed + 0.5) << shift;
        };
        return channel(a, b, 16) | channel(a, b, 8) | channel(a, b, 0);
    }

    [[nodiscard]] constexpr std::uint32_t Hover(std::uint32_t base) const noexcept
    {
        return Mix(base, 0xFFFFFF, 0.08);
    }

    [[nodiscard]] constexpr std::uint32_t Pressed(std::uint32_t base) const noexcept
    {
        return Mix(base, 0x000000, 0.25);
    }

    [[nodiscard]] constexpr std::uint32_t DisabledSurface(std::uint32_t base) const noexcept
    {
        return Mix(base, window_bg, 0.5);
    }

    [[nodiscard]] constexpr std::uint32_t DisabledText(std::uint32_t base) const noexcept
    {
        return Mix(base, text_disabled, 0.75);
    }

    [[nodiscard]] constexpr std::uint32_t BorderHover() const noexcept
    {
        return Mix(border, text_secondary, 0.5);
    }

    // Acento por deck; kNone → acento primario.
    [[nodiscard]] constexpr std::uint32_t Accent(DeckRole deck) const noexcept
    {
        switch (deck) {
        case DeckRole::kA:
            return deck_a;
        case DeckRole::kB:
            return deck_b;
        case DeckRole::kNone:
            break;
        }
        return accent;
    }

    // Color del medidor para un nivel [0,1]: verde→amarillo→rojo con la
    // frontera en meter_mid_point. NaN y niveles fuera de rango caen en los
    // extremos (sin UB en la conversión a entero).
    [[nodiscard]] constexpr std::uint32_t MeterColor(double level) const noexcept
    {
        if (!(level > 0.0)) {
            return meter_low; // NaN falla toda comparación; también cubre ≤ 0
        }
        if (level < meter_mid_point) {
            return Mix(meter_low, meter_mid, level / meter_mid_point);
        }
        if (level < 1.0) {
            return Mix(meter_mid, meter_high,
                       (level - meter_mid_point) / (1.0 - meter_mid_point));
        }
        return meter_high; // 1.0, > 1 e infinito
    }

    // --- Conversión a objetos wx (runtime; toda la paleta es 0xRRGGBB) ------
    [[nodiscard]] static wxColour Color(std::uint32_t rgb)
    {
        return {static_cast<std::uint8_t>((rgb >> 16) & 0xFFu),
                static_cast<std::uint8_t>((rgb >> 8) & 0xFFu),
                static_cast<std::uint8_t>(rgb & 0xFFu)};
    }

    [[nodiscard]] static wxBrush Brush(std::uint32_t rgb) { return wxBrush(Color(rgb)); }

    [[nodiscard]] static wxPen Pen(std::uint32_t rgb, int logical_width, const wxWindow& for_dip)
    {
        return wxPen(Color(rgb), for_dip.FromDIP(logical_width));
    }

    // Fuente de la familia del sistema con altura fija en px lógicos (DIP):
    // la conversión por ventana es la que hace el tamaño correcto por DPI.
    [[nodiscard]] static wxFont Font(int logical_px, const wxWindow& for_dip,
                                     wxFontWeight weight = wxFONTWEIGHT_NORMAL)
    {
        return wxFont(
            wxFontInfo(for_dip.FromDIP(logical_px)).Family(wxFONTFAMILY_SWISS).Weight(weight));
    }

    [[nodiscard]] wxFont BaseFont(const wxWindow& for_dip) const
    {
        return Font(text_size_base, for_dip);
    }

    // Helper DPI central: todo tamaño/radio/espaciado del tema pasa por aquí.
    [[nodiscard]] static int Dips(const wxWindow& window, int logical)
    {
        return window.FromDIP(logical);
    }

    [[nodiscard]] static wxSize Dips(const wxWindow& window, const wxSize& logical)
    {
        return window.FromDIP(logical);
    }
};

// Instancia única del tema (constexpr, inmutable): la reciben los renders y la
// usan los helpers libres. Una futura variante de tema es otro Theme, sin
// refactor.
inline constexpr Theme kDefaultTheme{};

// Aplica el rol de ventana (fondo window_bg + texto primario) a una ventana
// nativa. Los controles personalizados no la necesitan (se pintan en Render);
// es para ventanas/paneles nativos durante la migración (VS-08.5).
void ApplyTheme(wxWindow* window);

// Rol explícito: el llamante elige fondo y texto del tema (superficie, texto
// secundario...). Para paneles nativos con otro rol.
void ApplyTheme(wxWindow* window, std::uint32_t bg, std::uint32_t fg);

// Aplica el rol a una ventana y todos sus descendientes nativos (listas,
// textos, checkboxes...). Los ThemedControl se saltan: se dibujan ellos mismos.
// Llamar tras construir el árbol de controles; los acentos específicos se
// reaplican después si algún label los necesita.
void ApplyThemeTree(wxWindow* window, std::uint32_t bg, std::uint32_t fg);

} // namespace ohs::ui
