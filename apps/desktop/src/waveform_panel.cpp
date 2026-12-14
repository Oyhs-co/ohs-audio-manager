#include "waveform_panel.hpp"

#include <algorithm>
#include <memory>

#include <wx/dcbuffer.h>
#include <wx/graphics.h>

namespace ohs::ui {

WaveformPanel::WaveformPanel(wxWindow* parent, const DeckRole role)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL | wxFULL_REPAINT_ON_RESIZE)
    , role_(role)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    Bind(wxEVT_PAINT, [this](wxPaintEvent&) { OnPaint(); });
    // VS-07.3 (parcial): altura mínima + proporción > 0 en el sizer del deck;
    // sin ambas el sizer le daba altura casi nula y el panel quedaba invisible.
    SetMinSize(wxSize(64, 96));
}

void WaveformPanel::SetBuckets(std::vector<float> buckets)
{
    buckets_ = std::move(buckets);
    Refresh();
}

void WaveformPanel::SetPlayhead(double normalized)
{
    // Comparación exacta: el sondeo es de 50 ms y en pausa el valor no cambia,
    // así que solo hay repintado cuando la posición avanza o se muestra/oculta.
    if (normalized == playhead_) {
        return;
    }
    playhead_ = normalized;
    // shortcut: repintado completo en vez de RefreshRect (el panel es pequeño);
    // revisar si VS-08.4 mide repintados y la waveform crece.
    Refresh();
}

// VS-08.5 etapa 7: superficie del deck con el tema, barras con el acento del
// deck (tramo ya reproducido más intenso) y playhead en color de texto.
void WaveformPanel::OnPaint()
{
    wxAutoBufferedPaintDC dc(this);
    // El buffer no se auto-inicializa: bajo el render, la superficie del tema.
    dc.SetBackground(Theme::Brush(theme_.surface_bg));
    dc.Clear();

    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (gc == nullptr) {
        return;
    }
    const wxSize size = GetClientSize();
    const double half = size.y / 2.0;

    // Superficie con borde del tema + línea central (eje de amplitud cero).
    gc->SetBrush(*wxTRANSPARENT_BRUSH);
    gc->SetPen(Theme::Pen(theme_.border, theme_.border_width, *this));
    gc->DrawRoundedRectangle(0, 0, size.x, size.y, Theme::Dips(*this, theme_.radius_panel));
    gc->StrokeLine(0, half, size.x, half);

    if (!buckets_.empty()) {
        const std::uint32_t accent = theme_.Accent(role_);
        const std::uint32_t pending = Theme::Mix(accent, theme_.surface_bg, 0.5);
        const double play_x = playhead_ >= 0.0 ? std::clamp(playhead_, 0.0, 1.0) * size.x : -1.0;

        // Dos trazados (reproducido/pendiente): un FillPath por color en vez de
        // un DrawRectangle por cubo en cada repintado.
        wxGraphicsPath played_path = gc->CreatePath();
        wxGraphicsPath pending_path = gc->CreatePath();
        const size_t bucket_count = buckets_.size() / 2;
        const double bar_w = std::max(1.0, static_cast<double>(size.x) / static_cast<double>(bucket_count));
        for (size_t i = 0; i < bucket_count; ++i) {
            const float min_value = buckets_[i * 2];
            const float max_value = buckets_[i * 2 + 1];
            const double x = static_cast<double>(size.x) * static_cast<double>(i)
                             / static_cast<double>(bucket_count);
            auto& path = x + bar_w / 2.0 < play_x ? played_path : pending_path;
            path.AddRectangle(x, half - max_value * half, bar_w, (max_value - min_value) * half);
        }
        gc->SetPen(*wxTRANSPARENT_PEN);
        gc->SetBrush(Theme::Brush(pending));
        gc->FillPath(pending_path);
        gc->SetBrush(Theme::Brush(accent));
        gc->FillPath(played_path);
    }

    // Playhead encima de la waveform; la x se deriva aquí del valor guardado y
    // del tamaño actual (sin cachear coordenadas: el resize repinta completo).
    if (playhead_ >= 0.0) {
        const double x = std::clamp(playhead_, 0.0, 1.0) * size.x;
        gc->SetPen(Theme::Pen(theme_.text_primary, 2, *this));
        gc->StrokeLine(x, 0, x, size.y);
    }
}

} // namespace ohs::ui
