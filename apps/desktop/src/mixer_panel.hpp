#pragma once

#include <ohs/app/playback_service.hpp>

#include <wx/wx.h>

class wxFileConfig;

namespace ohs::ui {

class Crossfader;
class LevelMeter;
class ThemedSlider;

// Columna central de la superficie DJ (VS-07.2): volumen master, faders A/B,
// crossfader, medidores L/R y cue, preescucha por deck y limitador. Solo enlaza
// widgets con PlaybackService; sin lógica de negocio.
// VS-08.5 etapas 3/4/6: sliders, crossfader y medidores son controles temáticos
// (los medidores, verticales). El EQ NO vive aquí: es de DeckPanel (etapa 5).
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
    void OnFaderChanged(int deck_index, ThemedSlider* slider);
    void OnCrossfaderChanged();
    void OnCueChanged(int deck_index, wxCheckBox* checkbox);
    void OnLimiterChanged();

    ohs::app::PlaybackService& service_;
    wxFileConfig& config_;
    ThemedSlider* volume_slider_ = nullptr;
    wxStaticText* volume_label_ = nullptr;
    ThemedSlider* fader_a_ = nullptr;
    ThemedSlider* fader_b_ = nullptr;
    Crossfader* crossfader_ = nullptr;
    wxCheckBox* cue_a_ = nullptr;
    wxCheckBox* cue_b_ = nullptr;
    LevelMeter* level_left_ = nullptr;
    LevelMeter* level_right_ = nullptr;
    LevelMeter* cue_level_left_ = nullptr;
    LevelMeter* cue_level_right_ = nullptr;
    wxStaticText* clip_label_ = nullptr;
    bool clip_active_ = false; // evita reescribir el label en cada sondeo de 50 ms
    wxCheckBox* limiter_ = nullptr;
    wxBoxSizer* faders_section_ = nullptr; // faders + crossfader; oculto en modo evento
};

} // namespace ohs::ui
