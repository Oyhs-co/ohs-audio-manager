#pragma once

#include <ohs/app/playback_service.hpp>
#include <ohs/audio/wav_loader.hpp>
#include <ohs/dsp/three_band_eq.hpp>
#include <ohs/library/library_manager.hpp>

#include <wx/wx.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <thread>
#include <vector>

class wxFileConfig;

namespace ohs::ui {

class WaveformPanel;

// Superficie de un deck (VS-07.2): identidad (A/B), pista, estado, tiempos,
// BPM, transporte, EQ, cues y waveform propios. Solo enlaza widgets con los
// servicios (PlaybackService/LibraryManager); sin lógica de dominio aquí.
class DeckPanel final : public wxPanel
{
public:
    DeckPanel(wxWindow* parent, ohs::app::PlaybackService& service, ohs::library::LibraryManager& library,
              wxFileConfig& config, int deck_index);

    // Sondeo de telemetría (50 ms desde MainFrame): estado, tiempos y botones.
    void RefreshStatus();

    // Carga asíncrona de una pista en este deck (worker + CallAfter).
    void LoadTrack(std::filesystem::path path, wxString display_name);

    // Modo evento (VS-05.4): oculta lo avanzado; conserva pista/estado/tiempos/transporte.
    void SetEventMode(bool simplified);

private:
    void BuildUi();
    void OnFileLoaded(const wxString& name, std::expected<void, ohs::audio::LoadError>&& result);
    void OnPlay();
    void OnPauseOrResume();
    void OnStop();
    void OnEqChanged(int band);
    void EnsureWaveform();
    void UpdateWaveform();
    void EnsureBpm();
    void OnSetBpm();
    void RefreshCueList();
    void OnMarkCue();
    void OnMarkLoop();
    [[nodiscard]] char Letter() const noexcept;

    ohs::app::PlaybackService& service_;
    ohs::library::LibraryManager& library_;
    wxFileConfig& config_;
    int deck_index_;

    wxStaticText* track_label_ = nullptr;
    wxStaticText* status_label_ = nullptr;
    wxStaticText* time_label_ = nullptr;
    wxButton* play_button_ = nullptr;
    wxButton* pause_button_ = nullptr;
    wxButton* stop_button_ = nullptr;
    wxTextCtrl* bpm_ctrl_ = nullptr;
    std::array<wxSlider*, ohs::dsp::ThreeBandEq::kBandCount> eq_sliders_{};
    wxListBox* cue_list_ = nullptr;
    std::optional<std::int64_t> cue_track_id_;
    WaveformPanel* waveform_ = nullptr;
    std::optional<std::vector<float>> waveform_data_;

    // Secciones que el modo evento oculta (referencias nombradas, no índices).
    wxBoxSizer* content_ = nullptr;
    wxBoxSizer* bpm_row_ = nullptr;
    wxBoxSizer* eq_row_ = nullptr;
    wxBoxSizer* cues_section_ = nullptr;

    std::atomic_bool loading_{false};
    // Últimos: workers de este deck; la destrucción del panel los espera (join).
    std::optional<std::jthread> load_thread_;
    std::optional<std::jthread> waveform_thread_;
    std::optional<std::jthread> bpm_thread_;
};

} // namespace ohs::ui
