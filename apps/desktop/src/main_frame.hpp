#pragma once

#include <ohs/app/lighting_service.hpp>
#include <ohs/app/playback_service.hpp>
#include <ohs/audio/audio_engine.hpp>
#include <ohs/library/library_manager.hpp>
#include <ohs/midi/midi_engine.hpp>

#include <wx/wx.h>

#include <filesystem>
#include <vector>

class wxFileConfig;
class wxNotebook;

namespace ohs::ui {

class DeckPanel;
class LightingPanel;
class LibraryPanel;
class MixerPanel;
class PlaylistPanel;

// Composición de la ventana principal (VS-07.5): crea los paneles y sizers,
// gestiona el timer de telemetría, los dispositivos de audio, la captura MIDI
// y el modo evento. Sin lógica de dominio: solo enlace UI ↔ servicios.
class MainFrame final : public wxFrame
{
public:
    MainFrame(ohs::audio::AudioEngine& engine, ohs::app::PlaybackService& service,
              ohs::library::LibraryManager& library, ohs::midi::MidiEngine& midi,
              std::filesystem::path mapping_path, wxFileConfig& config, bool selection_fell_back,
              ohs::app::LightingService& lighting);

private:
    [[nodiscard]] wxPanel* BuildDeviceSection(wxWindow* parent);
    void PollPlaybackStatus();
    void RefreshDevices();
    void UseSelectedDevice();
    [[nodiscard]] wxString DeviceStatusText() const;
    void UpdateDeviceStatus(bool fell_back);
    void SetTransientStatus(const wxString& message);
    void RefreshStatusBar();
    void ApplyEventMode(bool simplified);
    void OnCloseWindow(wxCloseEvent& event);
    void ExecuteMidiCommand(const ohs::midi::MidiCommand& command);
    void OnExportMapping();
    void OnImportMapping();

    ohs::audio::AudioEngine& engine_;
    ohs::app::PlaybackService& service_;
    ohs::library::LibraryManager& library_;
    ohs::midi::MidiEngine& midi_;
    std::filesystem::path mapping_path_;
    wxFileConfig& config_;
    ohs::app::LightingService& lighting_;

    DeckPanel* deck_a_ = nullptr;
    DeckPanel* deck_b_ = nullptr;
    MixerPanel* mixer_ = nullptr;
    LibraryPanel* library_panel_ = nullptr;
    PlaylistPanel* playlist_panel_ = nullptr;
    LightingPanel* lighting_panel_ = nullptr;

    wxCheckBox* event_mode_checkbox_ = nullptr;
    wxBoxSizer* root_sizer_ = nullptr;
    wxNotebook* bottom_notebook_ = nullptr;
    wxBoxSizer* device_section_ = nullptr;
    bool secondary_pages_hidden_ = false;
    wxListBox* device_list_ = nullptr;
    std::vector<ohs::audio::AudioDeviceInfo> devices_;
    wxStaticText* status_label_ = nullptr;
    wxString transient_status_;
    bool device_lost_handled_ = false;
    bool device_fell_back_ = false;
    wxTimer status_timer_;
};

} // namespace ohs::ui
