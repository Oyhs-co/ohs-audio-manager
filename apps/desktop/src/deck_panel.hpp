#pragma once

#include <ohs/app/playback_service.hpp>
#include <ohs/audio/wav_loader.hpp>
#include <ohs/dsp/three_band_eq.hpp>
#include <ohs/library/library_manager.hpp>

#include <wx/wx.h>

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

class wxFileConfig;

namespace ohs::ui {

class ThemedSlider;
class TransportButton;
class WaveformPanel;

// Superficie de un deck (VS-07.2): identidad (A/B), pista, estado, tiempos,
// BPM, transporte, EQ, cues y waveform propios. Solo enlaza widgets con los
// servicios (PlaybackService/LibraryManager); sin lógica de dominio aquí.
// VS-08.5 etapas 1/5/7/8: contenedor con tema, acento por deck, EQ y botones
// secundarios temáticos, y transporte temático con iconos.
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
    // Arranca los workers persistentes de waveform y BPM (VS-07.3/07.4).
    void StartWorkers();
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
    TransportButton* play_button_ = nullptr;
    TransportButton* pause_button_ = nullptr;
    TransportButton* stop_button_ = nullptr;
    wxTextCtrl* bpm_ctrl_ = nullptr;
    std::array<ThemedSlider*, ohs::dsp::ThreeBandEq::kBandCount> eq_sliders_{};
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
    // Carga síncrona: un hilo por petición; loading_ impide reasignarlo en marcha.
    std::optional<std::jthread> load_thread_;

    // Trabajo pendiente para los workers persistentes (cola de 1: siempre
    // queda solo el análisis más reciente).
    struct TrackJob
    {
        std::filesystem::path path;
        std::int64_t track_id{0};
    };

    // Workers de waveform/BPM (VS-07.3/07.4): un hilo por análisis vive mientras
    // el panel; reasignar el jthread hacía join en el hilo de UI y congelaba con
    // cambios rápidos de pista. La publicación (CallAfter) se descarta si la
    // pista analizada ya no es la cargada en el deck.
    std::mutex wave_mutex_;
    std::condition_variable_any wave_cv_;
    std::optional<TrackJob> wave_job_;
    std::mutex bpm_mutex_;
    std::condition_variable_any bpm_cv_;
    std::optional<TrackJob> bpm_job_;
    // Últimos en declararse: se destruyen primero y el join ocurre antes de
    // destruir el mutex y la cola que el worker usa.
    std::jthread waveform_worker_;
    std::jthread bpm_worker_;
};

} // namespace ohs::ui
