#include "waveform_panel.hpp"

#include <algorithm>

#include <wx/dcbuffer.h>

namespace ohs::ui {

WaveformPanel::WaveformPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL | wxFULL_REPAINT_ON_RESIZE)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    Bind(wxEVT_PAINT, [this](wxPaintEvent&) { OnPaint(); });
    SetBackgroundColour(*wxBLACK);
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

void WaveformPanel::OnPaint()
{
    wxBufferedPaintDC dc(this);
    const wxSize size = GetClientSize();
    dc.SetBackground(*wxBLACK_BRUSH);
    dc.Clear();

    dc.SetPen(wxPen(wxColour(70, 70, 70)));
    dc.DrawLine(0, size.y / 2, size.x, size.y / 2);
    if (buckets_.empty()) {
        return;
    }

    dc.SetPen(wxPen(wxColour(90, 170, 255), 1));
    const float half = static_cast<float>(size.y) / 2.0F;
    const float width = static_cast<float>(size.x);
    const size_t bucket_count = buckets_.size() / 2;
    for (size_t i = 0; i < bucket_count; ++i) {
        const float min_value = buckets_[i * 2];
        const float max_value = buckets_[i * 2 + 1];
        const int x = static_cast<int>(width * static_cast<float>(i) / static_cast<float>(bucket_count));
        dc.DrawLine(x, static_cast<int>(half - max_value * half),
                    x + 1, static_cast<int>(half - min_value * half));
    }

    // Playhead encima de la waveform; la x se deriva aquí del valor guardado y
    // del tamaño actual (sin cachear coordenadas: el resize repinta completo).
    if (playhead_ >= 0.0) {
        const int x = static_cast<int>(std::clamp(playhead_, 0.0, 1.0) * size.x);
        dc.SetPen(wxPen(wxColour(255, 230, 120), 2));
        dc.DrawLine(x, 0, x, size.y);
    }
}

} // namespace ohs::ui
