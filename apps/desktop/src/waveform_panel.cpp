#include "waveform_panel.hpp"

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
}

} // namespace ohs::ui
