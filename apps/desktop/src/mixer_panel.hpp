#pragma once

#include <ohs/app/playback_service.hpp>

#include <wx/wx.h>

class wxFileConfig;

namespace ohs::ui {

// Columna central de la superficie DJ (VS-07.2): volumen master, faders A/B,
// crossfader, medidores L/R y cue, preescucha por deck y limitador. Solo enlaza
// widgets con PlaybackService; sin lógica de negocio.
class MixerPanel final : public wxPanel
{
public:
    MixerPanel(wxWindow* parent, ohs::app::PlaybackService& service, wxFileConfig& config);

    // Sondeo de telemetría (50 ms desde MainFrame): medidores con suavizado visual.
    void RefreshMeters();

    // Modo evento: oculta faders y crossfader; conserva volumen, medidores,
    // cue y limitador (VS-05.4).
    void SetEventMode(bool simplified);

private:
    void OnVolumeChanged();
    void OnFaderChanged(int deck_index, wxSlider* slider);
    void OnCrossfaderChanged();
    void OnCueChanged(int deck_index, wxCheckBox* checkbox);
    void OnLimiterChanged();

    ohs::app::PlaybackService& service_;
    wxFileConfig& config_;
    wxSlider* volume_slider_ = nullptr;
    wxStaticText* volume_label_ = nullptr;
    wxSlider* fader_a_ = nullptr;
    wxSlider* fader_b_ = nullptr;
    wxSlider* crossfader_ = nullptr;
    wxCheckBox* cue_a_ = nullptr;
    wxCheckBox* cue_b_ = nullptr;
    wxGauge* level_left_ = nullptr;
    wxGauge* level_right_ = nullptr;
    wxGauge* cue_level_left_ = nullptr;
    wxGauge* cue_level_right_ = nullptr;
    wxStaticText* clip_label_ = nullptr;
    bool clip_active_ = false; // evita reescribir el label en cada sondeo de 50 ms
    wxCheckBox* limiter_ = nullptr;
    wxBoxSizer* faders_section_ = nullptr; // faders + crossfader; oculto en modo evento
};

} // namespace ohs::ui
