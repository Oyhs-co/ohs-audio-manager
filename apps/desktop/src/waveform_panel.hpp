#pragma once

#include "theme.hpp"

#include <wx/wx.h>

#include <vector>

namespace ohs::ui {

// Vista de la waveform de un deck (VS-03.5): dibuja pares [min,max] por cubo
// alrededor del eje central. Un panel por deck (VS-07.2); el rol (A/B) elige
// el acento del tema (VS-08.5 etapa 7). No interactiva: sin zoom/seek.
class WaveformPanel final : public wxPanel
{
public:
    explicit WaveformPanel(wxWindow* parent, DeckRole role = DeckRole::kNone);

    void SetBuckets(std::vector<float> buckets);

    // Posición de reproducción normalizada [0,1]; un valor < 0 oculta el playhead.
    void SetPlayhead(double normalized);

private:
    void OnPaint();

    const Theme& theme_ = kDefaultTheme;
    DeckRole role_;
    std::vector<float> buckets_; // pares [min,max]
    double playhead_{-1.0};
};

} // namespace ohs::ui
