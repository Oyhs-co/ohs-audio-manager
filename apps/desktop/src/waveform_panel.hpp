#pragma once

#include <wx/wx.h>

#include <vector>

namespace ohs::ui {

// Vista de la waveform de un deck (VS-03.5): dibuja pares [min,max] por cubo
// alrededor del eje central. Un panel por deck (VS-07.2).
class WaveformPanel final : public wxPanel
{
public:
    explicit WaveformPanel(wxWindow* parent);

    void SetBuckets(std::vector<float> buckets);

private:
    void OnPaint();

    std::vector<float> buckets_; // pares [min,max]
};

} // namespace ohs::ui
