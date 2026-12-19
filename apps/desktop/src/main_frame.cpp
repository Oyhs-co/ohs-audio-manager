#include "main_frame.hpp"

#include "app_logger.hpp"
#include "deck_panel.hpp"
#include "library_panel.hpp"
#include "lighting_panel.hpp"
#include "mixer_panel.hpp"
#include "playlist_panel.hpp"

#include <wx/notebook.h>
#include "theme.hpp"
#include "themed_button.hpp"

#include <wx/fileconf.h>

#include <ohs/version.hpp>

#include <algorithm>
#include <utility>

namespace ohs::ui {

MainFrame::MainFrame(ohs::audio::AudioEngine& engine, ohs::app::PlaybackService& service,
                     ohs::library::LibraryManager& library, ohs::midi::MidiEngine& midi,
                     std::filesystem::path mapping_path, wxFileConfig& config, const bool selection_fell_back,
                     ohs::app::LightingService& lighting)
    : wxFrame(nullptr, wxID_ANY, wxString::FromUTF8(ohs::app_title().c_str()))
    , engine_(engine)
    , service_(service)
    , library_(library)
    , midi_(midi)
    , mapping_path_(std::move(mapping_path))
    , config_(config)
    , lighting_(lighting)
{
    // Superficie DJ (VS-07.2): decks A y B visibles a la vez, mixer al centro.
    SetMinSize(wxSize(1280, 720));
    // Respeta pantallas pequeñas: 1440×860 forzaba la ventana fuera del área
    // visible en 1366×768. Se usa el máximo razonable disponible y se centra.
    SetSize(wxSize(std::min(1440, wxSystemSettings::GetMetric(wxSYS_SCREEN_X) - 40),
                   std::min(860, wxSystemSettings::GetMetric(wxSYS_SCREEN_Y) - 80)));
    Centre();

    auto* panel = new wxPanel(this);
    ApplyTheme(panel);
    root_sizer_ = new wxBoxSizer(wxVERTICAL);

    // Modo evento (VS-05.4): oculta los controles avanzados para operación simple.
    event_mode_checkbox_ = new wxCheckBox(panel, wxID_ANY, wxString::FromUTF8("Modo evento (simplificado)"));
    event_mode_checkbox_->Bind(wxEVT_CHECKBOX,
                               [this](auto&) { ApplyEventMode(event_mode_checkbox_->GetValue()); });
    root_sizer_->Add(event_mode_checkbox_, 0, wxALL, 8);

    auto* decks_row = new wxBoxSizer(wxHORIZONTAL);
    deck_a_ = new DeckPanel(panel, service_, library_, config_, 0);
    mixer_ = new MixerPanel(panel, service_, config_);
    deck_b_ = new DeckPanel(panel, service_, library_, config_, 1);
    decks_row->Add(deck_a_, 1, wxEXPAND | wxRIGHT, 8);
    decks_row->Add(mixer_, 0, wxEXPAND | wxRIGHT, 8);
    decks_row->Add(deck_b_, 1, wxEXPAND);
    root_sizer_->Add(decks_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

    // La zona secundaria usa pestañas: apilar biblioteca + playlists +
    // dispositivos + iluminación en una sola página desbordaba 1280×720 y
    // dejaba controles invisibles o solapados. Cada página conserva su panel.
    bottom_notebook_ = new wxNotebook(panel, wxID_ANY);
    library_panel_ = new LibraryPanel(
        bottom_notebook_, library_,
        [this](const int deck_index, std::filesystem::path path, wxString name) {
            (deck_index == 1 ? deck_b_ : deck_a_)->LoadTrack(std::move(path), std::move(name));
        },
        [this](const wxString& message) { SetTransientStatus(message); });
    playlist_panel_ = new PlaylistPanel(bottom_notebook_, library_,
                                        [this] { return library_panel_->SelectedTrackId(); });
    lighting_panel_ = new LightingPanel(bottom_notebook_, lighting_, config_);
    bottom_notebook_->AddPage(library_panel_, wxString::FromUTF8("Biblioteca"), true);
    bottom_notebook_->AddPage(playlist_panel_, wxString::FromUTF8("Playlists"));
    bottom_notebook_->AddPage(BuildDeviceSection(bottom_notebook_), wxString::FromUTF8("Dispositivos"));
    bottom_notebook_->AddPage(lighting_panel_, wxString::FromUTF8("Iluminación"));
    bottom_notebook_->SetMinSize(Theme::Dips(*bottom_notebook_, wxSize(-1, 220)));
    root_sizer_->Add(bottom_notebook_, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

    status_label_ = new wxStaticText(panel, wxID_ANY, wxString());
    root_sizer_->Add(status_label_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

    // Solo el panel raíz usa window_bg: propagarlo al árbol borraría los roles
    // visuales específicos de decks y mixer.
    ApplyThemeTree(event_mode_checkbox_, kDefaultTheme.window_bg, kDefaultTheme.text_primary);
    ApplyThemeTree(status_label_, kDefaultTheme.window_bg, kDefaultTheme.text_secondary);
    ApplyThemeTree(bottom_notebook_, kDefaultTheme.surface_bg, kDefaultTheme.text_primary);

    panel->SetSizer(root_sizer_);
    root_sizer_->Layout();

    // MIDI (VS-03.8/03.9): mapping persistente + comandos del hilo de RtMidi
    // ejecutados en el hilo de UI vía CallAfter.
    // VS-10.2: el handler captura this y MidiEngine (miembro de App) sobrevive al
    // frame; la captura se detiene en el cierre, antes de que muera la ventana.
    midi_.start_capture([this](const ohs::midi::MidiCommand& command) {
        CallAfter([this, command] { ExecuteMidiCommand(command); });
    });
    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::OnCloseWindow, this);

    RefreshDevices();
    UpdateDeviceStatus(selection_fell_back);

    // Telemetría: sondeo de atómicos cada 50 ms (VS-01.8).
    status_timer_.SetOwner(this);
    Bind(wxEVT_TIMER, [this](auto&) { PollPlaybackStatus(); });
    status_timer_.Start(50);
}

wxPanel* MainFrame::BuildDeviceSection(wxWindow* parent)
{
    auto* device_panel = new wxPanel(parent, wxID_ANY);
    device_section_ = new wxBoxSizer(wxVERTICAL);
    device_section_->Add(new wxStaticText(device_panel, wxID_ANY, wxString::FromUTF8("Dispositivos de audio:")),
                         0, wxBOTTOM, 2);
    device_list_ = new wxListBox(device_panel, wxID_ANY);
    device_section_->Add(device_list_, 1, wxEXPAND | wxBOTTOM, 4);

    auto* device_buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* refresh_button = new ThemedButton(device_panel, "&Actualizar");
    auto* use_button = new ThemedButton(device_panel, "&Usar dispositivo");
    refresh_button->Bind(wxEVT_BUTTON, [this](auto&) { RefreshDevices(); });
    use_button->Bind(wxEVT_BUTTON, [this](auto&) { UseSelectedDevice(); });
    device_buttons->Add(use_button, 0, wxRIGHT, 8);
    device_buttons->Add(refresh_button, 0);
    device_section_->Add(device_buttons, 0, wxBOTTOM, 8);

    // Mapping MIDI (VS-03.9): export/import del mapping activo.
    auto* mapping_buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* export_button = new ThemedButton(device_panel, "E&xportar mapping...");
    auto* import_button = new ThemedButton(device_panel, "I&mportar mapping...");
    export_button->Bind(wxEVT_BUTTON, [this](auto&) { OnExportMapping(); });
    import_button->Bind(wxEVT_BUTTON, [this](auto&) { OnImportMapping(); });
    mapping_buttons->Add(export_button, 0, wxRIGHT, 8);
    mapping_buttons->Add(import_button, 0);
    device_section_->Add(mapping_buttons, 0);

    device_panel->SetSizer(device_section_);
    return device_panel;
}

void MainFrame::RefreshDevices()
{
    device_list_->Clear();
    devices_.clear();
    auto devices = engine_.list_devices();
    if (!devices.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudieron consultar los dispositivos de audio."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    devices_ = std::move(*devices);
    for (const auto& device : devices_) {
        wxString label = wxString::FromUTF8(device.name);
        if (device.is_default) {
            label += wxString::FromUTF8("  (predeterminado)");
        }
        device_list_->Append(label);
    }

    // Dispositivos MIDI (VS-03.7): informativos, no seleccionables como salida de audio.
    if (auto inputs = midi_.input_devices(); inputs.has_value()) {
        for (const auto& name : *inputs) {
            device_list_->Append("[Entrada MIDI] " + wxString::FromUTF8(name));
        }
    }
    if (auto outputs = midi_.output_devices(); outputs.has_value()) {
        for (const auto& name : *outputs) {
            device_list_->Append("[Salida MIDI] " + wxString::FromUTF8(name));
        }
    }
}

void MainFrame::UseSelectedDevice()
{
    const int selection = device_list_->GetSelection();
    if (selection == wxNOT_FOUND || selection >= static_cast<int>(devices_.size())) {
        wxMessageBox(wxString::FromUTF8("Selecciona primero un dispositivo de la lista."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_INFORMATION);
        return;
    }
    const ohs::audio::AudioDeviceInfo& device = devices_[static_cast<size_t>(selection)];
    if (auto result = engine_.open_output(device.backend_id); !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo abrir el dispositivo seleccionado."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    config_.Write("audio/output_device_id", wxString::FromUTF8(device.backend_id));
    config_.Flush();
    UpdateDeviceStatus(false);
}

wxString MainFrame::DeviceStatusText() const
{
    if (auto active = engine_.active_device(); active.has_value()) {
        wxString text = wxString::FromUTF8("Salida activa: ") + wxString::FromUTF8(active->name);
        if (device_fell_back_) {
            text += wxString::FromUTF8("  (dispositivo guardado no disponible; usando predeterminado)");
        }
        return text;
    }
    return wxString::FromUTF8("Sin salida abierta");
}

void MainFrame::UpdateDeviceStatus(const bool fell_back)
{
    device_fell_back_ = fell_back;
    RefreshStatusBar();
}

void MainFrame::SetTransientStatus(const wxString& message)
{
    transient_status_ = message;
    RefreshStatusBar();
}

// La barra de estado combina el estado del dispositivo (se refresca al cambiar)
// con mensajes transitorios que de otra manera el sondeo de 50 ms borraría.
void MainFrame::RefreshStatusBar()
{
    wxString text = DeviceStatusText();
    if (!transient_status_.empty()) {
        text += "  |  " + transient_status_;
    }
    status_label_->SetLabel(text);
}

void MainFrame::PollPlaybackStatus()
{
    // Estado individual por deck (VS-07.4 ola 1): ambos decks sin selector.
    deck_a_->RefreshStatus();
    deck_b_->RefreshStatus();
    mixer_->RefreshMeters();

    // Recuperación automática ante pérdida de dispositivo (VS-01.9), en hilo de UI.
    const bool device_lost = service_.snapshot(0).device_lost;
    if (device_lost && !device_lost_handled_) {
        device_lost_handled_ = true;
        app_logger.error("dispositivo de salida perdido; iniciando recuperación");
        wxMessageBox(wxString::FromUTF8("Se perdió el dispositivo de salida; intentando recuperar..."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_WARNING);
        const wxString saved = config_.Read("audio/output_device_id", wxString());
        if (service_.recover(saved.ToStdString(wxConvUTF8)).has_value()) {
            UpdateDeviceStatus(true);
        } else {
            SetTransientStatus(wxString::FromUTF8(
                "Sin salida de audio (fallo de dispositivo). Pulsa 'Usar dispositivo' para reintentar."));
        }
    } else if (!device_lost) {
        device_lost_handled_ = false;
    }
}

// VS-05.4: modo evento — oculta los controles avanzados por REFERENCIAS
// NOMBRADAS (los índices posicionales del sizer antiguo se rompían con el
// nuevo layout); biblioteca, estado e iluminación siguen visibles.
void MainFrame::ApplyEventMode(const bool simplified)
{
    // RemovePage no destruye los paneles: se reinsertan al salir del modo.
    // Biblioteca e iluminación permanecen siempre disponibles.
    if (simplified && !secondary_pages_hidden_) {
        bottom_notebook_->RemovePage(2); // Dispositivos
        bottom_notebook_->RemovePage(1); // Playlists
        secondary_pages_hidden_ = true;
    } else if (!simplified && secondary_pages_hidden_) {
        bottom_notebook_->InsertPage(1, playlist_panel_, wxString::FromUTF8("Playlists"));
        bottom_notebook_->InsertPage(2, device_list_->GetParent(), wxString::FromUTF8("Dispositivos"));
        secondary_pages_hidden_ = false;
    }
    mixer_->SetEventMode(simplified);
    deck_a_->SetEventMode(simplified);
    deck_b_->SetEventMode(simplified);
    root_sizer_->Layout();
}

// VS-10.2: parar la captura MIDI antes de destruir la ventana; el callback de
// RtMidi ya no puede invocar un handler que captura this. Skip() conserva el
// cierre por defecto del frame. stop_capture() es seguro sin captura activa.
void MainFrame::OnCloseWindow(wxCloseEvent& event)
{
    midi_.stop_capture();
    event.Skip();
}

// VS-03.8: ejecución de comandos MIDI (ya en hilo de UI).
void MainFrame::ExecuteMidiCommand(const ohs::midi::MidiCommand& command)
{
    switch (command.type) {
    case ohs::midi::MidiCommandType::play_pause_deck: {
        const auto status = service_.snapshot(static_cast<int>(command.deck_index)).status;
        if (status == ohs::audio::PlaybackStatus::playing) {
            (void)service_.pause(static_cast<int>(command.deck_index));
        } else if (status == ohs::audio::PlaybackStatus::paused) {
            (void)service_.resume(static_cast<int>(command.deck_index));
        } else {
            (void)service_.play(static_cast<int>(command.deck_index));
        }
        break;
    }
    case ohs::midi::MidiCommandType::fader:
        service_.set_channel_gain(static_cast<int>(command.deck_index), command.value);
        break;
    case ohs::midi::MidiCommandType::crossfader:
        service_.set_crossfader(command.value);
        break;
    case ohs::midi::MidiCommandType::master_volume:
        service_.set_volume(command.value);
        break;
    }
}

// VS-03.9: exportar/importar el mapping MIDI (validación estricta al importar).
void MainFrame::OnExportMapping()
{
    wxFileDialog dialog(this, "Exportar mapping MIDI", "", "midi_mapping.json",
                        "Mapping MIDI (*.json)|*.json", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dialog.ShowModal() != wxID_OK) {
        return;
    }
    if (auto result =
            ohs::midi::save_mapping_json(midi_.bindings(), dialog.GetPath().ToStdWstring());
        !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo exportar el mapping."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
    }
}

void MainFrame::OnImportMapping()
{
    wxFileDialog dialog(this, "Importar mapping MIDI", "", "", "Mapping MIDI (*.json)|*.json",
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() != wxID_OK) {
        return;
    }
    auto loaded = ohs::midi::load_mapping_json(dialog.GetPath().ToStdWstring());
    if (!loaded.has_value()) {
        const wxString reason =
            loaded.error() == ohs::midi::MappingError::cannot_read
                ? wxString::FromUTF8("No se pudo leer el archivo.")
                : wxString::FromUTF8("El archivo no es un mapping válido (formato o valores incorrectos).");
        wxMessageBox(reason, wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    midi_.set_bindings(*loaded);
    // Guardado automático: el mapping importado queda como mapping de la app.
    if (auto result = ohs::midi::save_mapping_json(midi_.bindings(), mapping_path_); !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("Importado, pero no se pudo guardar automáticamente."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_WARNING);
    }
    SetTransientStatus("Mapping MIDI importado.");
}

} // namespace ohs::ui
