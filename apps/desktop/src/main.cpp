#include <wx/dcbuffer.h>
#include <wx/fileconf.h>
#include <wx/spinctrl.h>
#include <wx/stdpaths.h>
#include <wx/wx.h>

#include <ohs/app/lighting_service.hpp>
#include <ohs/app/playback_service.hpp>
#include <ohs/audio/audio_engine.hpp>
#include <ohs/audio/device_selection.hpp>
#include <ohs/dsp/three_band_eq.hpp>
#include <ohs/library/library_manager.hpp>
#include <ohs/log/logger.hpp>
#include <ohs/midi/midi_engine.hpp>
#include <ohs/version.hpp>


#include <algorithm>
#include <array>
#include <atomic>
#include <filesystem>
#include <memory>
#include <thread>

namespace {

// Logger central de la aplicación (VS-05.5): asíncrono, visible desde cualquier
// módulo del mismo ejecutable.
ohs::log::Logger app_logger;

// Panel de vista previa de la waveform del deck seleccionado (VS-03.5).
// Dibuja pares [min,max] por cubo alrededor del eje central.
class WaveformPanel final : public wxPanel
{
public:
    WaveformPanel(wxWindow* parent)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL | wxFULL_REPAINT_ON_RESIZE)
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, [this](wxPaintEvent&) { OnPaint(); });
        SetBackgroundColour(*wxBLACK);
    }

    void SetBuckets(std::vector<float> buckets)
    {
        buckets_ = std::move(buckets);
        Refresh();
    }

private:
    void OnPaint()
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

    std::vector<float> buckets_; // pares [min,max]
};

// VS-06.5: panel provisional de iluminación (VS-09.1 lo reemplazará por el
// definitivo). Solo habla con la fachada de aplicación; sin sockets ni audio aquí.
class LightingPanel final : public wxPanel
{
public:
    LightingPanel(wxWindow* parent, ohs::app::LightingService& service, wxFileConfig& config)
        : wxPanel(parent, wxID_ANY)
        , service_(service)
        , config_(config)
    {
        auto* root = new wxBoxSizer(wxVERTICAL);
        root->Add(new wxStaticText(this, wxID_ANY, "Iluminación (panel provisional):"), 0, wxBOTTOM, 4);

        auto* columns = new wxBoxSizer(wxHORIZONTAL);

        auto* fixtures_column = new wxBoxSizer(wxVERTICAL);
        fixtures_column->Add(new wxStaticText(this, wxID_ANY, "Fixtures:"), 0, wxBOTTOM, 2);
        fixture_list_ = new wxListBox(this, wxID_ANY);
        fixtures_column->Add(fixture_list_, 1, wxEXPAND | wxBOTTOM, 4);
        auto* new_fixture_button = new wxButton(this, wxID_ANY, "Nuevo fixture...");
        auto* delete_fixture_button = new wxButton(this, wxID_ANY, "Eliminar fixture");
        new_fixture_button->Bind(wxEVT_BUTTON, [this](auto&) { OnCreateFixture(); });
        delete_fixture_button->Bind(wxEVT_BUTTON, [this](auto&) { OnDeleteFixture(); });
        auto* fixture_buttons = new wxBoxSizer(wxHORIZONTAL);
        fixture_buttons->Add(new_fixture_button, 0, wxRIGHT, 8);
        fixture_buttons->Add(delete_fixture_button, 0);
        fixtures_column->Add(fixture_buttons, 0, wxALIGN_RIGHT);
        columns->Add(fixtures_column, 1, wxEXPAND | wxRIGHT, 12);

        auto* scenes_column = new wxBoxSizer(wxVERTICAL);
        scenes_column->Add(new wxStaticText(this, wxID_ANY, "Escenas:"), 0, wxBOTTOM, 2);
        scene_list_ = new wxListBox(this, wxID_ANY);
        scenes_column->Add(scene_list_, 1, wxEXPAND | wxBOTTOM, 4);
        auto* new_scene_button = new wxButton(this, wxID_ANY, "Nueva escena...");
        auto* delete_scene_button = new wxButton(this, wxID_ANY, "Eliminar escena");
        auto* assign_button = new wxButton(this, wxID_ANY, "Asignar canales");
        new_scene_button->Bind(wxEVT_BUTTON, [this](auto&) { OnCreateScene(); });
        delete_scene_button->Bind(wxEVT_BUTTON, [this](auto&) { OnDeleteScene(); });
        assign_button->Bind(wxEVT_BUTTON, [this](auto&) { OnAssignChannels(); });
        auto* scene_buttons = new wxBoxSizer(wxHORIZONTAL);
        scene_buttons->Add(new_scene_button, 0, wxRIGHT, 8);
        scene_buttons->Add(delete_scene_button, 0, wxRIGHT, 8);
        scene_buttons->Add(assign_button, 0);
        scenes_column->Add(scene_buttons, 0, wxALIGN_RIGHT);
        columns->Add(scenes_column, 1, wxEXPAND);
        root->Add(columns, 1, wxEXPAND | wxBOTTOM, 8);

        // Secuencia: todas las escenas en orden alfabético, duración fija por paso.
        auto* sequence_row = new wxBoxSizer(wxHORIZONTAL);
        sequence_row->Add(new wxStaticText(this, wxID_ANY, "Duración de paso (ms):"), 0,
                          wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        step_duration_ = new wxSpinCtrl(this, wxID_ANY, wxString(), wxDefaultPosition, wxDefaultSize,
                                        wxSP_ARROW_KEYS, 100, 60000, 1000);
        sequence_row->Add(step_duration_, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 12);
        auto* start_sequence_button = new wxButton(this, wxID_ANY, "Iniciar secuencia");
        auto* stop_sequence_button = new wxButton(this, wxID_ANY, "Detener secuencia");
        start_sequence_button->Bind(wxEVT_BUTTON, [this](auto&) { OnStartSequence(); });
        stop_sequence_button->Bind(wxEVT_BUTTON, [this](auto&) { OnStopSequence(); });
        sequence_row->Add(start_sequence_button, 0, wxRIGHT, 8);
        sequence_row->Add(stop_sequence_button, 0);
        root->Add(sequence_row, 0, wxEXPAND | wxBOTTOM, 8);

        auto* sacn_row = new wxBoxSizer(wxHORIZONTAL);
        sacn_row->Add(new wxStaticText(this, wxID_ANY, "sACN host:"), 0,
                      wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        host_ctrl_ = new wxTextCtrl(this, wxID_ANY, wxString::FromUTF8(service_.destination_host()));
        sacn_row->Add(host_ctrl_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
        sacn_row->Add(new wxStaticText(this, wxID_ANY, "Puerto:"), 0,
                      wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        port_ctrl_ = new wxSpinCtrl(this, wxID_ANY, wxString(), wxDefaultPosition, wxDefaultSize,
                                    wxSP_ARROW_KEYS, 1, 65535,
                                    static_cast<int>(service_.destination_port()));
        sacn_row->Add(port_ctrl_, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 12);
        auto* test_button = new wxButton(this, wxID_ANY, "Probar envío");
        test_button->Bind(wxEVT_BUTTON, [this](auto&) { OnTestSend(); });
        sacn_row->Add(test_button, 0, wxALIGN_CENTRE_VERTICAL);
        root->Add(sacn_row, 0, wxEXPAND | wxBOTTOM, 8);

        status_ = new wxStaticText(this, wxID_ANY, wxString());
        root->Add(status_, 0, wxEXPAND);
        SetSizer(root);

        RefreshFixtures();
        RefreshScenes();
    }

private:
    void RefreshFixtures()
    {
        fixture_list_->Clear();
        fixture_ids_.clear();
        auto fixtures = service_.list_fixtures();
        if (!fixtures.has_value()) {
            SetStatus(wxString("No se pudieron listar los fixtures: ") + ErrorText(fixtures.error()));
            return;
        }
        for (const auto& fixture : *fixtures) {
            fixture_list_->Append(wxString::Format(
                "%s  [%s]  universo %d, dirección %d, %d canal(es)",
                wxString::FromUTF8(fixture.name),
                fixture.type == ohs::lighting::FixtureType::rgb ? "RGB" : "Dimmer",
                fixture.universe, fixture.address, fixture.channel_count));
            fixture_ids_.push_back(fixture.id);
        }
    }

    void RefreshScenes()
    {
        scene_list_->Clear();
        scene_ids_.clear();
        auto scenes = service_.list_scenes();
        if (!scenes.has_value()) {
            SetStatus(wxString("No se pudieron listar las escenas: ") + ErrorText(scenes.error()));
            return;
        }
        for (const auto& scene : *scenes) {
            scene_list_->Append(wxString::FromUTF8(scene.name));
            scene_ids_.push_back(scene.id);
        }
    }

    [[nodiscard]] std::optional<std::int64_t> SelectedFixtureId() const
    {
        const int index = fixture_list_->GetSelection();
        if (index == wxNOT_FOUND || index >= static_cast<int>(fixture_ids_.size())) {
            return std::nullopt;
        }
        return fixture_ids_[static_cast<size_t>(index)];
    }

    [[nodiscard]] std::optional<std::int64_t> SelectedSceneId() const
    {
        const int index = scene_list_->GetSelection();
        if (index == wxNOT_FOUND || index >= static_cast<int>(scene_ids_.size())) {
            return std::nullopt;
        }
        return scene_ids_[static_cast<size_t>(index)];
    }

    void OnCreateFixture()
    {
        wxDialog dialog(this, wxID_ANY, "Nuevo fixture");
        auto* sizer = new wxBoxSizer(wxVERTICAL);
        auto* grid = new wxFlexGridSizer(2, 8, 8);
        grid->AddGrowableCol(1);
        grid->Add(new wxStaticText(&dialog, wxID_ANY, "Nombre:"), 0, wxALIGN_CENTRE_VERTICAL);
        auto* name = new wxTextCtrl(&dialog, wxID_ANY);
        grid->Add(name, 1, wxEXPAND);
        grid->Add(new wxStaticText(&dialog, wxID_ANY, "Tipo:"), 0, wxALIGN_CENTRE_VERTICAL);
        const wxString types[] = {"Dimmer", "RGB"};
        auto* type = new wxRadioBox(&dialog, wxID_ANY, wxString(), wxDefaultPosition, wxDefaultSize,
                                    2, types, 1, wxRA_SPECIFY_COLS);
        grid->Add(type, 0, wxEXPAND);
        grid->Add(new wxStaticText(&dialog, wxID_ANY, "Universo (1-63999):"), 0,
                  wxALIGN_CENTRE_VERTICAL);
        auto* universe = new wxSpinCtrl(&dialog, wxID_ANY, wxString(), wxDefaultPosition,
                                        wxDefaultSize, wxSP_ARROW_KEYS, 1, 63999, 1);
        grid->Add(universe, 0);
        grid->Add(new wxStaticText(&dialog, wxID_ANY, "Dirección (1-512):"), 0,
                  wxALIGN_CENTRE_VERTICAL);
        auto* address = new wxSpinCtrl(&dialog, wxID_ANY, wxString(), wxDefaultPosition,
                                       wxDefaultSize, wxSP_ARROW_KEYS, 1, 512, 1);
        grid->Add(address, 0);
        grid->Add(new wxStaticText(&dialog, wxID_ANY, "Canales (1-512):"), 0, wxALIGN_CENTRE_VERTICAL);
        auto* channels = new wxSpinCtrl(&dialog, wxID_ANY, wxString(), wxDefaultPosition,
                                        wxDefaultSize, wxSP_ARROW_KEYS, 1, 512, 1);
        grid->Add(channels, 0);
        sizer->Add(grid, 0, wxEXPAND | wxALL, 8);
        sizer->Add(dialog.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALIGN_RIGHT | wxALL, 8);
        dialog.SetSizer(sizer);
        sizer->Fit(&dialog);
        if (dialog.ShowModal() != wxID_OK || name->GetValue().empty()) {
            return;
        }

        ohs::lighting::Fixture fixture;
        fixture.name = name->GetValue().ToStdString();
        fixture.type =
            type->GetSelection() == 1 ? ohs::lighting::FixtureType::rgb : ohs::lighting::FixtureType::dimmer;
        fixture.universe = static_cast<std::uint16_t>(universe->GetValue());
        fixture.address = static_cast<std::uint16_t>(address->GetValue());
        fixture.channel_count = static_cast<std::uint16_t>(channels->GetValue());
        if (auto result = service_.create_fixture(fixture); !result.has_value()) {
            SetStatus(wxString("No se pudo crear el fixture: ") + ErrorText(result.error()));
            return;
        }
        RefreshFixtures();
    }

    void OnDeleteFixture()
    {
        const auto id = SelectedFixtureId();
        if (!id.has_value()) {
            return;
        }
        if (wxMessageBox("¿Eliminar el fixture seleccionado?", wxString(ohs::app_title()),
                         wxYES_NO | wxICON_QUESTION)
            != wxYES) {
            return;
        }
        if (auto result = service_.delete_fixture(*id); !result.has_value()) {
            SetStatus(wxString("No se pudo eliminar el fixture: ") + ErrorText(result.error()));
            return;
        }
        RefreshFixtures();
    }

    void OnCreateScene()
    {
        wxTextEntryDialog dialog(this, "Nombre de la escena:", "Nueva escena");
        if (dialog.ShowModal() != wxID_OK || dialog.GetValue().empty()) {
            return;
        }
        if (auto result = service_.create_scene(dialog.GetValue().ToStdString()); !result.has_value()) {
            SetStatus(wxString("No se pudo crear la escena: ") + ErrorText(result.error()));
            return;
        }
        RefreshScenes();
    }

    void OnDeleteScene()
    {
        const auto id = SelectedSceneId();
        if (!id.has_value()) {
            return;
        }
        if (wxMessageBox("¿Eliminar la escena seleccionada?", wxString(ohs::app_title()),
                         wxYES_NO | wxICON_QUESTION)
            != wxYES) {
            return;
        }
        if (auto result = service_.delete_scene(*id); !result.has_value()) {
            SetStatus(wxString("No se pudo eliminar la escena: ") + ErrorText(result.error()));
            return;
        }
        RefreshScenes();
    }

    // Captura por defecto: un canal por cada canal DMX de cada fixture con valor
    // fijo 255 (reemplaza el contenido previo de la escena).
    void OnAssignChannels()
    {
        const auto scene_id = SelectedSceneId();
        if (!scene_id.has_value()) {
            SetStatus("Selecciona una escena para asignar canales.");
            return;
        }
        auto result = service_.assign_fixture_channels(*scene_id, 255);
        if (!result.has_value()) {
            SetStatus(wxString("No se pudieron asignar los canales: ") + ErrorText(result.error()));
            return;
        }
        SetStatus(wxString::Format("Escena actualizada: %d canal(es) de fixtures con valor 255.", *result));
    }

    void OnStartSequence()
    {
        ApplyDestination();
        if (!service_.start_sequence(step_duration_->GetValue(), 0)) {
            SetStatus("No se pudo iniciar la secuencia (crea escenas o detén la actual).");
            return;
        }
        SetStatus("Secuencia en marcha: todas las escenas, en bucle.");
    }

    void OnStopSequence()
    {
        service_.stop_sequence();
        SetStatus("Secuencia detenida.");
    }

    void OnTestSend()
    {
        // La secuencia y el envío de prueba competirían por el emisor (VS-06.4).
        if (service_.sequence_running()) {
            SetStatus("Detén la secuencia antes de probar el envío.");
            return;
        }
        const auto scene_id = SelectedSceneId();
        if (!scene_id.has_value()) {
            SetStatus("Selecciona una escena para probar el envío.");
            return;
        }
        ApplyDestination();
        auto result = service_.apply_scene_now(*scene_id);
        if (!result.has_value()) {
            SetStatus(wxString("No se pudo aplicar la escena: ") + ErrorText(result.error()));
            return;
        }
        if (result->universes_failed > 0) {
            SetStatus(wxString::Format("Escena aplicada con fallos: %d/%d universos fallaron al enviarse.",
                                       result->universes_failed,
                                       result->universes_sent + result->universes_failed));
            return;
        }
        SetStatus(wxString::Format("Escena aplicada: %d universo(s) enviados a %s:%d.",
                                   result->universes_sent, host_ctrl_->GetValue(),
                                   port_ctrl_->GetValue()));
    }

    // Lee host/puerto de la UI, los aplica al servicio y los persiste.
    void ApplyDestination()
    {
        const std::string host = host_ctrl_->GetValue().ToStdString();
        const auto port = static_cast<std::uint16_t>(port_ctrl_->GetValue());
        service_.set_destination(host, port);
        config_.Write("lighting/sacn_host", wxString(host));
        config_.Write("lighting/sacn_port", port_ctrl_->GetValue());
        config_.Flush();
    }

    void SetStatus(const wxString& text)
    {
        status_->SetLabel(text);
    }

    [[nodiscard]] static const char* ErrorText(ohs::lighting::LightingError error)
    {
        switch (error) {
        case ohs::lighting::LightingError::cannot_open:
            return "no se pudo abrir la base de datos de iluminación";
        case ohs::lighting::LightingError::query_failed:
            return "error de base de datos";
        case ohs::lighting::LightingError::invalid_fixture:
            return "datos del fixture inválidos (revisa universo, dirección y canales)";
        case ohs::lighting::LightingError::duplicate_name:
            return "ya existe un elemento con ese nombre";
        case ohs::lighting::LightingError::not_found:
            return "no se encontró el elemento";
        }
        return "error desconocido";
    }

    ohs::app::LightingService& service_;
    wxFileConfig& config_;
    wxListBox* fixture_list_ = nullptr;
    wxListBox* scene_list_ = nullptr;
    wxSpinCtrl* step_duration_ = nullptr;
    wxTextCtrl* host_ctrl_ = nullptr;
    wxSpinCtrl* port_ctrl_ = nullptr;
    wxStaticText* status_ = nullptr;
    std::vector<std::int64_t> fixture_ids_;
    std::vector<std::int64_t> scene_ids_;
};

class Frame final : public wxFrame
{
public:
    Frame(ohs::audio::AudioEngine& engine, ohs::app::PlaybackService& service,
          ohs::library::LibraryManager& library, ohs::midi::MidiEngine& midi,
          std::filesystem::path mapping_path, wxFileConfig& config, bool selection_fell_back,
          ohs::app::LightingService& lighting)
        : wxFrame(nullptr, wxID_ANY, wxString(ohs::app_title()))
        , engine_(engine)
        , service_(service)
        , library_(library)
        , midi_(midi)
        , mapping_path_(std::move(mapping_path))
        , config_(config)
        , lighting_(lighting)
    {
        auto* panel = new wxPanel(this);
        main_sizer_ = new wxBoxSizer(wxVERTICAL);

        // Modo evento (VS-05.4): oculta los controles avanzados para operación simple.
        event_mode_checkbox_ = new wxCheckBox(panel, wxID_ANY, "Modo evento (simplificado)");
        event_mode_checkbox_->Bind(wxEVT_CHECKBOX, [this](auto&) { ApplyEventMode(event_mode_checkbox_->GetValue()); });

        device_list_ = new wxListBox(panel, wxID_ANY);
        library_list_ = new wxListBox(panel, wxID_ANY);
        auto* refresh_button = new wxButton(panel, wxID_ANY, "&Actualizar");
        auto* use_button = new wxButton(panel, wxID_ANY, "&Usar dispositivo");
        auto* load_button = new wxButton(panel, wxID_ANY, "Cargar &archivo...");
        auto* import_button = new wxButton(panel, wxID_ANY, "Importar &carpeta...");
        play_button_ = new wxButton(panel, wxID_ANY, "&Reproducir");
        play_button_->Enable(false);
        status_ = new wxStaticText(panel, wxID_ANY, wxString());

        refresh_button->Bind(wxEVT_BUTTON, [this](auto&) { RefreshDevices(); });
        use_button->Bind(wxEVT_BUTTON, [this](auto&) { UseSelectedDevice(); });
        load_button->Bind(wxEVT_BUTTON, [this](auto&) { LoadAudioFile(); });
        import_button->Bind(wxEVT_BUTTON, [this](auto&) { ImportFolder(); });
        play_button_->Bind(wxEVT_BUTTON, [this](auto&) { PlayTrack(); });
        pause_button_ = new wxButton(panel, wxID_ANY, "&Pausar");
        pause_button_->Enable(false);
        pause_button_->Bind(wxEVT_BUTTON, [this](auto&) { PauseOrResume(); });
        stop_button_ = new wxButton(panel, wxID_ANY, "&Detener");
        stop_button_->Enable(false);
        stop_button_->Bind(wxEVT_BUTTON, [this](auto&) { StopTrack(); });

        main_sizer_->Add(event_mode_checkbox_, 0, wxALL, 8);

        auto* buttons = new wxBoxSizer(wxHORIZONTAL);
        buttons->Add(load_button, 0, wxRIGHT, 8);
        buttons->Add(import_button, 0, wxRIGHT, 8);
        buttons->Add(play_button_, 0, wxRIGHT, 8);
        buttons->Add(pause_button_, 0, wxRIGHT, 8);
        buttons->Add(stop_button_, 0, wxRIGHT, 8);
        buttons->Add(use_button, 0, wxRIGHT, 8);
        buttons->Add(refresh_button, 0);

        main_sizer_->Add(device_list_, 1, wxEXPAND | wxALL, 8);
        main_sizer_->Add(new wxStaticText(panel, wxID_ANY, "Biblioteca:"), 0, wxLEFT | wxRIGHT, 8);

        // Búsqueda en vivo (VS-03.2): filtra la lista por título en cada pulsación.
        auto* search_row = new wxBoxSizer(wxHORIZONTAL);
        search_row->Add(new wxStaticText(panel, wxID_ANY, "Buscar:"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        search_box_ = new wxTextCtrl(panel, wxID_ANY, wxString());
        search_box_->Bind(wxEVT_TEXT, [this](auto&) { RefreshLibrary(search_box_->GetValue().ToStdString()); });
        search_row->Add(search_box_, 1, wxALIGN_CENTRE_VERTICAL);
        main_sizer_->Add(search_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
        main_sizer_->Add(library_list_, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
        main_sizer_->Add(buttons, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        auto* volume_row = new wxBoxSizer(wxHORIZONTAL);
        volume_row->Add(new wxStaticText(panel, wxID_ANY, "Volumen:"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
        volume_slider_ = new wxSlider(panel, wxID_ANY, static_cast<int>(service_.volume() * 100.0F + 0.5F), 0, 100);
        volume_label_ = new wxStaticText(panel, wxID_ANY, wxString::Format("%d%%", volume_slider_->GetValue()));
        volume_slider_->Bind(wxEVT_SLIDER, [this](auto&) { OnVolumeChanged(); });
        volume_row->Add(volume_slider_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
        volume_row->Add(volume_label_, 0, wxALIGN_CENTRE_VERTICAL);
        main_sizer_->Add(volume_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        auto* fader_row = new wxBoxSizer(wxHORIZONTAL);
        fader_row->Add(new wxStaticText(panel, wxID_ANY, "Fader A:"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        fader_slider_a_ = new wxSlider(panel, wxID_ANY, FaderPercent(0), 0, 100);
        fader_slider_a_->Bind(wxEVT_SLIDER, [this](auto&) { OnFaderChanged(0, fader_slider_a_); });
        fader_row->Add(fader_slider_a_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 12);
        fader_row->Add(new wxStaticText(panel, wxID_ANY, "Fader B:"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        fader_slider_b_ = new wxSlider(panel, wxID_ANY, FaderPercent(1), 0, 100);
        fader_slider_b_->Bind(wxEVT_SLIDER, [this](auto&) { OnFaderChanged(1, fader_slider_b_); });
        fader_row->Add(fader_slider_b_, 1, wxALIGN_CENTRE_VERTICAL);
        main_sizer_->Add(fader_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        auto* crossfader_row = new wxBoxSizer(wxHORIZONTAL);
        crossfader_row->Add(new wxStaticText(panel, wxID_ANY, "A"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        crossfader_slider_ = new wxSlider(panel, wxID_ANY, FaderPercentFrom(service_.crossfader_position()), 0, 100);
        crossfader_slider_->Bind(wxEVT_SLIDER, [this](auto&) { OnCrossfaderChanged(); });
        crossfader_row->Add(crossfader_slider_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
        crossfader_row->Add(new wxStaticText(panel, wxID_ANY, "Crossfader"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
        crossfader_row->Add(new wxStaticText(panel, wxID_ANY, "B"), 0, wxALIGN_CENTRE_VERTICAL);
        main_sizer_->Add(crossfader_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        // EQ de tres bandas del deck seleccionado (VS-02.6).
        auto* eq_row = new wxBoxSizer(wxHORIZONTAL);
        const wxString eq_labels[] = {"Graves:", "Medios:", "Agudos:"};
        for (int band = 0; band < ohs::dsp::ThreeBandEq::kBandCount; ++band) {
            eq_row->Add(new wxStaticText(panel, wxID_ANY, eq_labels[band]), 0,
                        wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
            eq_sliders_[static_cast<size_t>(band)] =
                new wxSlider(panel, wxID_ANY, FaderPercentFrom(service_.eq_gain(SelectedDeck(), band)), 0, 100);
            eq_sliders_[static_cast<size_t>(band)]->Bind(
                wxEVT_SLIDER, [this, band](auto&) { OnEqChanged(band); });
            eq_row->Add(eq_sliders_[static_cast<size_t>(band)], 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 12);
        }
        main_sizer_->Add(eq_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        auto* meter_row = new wxBoxSizer(wxHORIZONTAL);
        meter_row->Add(new wxStaticText(panel, wxID_ANY, "L"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        level_left_gauge_ = new wxGauge(panel, wxID_ANY, 100);
        meter_row->Add(level_left_gauge_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
        meter_row->Add(new wxStaticText(panel, wxID_ANY, "R"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        level_right_gauge_ = new wxGauge(panel, wxID_ANY, 100);
        meter_row->Add(level_right_gauge_, 1, wxALIGN_CENTRE_VERTICAL);
        main_sizer_->Add(meter_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        // Waveform de vista previa del deck seleccionado (VS-03.5).
        waveform_panel_ = new WaveformPanel(panel);
        main_sizer_->Add(waveform_panel_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        // BPM (VS-03.6): análisis automático + corrección manual persistida.
        auto* bpm_row = new wxBoxSizer(wxHORIZONTAL);
        bpm_row->Add(new wxStaticText(panel, wxID_ANY, "BPM:"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        bpm_ctrl_ = new wxTextCtrl(panel, wxID_ANY, wxString());
        bpm_row->Add(bpm_ctrl_, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
        auto* set_bpm_button = new wxButton(panel, wxID_ANY, "&Fijar BPM");
        set_bpm_button->Bind(wxEVT_BUTTON, [this](auto&) { OnSetBpm(); });
        bpm_row->Add(set_bpm_button, 0, wxALIGN_CENTRE_VERTICAL);
        main_sizer_->Add(bpm_row, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

        // Playlists (VS-03.3): CRUD persistente + contenido ordenado.
        auto* playlists_row = new wxBoxSizer(wxHORIZONTAL);
        playlists_row->Add(new wxStaticText(panel, wxID_ANY, "Playlists:"), 0,
                           wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        playlist_list_ = new wxListBox(panel, wxID_ANY);
        playlist_list_->Bind(wxEVT_LISTBOX, [this](auto&) { OnPlaylistSelected(); });
        playlists_row->Add(playlist_list_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 12);
        playlist_contents_ = new wxListBox(panel, wxID_ANY);
        playlists_row->Add(playlist_contents_, 1, wxALIGN_CENTRE_VERTICAL);
        main_sizer_->Add(playlists_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        auto* playlist_buttons = new wxBoxSizer(wxHORIZONTAL);
        auto* new_playlist_button = new wxButton(panel, wxID_ANY, "Nueva &lista...");
        auto* delete_playlist_button = new wxButton(panel, wxID_ANY, "&Eliminar lista");
        auto* add_track_button = new wxButton(panel, wxID_ANY, "&Añadir pista");
        auto* remove_track_button = new wxButton(panel, wxID_ANY, "&Quitar pista");
        auto* up_button = new wxButton(panel, wxID_ANY, "Su&bir");
        auto* down_button = new wxButton(panel, wxID_ANY, "&Bajar");
        new_playlist_button->Bind(wxEVT_BUTTON, [this](auto&) { OnNewPlaylist(); });
        delete_playlist_button->Bind(wxEVT_BUTTON, [this](auto&) { OnDeletePlaylist(); });
        add_track_button->Bind(wxEVT_BUTTON, [this](auto&) { OnAddTrackToPlaylist(); });
        remove_track_button->Bind(wxEVT_BUTTON, [this](auto&) { OnRemoveTrackFromPlaylist(); });
        up_button->Bind(wxEVT_BUTTON, [this](auto&) { OnMovePlaylistTrack(-1); });
        down_button->Bind(wxEVT_BUTTON, [this](auto&) { OnMovePlaylistTrack(1); });
        playlist_buttons->Add(new_playlist_button, 0, wxRIGHT, 8);
        playlist_buttons->Add(delete_playlist_button, 0, wxRIGHT, 8);
        playlist_buttons->Add(add_track_button, 0, wxRIGHT, 8);
        playlist_buttons->Add(remove_track_button, 0, wxRIGHT, 8);
        playlist_buttons->Add(up_button, 0, wxRIGHT, 8);
        playlist_buttons->Add(down_button, 0, wxRIGHT, 8);

        auto* export_mapping_button = new wxButton(panel, wxID_ANY, "E&xportar mapping...");
        auto* import_mapping_button = new wxButton(panel, wxID_ANY, "I&mportar mapping...");
        export_mapping_button->Bind(wxEVT_BUTTON, [this](auto&) { OnExportMapping(); });
        import_mapping_button->Bind(wxEVT_BUTTON, [this](auto&) { OnImportMapping(); });
        playlist_buttons->Add(export_mapping_button, 0, wxRIGHT, 8);
        playlist_buttons->Add(import_mapping_button, 0);
        main_sizer_->Add(playlist_buttons, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        // Selector de deck (VS-02.2): los controles de transporte actúan sobre el elegido.
        const wxString deck_choices[] = {"A", "B"};
        deck_selector_ = new wxRadioBox(panel, wxID_ANY, "Deck", wxDefaultPosition, wxDefaultSize,
                                        2, deck_choices, 2, wxRA_SPECIFY_COLS);
        deck_selector_->Bind(wxEVT_RADIOBOX, [this](auto&) { OnDeckSelectionChanged(); });
        main_sizer_->Add(deck_selector_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

        // Bus cue lógico (VS-02.7): preescucha pre-fader del deck seleccionado.
        cue_checkbox_ = new wxCheckBox(panel, wxID_ANY, "Cue (preescucha del deck seleccionado)");
        cue_checkbox_->SetValue(service_.channel_cue(SelectedDeck()));
        cue_checkbox_->Bind(wxEVT_CHECKBOX, [this](auto&) { OnCueChanged(); });
        main_sizer_->Add(cue_checkbox_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

        // MIDI (VS-03.8/03.9): mapping persistente + comandos del hilo de RtMidi
        // ejecutados en el hilo de UI vía CallAfter.
        midi_.start_capture([this](const ohs::midi::MidiCommand& command) {
            CallAfter([this, command] { ExecuteMidiCommand(command); });
        });

        // Limitador de seguridad del master (VS-02.8): on por defecto, techo fijo.
        limiter_checkbox_ = new wxCheckBox(panel, wxID_ANY, "Limitador de seguridad (master)");
        limiter_checkbox_->SetValue(service_.limiter_enabled());
        limiter_checkbox_->Bind(wxEVT_CHECKBOX, [this](auto&) { OnLimiterChanged(); });
        main_sizer_->Add(limiter_checkbox_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

        // Cue points y loops del track cargado en el deck seleccionado (VS-03.4).
        auto* cues_row = new wxBoxSizer(wxHORIZONTAL);
        auto* mark_cue_button = new wxButton(panel, wxID_ANY, "Marcar cue aqu&í");
        auto* mark_loop_button = new wxButton(panel, wxID_ANY, "Marcar &loop de 8s");
        mark_cue_button->Bind(wxEVT_BUTTON, [this](auto&) { OnMarkCue(); });
        mark_loop_button->Bind(wxEVT_BUTTON, [this](auto&) { OnMarkLoop(); });
        cues_row->Add(mark_cue_button, 0, wxRIGHT, 8);
        cues_row->Add(mark_loop_button, 0);
        main_sizer_->Add(cues_row, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 8);
        main_sizer_->Add(new wxStaticText(panel, wxID_ANY, "Cues del deck seleccionado:"), 0, wxLEFT | wxRIGHT, 8);
        cue_list_ = new wxListBox(panel, wxID_ANY);
        main_sizer_->Add(cue_list_, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        // VS-06.5: panel provisional de iluminación; se añade al final del sizer
        // para no desplazar los índices que usa ApplyEventMode.
        lighting_panel_ = new LightingPanel(panel, lighting_, config_);
        main_sizer_->Add(lighting_panel_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        main_sizer_->Add(status_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
        panel->SetSizer(main_sizer_);
        main_sizer_->Layout();

        RefreshDevices();
        RefreshLibrary("");
        RefreshPlaylists();
        UpdateDeviceStatus(selection_fell_back);

        // Telemetría: sondeo de atómicos cada 50 ms (VS-01.8).
        status_timer_.SetOwner(this);
        Bind(wxEVT_TIMER, [this](auto&) { PollPlaybackStatus(); });
        status_timer_.Start(50);
    }

private:
    void RefreshDevices()
    {
        device_list_->Clear();
        devices_.clear();
        auto devices = engine_.list_devices();
        if (!devices.has_value()) {
            wxMessageBox("No se pudieron consultar los dispositivos de audio.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        devices_ = std::move(*devices);
        for (const auto& device : devices_) {
            wxString label = wxString::FromUTF8(device.name);
            if (device.is_default) {
                label += "  (predeterminado)";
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

    void UseSelectedDevice()
    {
        const int selection = device_list_->GetSelection();
        if (selection == wxNOT_FOUND || selection >= static_cast<int>(devices_.size())) {
            wxMessageBox("Selecciona primero un dispositivo de la lista.",
                         wxString(ohs::app_title()), wxOK | wxICON_INFORMATION);
            return;
        }
        const ohs::audio::AudioDeviceInfo& device = devices_[static_cast<size_t>(selection)];
        if (auto result = engine_.open_output(device.backend_id); !result.has_value()) {
            wxMessageBox("No se pudo abrir el dispositivo seleccionado.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        config_.Write("audio/output_device_id", wxString(device.backend_id));
        config_.Flush();
        UpdateDeviceStatus(false);
    }

    void LoadAudioFile()
    {
        if (loading_.load()) {
            return;
        }
        wxFileDialog dialog(this, "Abrir archivo de audio", "", "",
                            "Audio (WAV/MP3)|*.wav;*.mp3|WAV|*.wav|MP3|*.mp3|Todos los archivos|*.*",
                            wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (dialog.ShowModal() != wxID_OK) {
            return;
        }
        const std::filesystem::path path(dialog.GetPath().ToStdWstring());
        const wxString name = dialog.GetFilename();
        const int deck_index = SelectedDeck();
        loading_.store(true);
        // Worker: la decodificación corre fuera del hilo de UI; CallAfter publica el
        // resultado de forma thread-safe y el evento se descarta si la ventana murió.
        worker_thread_ = std::jthread([this, path, name, deck_index] {
            auto result = service_.load(path, name.ToStdString(), deck_index);
            CallAfter([this, name, deck_index, result = std::move(result)]() mutable {
                OnFileLoaded(name, deck_index, std::move(result));
            });
        });
    }

    void OnFileLoaded(const wxString& name, int deck_index,
                      std::expected<void, ohs::audio::LoadError>&& result)
    {
        loading_.store(false);
        if (!result.has_value()) {
            const wxString message = result.error() == ohs::audio::LoadError::file_not_found
                                         ? "Archivo no encontrado."
                                         : "No se pudo decodificar el archivo (corrupto o no soportado).";
            wxMessageBox(message, wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        play_button_->Enable(true);
        RefreshCueList();
        EnsureWaveform(deck_index);
        EnsureBpm(deck_index);
        status_->SetLabel(wxString::Format("Deck %c — Cargado: %s", deck_index == 1 ? 'B' : 'A', name));
    }

    void PlayTrack()
    {
        if (auto result = service_.play(SelectedDeck()); !result.has_value()) {
            wxMessageBox("No se pudo iniciar la reproducción.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
        }
    }

    void PauseOrResume()
    {
        const auto status = service_.snapshot(SelectedDeck()).status;
        auto result = status == ohs::audio::PlaybackStatus::paused ? service_.resume(SelectedDeck())
                                                                   : service_.pause(SelectedDeck());
        if (!result.has_value()) {
            wxMessageBox("No se pudo cambiar el estado de reproducción.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
        }
    }

    void StopTrack()
    {
        if (auto result = service_.stop(SelectedDeck()); !result.has_value()) {
            wxMessageBox("No se pudo detener la reproducción.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
        }
    }

    [[nodiscard]] int SelectedDeck() const
    {
        return deck_selector_ != nullptr ? deck_selector_->GetSelection() : 0;
    }

    void OnVolumeChanged()
    {
        const int percent = volume_slider_->GetValue();
        service_.set_volume(static_cast<float>(percent) / 100.0F);
        volume_label_->SetLabel(wxString::Format("%d%%", percent));
        config_.Write("audio/volume", percent);
        config_.Flush();
    }

    [[nodiscard]] int FaderPercent(int deck_index) const
    {
        return static_cast<int>(service_.channel_gain(deck_index) * 100.0F + 0.5F);
    }

    [[nodiscard]] static int FaderPercentFrom(float gain)
    {
        return static_cast<int>(gain * 100.0F + 0.5F);
    }

    void OnCrossfaderChanged()
    {
        const int percent = crossfader_slider_->GetValue();
        service_.set_crossfader(static_cast<float>(percent) / 100.0F);
        config_.Write("audio/crossfader", percent);
        config_.Flush();
    }

    void OnEqChanged(int band)
    {
        const int deck_index = SelectedDeck();
        const int percent = eq_sliders_[static_cast<size_t>(band)]->GetValue();
        service_.set_eq_gain(deck_index, band, static_cast<float>(percent) / 100.0F);
        const wxString key = wxString::Format("audio/eq_%s%d", deck_index == 1 ? "b" : "a", band);
        config_.Write(key, percent);
        config_.Flush();
    }

    void UpdateEqSliders()
    {
        const int deck_index = SelectedDeck();
        for (int band = 0; band < ohs::dsp::ThreeBandEq::kBandCount; ++band) {
            eq_sliders_[static_cast<size_t>(band)]->SetValue(FaderPercentFrom(service_.eq_gain(deck_index, band)));
        }
        if (cue_checkbox_ != nullptr) {
            cue_checkbox_->SetValue(service_.channel_cue(deck_index));
        }
    }

    void OnDeckSelectionChanged()
    {
        UpdateEqSliders();
        RefreshCueList();
        UpdateWaveformPanel();
    }

    void EnsureWaveform(int deck_index)
    {
        const std::filesystem::path path = service_.loaded_track_path(deck_index);
        if (path.empty()) {
            deck_waveforms_[static_cast<size_t>(deck_index)].reset();
            UpdateWaveformPanel();
            return;
        }
        const auto track_id = library_.track_id_by_path(path);
        if (!track_id.has_value()) {
            return; // pista fuera de la biblioteca: sin waveform
        }
        const auto cached = library_.waveform(*track_id);
        if (cached.has_value() && cached->has_value()) {
            deck_waveforms_[static_cast<size_t>(deck_index)] = std::move(**cached);
            UpdateWaveformPanel();
            return;
        }
        // Worker: decodifica + calcula cubos + cachea en BD + publica por CallAfter.
        waveform_thread_ = std::jthread([this, path, deck_index, track_id = *track_id] {
            auto audio = ohs::audio::load_audio_file(path);
            if (!audio.has_value()) {
                return;
            }
            auto buckets = ohs::audio::compute_waveform(*audio, 1200);
            (void)library_.store_waveform(track_id, buckets);
            CallAfter([this, deck_index, buckets = std::move(buckets)]() mutable {
                deck_waveforms_[static_cast<size_t>(deck_index)] = std::move(buckets);
                UpdateWaveformPanel();
            });
        });
    }

    void UpdateWaveformPanel()
    {
        const size_t deck_index = static_cast<size_t>(SelectedDeck());
        const auto& waveform = deck_waveforms_[deck_index];
        waveform_panel_->SetBuckets(waveform.has_value() ? *waveform : std::vector<float>{});
    }

    void OnCueChanged()
    {
        service_.set_channel_cue(SelectedDeck(), cue_checkbox_->GetValue());
    }

    // VS-03.1: escaneo recursivo de carpeta en worker; la biblioteca persiste en SQLite.
    void ImportFolder()
    {
        if (loading_.load()) {
            return;
        }
        wxDirDialog dialog(this, "Carpeta a escanear", "", wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
        if (dialog.ShowModal() != wxID_OK) {
            return;
        }
        const std::filesystem::path folder(dialog.GetPath().ToStdWstring());
        loading_.store(true);
        worker_thread_ = std::jthread([this, folder] {
            std::vector<std::filesystem::path> files;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
                if (!entry.is_regular_file()) {
                    continue;
                }
                const auto extension = entry.path().extension().string();
                if (extension == ".wav" || extension == ".mp3") {
                    files.push_back(entry.path());
                }
            }
            const auto imported = library_.import(files);
            CallAfter([this, imported = std::move(imported)]() mutable { OnImported(std::move(imported)); });
        });
    }

    void OnImported(std::expected<int, ohs::library::LibraryError>&& result)
    {
        loading_.store(false);
        if (!result.has_value()) {
            wxMessageBox("No se pudo importar la carpeta (error de biblioteca).",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        RefreshLibrary(search_box_ != nullptr ? search_box_->GetValue().ToStdString() : "");
        status_->SetLabel(wxString::Format("Importadas %d pistas nuevas.", *result));
    }

    void RefreshLibrary(const std::string& query)
    {
        library_list_->Clear();
        library_tracks_.clear();
        auto tracks = library_.search(query);
        if (!tracks.has_value()) {
            return;
        }
        for (const auto& track : *tracks) {
            const int total = static_cast<int>(track.duration_seconds + 0.5);
            library_list_->Append(wxString::Format("%s — %02d:%02d",
                                                   wxString::FromUTF8(track.title), total / 60, total % 60));
            library_tracks_.push_back(track);
        }
    }

    // VS-03.3: playlists — CRUD y contenido.
    void RefreshPlaylists()
    {
        playlist_list_->Clear();
        playlists_.clear();
        auto playlists = library_.list_playlists();
        if (!playlists.has_value()) {
            return;
        }
        for (const auto& playlist : *playlists) {
            playlist_list_->Append(wxString::Format("%s (%d)",
                                                    wxString::FromUTF8(playlist.name),
                                                    playlist.track_count));
            playlists_.push_back(playlist);
        }
        OnPlaylistSelected();
    }

    void OnPlaylistSelected()
    {
        playlist_contents_->Clear();
        playlist_tracks_.clear();
        const auto playlist = SelectedPlaylist();
        if (!playlist.has_value()) {
            return;
        }
        auto tracks = library_.playlist_tracks(*playlist);
        if (!tracks.has_value()) {
            return;
        }
        for (const auto& track : *tracks) {
            playlist_contents_->Append(wxString::FromUTF8(track.title));
            playlist_tracks_.push_back(track);
        }
    }

    [[nodiscard]] std::optional<std::int64_t> SelectedPlaylist() const
    {
        const int index = playlist_list_ != nullptr ? playlist_list_->GetSelection() : wxNOT_FOUND;
        if (index == wxNOT_FOUND || index >= static_cast<int>(playlists_.size())) {
            return std::nullopt;
        }
        return playlists_[static_cast<size_t>(index)].id;
    }

    void OnNewPlaylist()
    {
        wxTextEntryDialog dialog(this, "Nombre de la playlist:", "Nueva playlist");
        if (dialog.ShowModal() != wxID_OK || dialog.GetValue().empty()) {
            return;
        }
        if (auto result = library_.create_playlist(dialog.GetValue().ToStdString()); !result.has_value()) {
            wxMessageBox("Ya existe una playlist con ese nombre.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        RefreshPlaylists();
    }

    void OnDeletePlaylist()
    {
        const auto playlist = SelectedPlaylist();
        if (!playlist.has_value()) {
            return;
        }
        if (wxMessageBox("¿Eliminar la playlist seleccionada?", wxString(ohs::app_title()),
                         wxYES_NO | wxICON_QUESTION)
            != wxYES) {
            return;
        }
        if (auto result = library_.delete_playlist(*playlist); !result.has_value()) {
            wxMessageBox("No se pudo eliminar la playlist.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
        }
        RefreshPlaylists();
    }

    void OnAddTrackToPlaylist()
    {
        const auto playlist = SelectedPlaylist();
        const int library_index = library_list_->GetSelection();
        if (!playlist.has_value() || library_index == wxNOT_FOUND
            || library_index >= static_cast<int>(library_tracks_.size())) {
            wxMessageBox("Selecciona una playlist y una pista de la biblioteca.",
                         wxString(ohs::app_title()), wxOK | wxICON_INFORMATION);
            return;
        }
        if (auto result = library_.add_track_to_playlist(*playlist,
                                                         library_tracks_[static_cast<size_t>(library_index)].id);
            !result.has_value()) {
            wxMessageBox("No se pudo añadir la pista (¿ya está en la playlist?).",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        OnPlaylistSelected();
        RefreshPlaylists();
    }

    void OnRemoveTrackFromPlaylist()
    {
        const auto playlist = SelectedPlaylist();
        const int index = playlist_contents_->GetSelection();
        if (!playlist.has_value() || index == wxNOT_FOUND
            || index >= static_cast<int>(playlist_tracks_.size())) {
            return;
        }
        if (auto result = library_.remove_track_from_playlist(
                *playlist, playlist_tracks_[static_cast<size_t>(index)].id);
            !result.has_value()) {
            wxMessageBox("No se pudo quitar la pista.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        OnPlaylistSelected();
        RefreshPlaylists();
    }

    void OnMovePlaylistTrack(int delta)
    {
        const auto playlist = SelectedPlaylist();
        const int index = playlist_contents_->GetSelection();
        if (!playlist.has_value() || index == wxNOT_FOUND
            || index >= static_cast<int>(playlist_tracks_.size())) {
            return;
        }
        if (auto result = library_.move_track(*playlist,
                                              playlist_tracks_[static_cast<size_t>(index)].id, delta);
            !result.has_value()) {
            wxMessageBox("No se pudo mover la pista.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        OnPlaylistSelected();
        playlist_contents_->SetSelection(index + delta);
    }

    // VS-03.8: ejecución de comandos MIDI (ya en hilo de UI).
    void ExecuteMidiCommand(const ohs::midi::MidiCommand& command)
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

    void OnLimiterChanged()
    {
        service_.set_limiter_enabled(limiter_checkbox_->GetValue());
        config_.Write("audio/limiter", limiter_checkbox_->GetValue() ? 1 : 0);
        config_.Flush();
    }

    // VS-05.4: modo evento — oculta los controles avanzados (índices del sizer
    // principal); deja transport, volumen, biblioteca y estado.
    void ApplyEventMode(bool simplified)
    {
        constexpr size_t kHiddenInEventMode[] = {1, 7, 8, 9, 10, 11, 12, 13, 14, 18, 19, 20};
        for (const size_t index : kHiddenInEventMode) {
            main_sizer_->Show(index, !simplified);
        }
        main_sizer_->Layout();
    }

    // VS-03.9: exportar/importar el mapping MIDI (validación estricta al importar).
    void OnExportMapping()
    {
        wxFileDialog dialog(this, "Exportar mapping MIDI", "", "midi_mapping.json",
                            "Mapping MIDI (*.json)|*.json", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (dialog.ShowModal() != wxID_OK) {
            return;
        }
        if (auto result =
                ohs::midi::save_mapping_json(midi_.bindings(), dialog.GetPath().ToStdWstring());
            !result.has_value()) {
            wxMessageBox("No se pudo exportar el mapping.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
        }
    }

    void OnImportMapping()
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
                    ? "No se pudo leer el archivo."
                    : "El archivo no es un mapping válido (formato o valores incorrectos).";
            wxMessageBox(reason, wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        midi_.set_bindings(*loaded);
        // Guardado automático: el mapping importado queda como mapping de la app.
        if (auto result = ohs::midi::save_mapping_json(midi_.bindings(), mapping_path_); !result.has_value()) {
            wxMessageBox("Importado, pero no se pudo guardar automáticamente.",
                         wxString(ohs::app_title()), wxOK | wxICON_WARNING);
        }
        status_->SetLabel("Mapping MIDI importado.");
    }

    // VS-03.6: BPM — análisis en worker si la pista no lo tiene; edición manual.
    void EnsureBpm(int deck_index)
    {
        const std::filesystem::path path = service_.loaded_track_path(deck_index);
        if (path.empty()) {
            bpm_ctrl_->SetValue("");
            return;
        }
        const auto track_id = library_.track_id_by_path(path);
        if (!track_id.has_value()) {
            bpm_ctrl_->SetValue("");
            return;
        }
        const auto info = library_.bpm_info(*track_id);
        if (info.has_value() && info->has_value()) {
            bpm_ctrl_->SetValue(wxString::Format("%.1f", (*info)->bpm));
            return;
        }
        // Worker: decodifica + estima + cachea + publica por CallAfter.
        bpm_thread_ = std::jthread([this, path, deck_index, track_id = *track_id] {
            const auto audio = ohs::audio::load_audio_file(path);
            if (!audio.has_value()) {
                return;
            }
            const auto beat = ohs::audio::estimate_bpm(*audio);
            if (beat.bpm <= 0.0) {
                return;
            }
            (void)library_.store_bpm(track_id, {beat.bpm, beat.first_beat_offset});
            CallAfter([this, deck_index, bpm = beat.bpm] {
                if (SelectedDeck() == deck_index) {
                    bpm_ctrl_->SetValue(wxString::Format("%.1f", bpm));
                }
            });
        });
    }

    void OnSetBpm()
    {
        const std::filesystem::path path = service_.loaded_track_path(SelectedDeck());
        if (path.empty()) {
            return;
        }
        const auto track_id = library_.track_id_by_path(path);
        if (!track_id.has_value()) {
            return;
        }
        double bpm = 0.0;
        if (!bpm_ctrl_->GetValue().Trim().ToDouble(&bpm) || bpm <= 0.0) {
            wxMessageBox("Introduce un BPM válido (mayor que cero).",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        (void)library_.store_bpm(*track_id, {bpm, 0.0});
        status_->SetLabel(wxString::Format("BPM fijado: %.1f", bpm));
    }

    // VS-03.4: cues y loops del track cargado en el deck seleccionado.
    void RefreshCueList()
    {
        cue_list_->Clear();
        cue_track_id_.reset();
        const std::filesystem::path path = service_.loaded_track_path(SelectedDeck());
        if (path.empty()) {
            return;
        }
        const auto track_id = library_.track_id_by_path(path);
        if (!track_id.has_value()) {
            return; // la pista cargada no proviene de la biblioteca
        }
        cue_track_id_ = *track_id;
        const auto cues = library_.cue_points(*cue_track_id_);
        if (!cues.has_value()) {
            return;
        }
        for (const auto& cue : *cues) {
            const int total = static_cast<int>(cue.position_seconds + 0.5);
            cue_list_->Append(wxString::Format("%02d:%02d  %s", total / 60, total % 60,
                                               wxString::FromUTF8(cue.name)));
        }
    }

    void OnMarkCue()
    {
        if (!cue_track_id_.has_value()) {
            wxMessageBox("Carga una pista de la biblioteca en el deck para marcar cues.",
                         wxString(ohs::app_title()), wxOK | wxICON_INFORMATION);
            return;
        }
        const double position = service_.snapshot(SelectedDeck()).position_seconds;
        if (auto result = library_.add_cue_point(*cue_track_id_, position, ""); !result.has_value()) {
            wxMessageBox("No se pudo marcar el cue (posición fuera de la pista).",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        RefreshCueList();
    }

    void OnMarkLoop()
    {
        if (!cue_track_id_.has_value()) {
            wxMessageBox("Carga una pista de la biblioteca en el deck para marcar loops.",
                         wxString(ohs::app_title()), wxOK | wxICON_INFORMATION);
            return;
        }
        const double start = service_.snapshot(SelectedDeck()).position_seconds;
        if (auto result = library_.add_loop(*cue_track_id_, start, start + 8.0, "");
            !result.has_value()) {
            wxMessageBox(result.error() == ohs::library::LibraryError::out_of_range
                             ? "El loop se sale de la pista."
                             : "No se pudo marcar el loop.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        RefreshCueList();
    }

    void OnFaderChanged(int deck_index, wxSlider* slider)
    {
        const int percent = slider->GetValue();
        service_.set_channel_gain(deck_index, static_cast<float>(percent) / 100.0F);
        const wxString key = deck_index == 1 ? "audio/fader_b" : "audio/fader_a";
        config_.Write(key, percent);
        config_.Flush();
    }

    void PollPlaybackStatus()
    {
        const int deck_index = SelectedDeck();
        const auto view = service_.snapshot(deck_index);

        // Recuperación automática ante pérdida de dispositivo (VS-01.9), en hilo de UI.
        if (view.device_lost && !device_lost_handled_) {
            device_lost_handled_ = true;
            app_logger.error("dispositivo de salida perdido; iniciando recuperación");
            wxMessageBox("Se perdió el dispositivo de salida; intentando recuperar...",
                         wxString(ohs::app_title()), wxOK | wxICON_WARNING);
            const wxString saved = config_.Read("audio/output_device_id", wxString());
            if (service_.recover(saved.ToStdString()).has_value()) {
                UpdateDeviceStatus(true);
            } else {
                status_->SetLabel("Sin salida de audio (fallo de dispositivo). "
                                  "Pulsa 'Usar dispositivo' para reintentar.");
            }
        } else if (!view.device_lost) {
            device_lost_handled_ = false;
        }

        const wxString track = wxString::FromUTF8(view.track_name);

        // Suavizado visual del medidor: decaimiento en la presentación, no en el motor.
        const int target_left = static_cast<int>(view.level_left * 100.0F + 0.5F);
        const int target_right = static_cast<int>(view.level_right * 100.0F + 0.5F);
        level_left_gauge_->SetValue(std::max(target_left, level_left_gauge_->GetValue() * 7 / 10));
        level_right_gauge_->SetValue(std::max(target_right, level_right_gauge_->GetValue() * 7 / 10));

        // La etiqueta se reconstruye completa en cada sondeo: nunca se acumula.
        const wxString deck_prefix = "Deck " + wxString::FromUTF8(view.deck_id) + " — ";
        wxString label;
        switch (view.status) {
        case ohs::audio::PlaybackStatus::playing:
            label = deck_prefix + "Reproduciendo: " + track + "  " + FormatTime(view.position_seconds) + " / "
                    + FormatTime(view.duration_seconds);
            pause_button_->SetLabel("&Pausar");
            break;
        case ohs::audio::PlaybackStatus::paused:
            label = deck_prefix + "En pausa: " + track + "  " + FormatTime(view.position_seconds) + " / "
                    + FormatTime(view.duration_seconds);
            pause_button_->SetLabel("&Reanudar");
            break;
        case ohs::audio::PlaybackStatus::finished:
            if (service_.has_track(deck_index)) {
                label = deck_prefix + "Reproducción finalizada: " + track;
            }
            pause_button_->SetLabel("&Pausar");
            break;
        case ohs::audio::PlaybackStatus::idle:
            label = service_.has_track(deck_index) ? deck_prefix + "Detenido: " + track
                                                   : DeviceStatusText();
            pause_button_->SetLabel("&Pausar");
            break;
        }
        if (view.cue_active) {
            label += wxString::Format(
                "  |  Cue: L %d%% R %d%%",
                static_cast<int>(view.cue_level_left * 100.0F + 0.5F),
                static_cast<int>(view.cue_level_right * 100.0F + 0.5F));
        }
        status_->SetLabel(label);
        pause_button_->Enable(view.status == ohs::audio::PlaybackStatus::playing
                              || view.status == ohs::audio::PlaybackStatus::paused);
        stop_button_->Enable(view.status != ohs::audio::PlaybackStatus::idle);
    }

    static wxString FormatTime(double seconds)
    {
        const int total = static_cast<int>(seconds + 0.5);
        return wxString::Format("%02d:%02d", total / 60, total % 60);
    }

    [[nodiscard]] wxString DeviceStatusText() const
    {
        if (auto active = engine_.active_device(); active.has_value()) {
            wxString text = "Salida activa: " + wxString::FromUTF8(active->name);
            if (device_fell_back_) {
                text += "  (dispositivo guardado no disponible; usando predeterminado)";
            }
            return text;
        }
        return "Sin salida abierta";
    }

    void UpdateDeviceStatus(bool fell_back)
    {
        device_fell_back_ = fell_back;
        status_->SetLabel(DeviceStatusText());
    }

    ohs::audio::AudioEngine& engine_;
    ohs::app::PlaybackService& service_;
    ohs::library::LibraryManager& library_;
    ohs::midi::MidiEngine& midi_;
    std::filesystem::path mapping_path_;
    wxFileConfig& config_;
    ohs::app::LightingService& lighting_;
    wxListBox* device_list_ = nullptr;
    wxListBox* library_list_ = nullptr;
    wxTextCtrl* search_box_ = nullptr;
    wxListBox* playlist_list_ = nullptr;
    wxListBox* playlist_contents_ = nullptr;
    std::vector<ohs::library::LibraryTrack> library_tracks_;
    std::vector<ohs::library::LibraryTrack> playlist_tracks_;
    std::vector<ohs::library::Playlist> playlists_;
    wxButton* play_button_ = nullptr;
    wxButton* pause_button_ = nullptr;
    wxButton* stop_button_ = nullptr;
    wxSlider* volume_slider_ = nullptr;
    wxStaticText* volume_label_ = nullptr;
    wxSlider* fader_slider_a_ = nullptr;
    wxSlider* fader_slider_b_ = nullptr;
    wxSlider* crossfader_slider_ = nullptr;
    std::array<wxSlider*, ohs::dsp::ThreeBandEq::kBandCount> eq_sliders_{};
    wxCheckBox* cue_checkbox_ = nullptr;
    wxCheckBox* limiter_checkbox_ = nullptr;
    wxCheckBox* event_mode_checkbox_ = nullptr;
    wxBoxSizer* main_sizer_ = nullptr;
    wxTextCtrl* bpm_ctrl_ = nullptr;
    wxListBox* cue_list_ = nullptr;
    std::optional<std::int64_t> cue_track_id_;
    WaveformPanel* waveform_panel_ = nullptr;
    LightingPanel* lighting_panel_ = nullptr;
    std::array<std::optional<std::vector<float>>, 2> deck_waveforms_;
    wxGauge* level_left_gauge_ = nullptr;
    wxGauge* level_right_gauge_ = nullptr;
    wxRadioBox* deck_selector_ = nullptr;
    wxStaticText* status_ = nullptr;
    std::vector<ohs::audio::AudioDeviceInfo> devices_;
    wxTimer status_timer_;
    std::atomic_bool loading_{false};
    bool device_lost_handled_ = false;
    bool device_fell_back_ = false;
    // Declarado último: se destruye (y espera) al worker antes que los demás miembros.
    std::optional<std::jthread> worker_thread_;
    std::optional<std::jthread> waveform_thread_;
    std::optional<std::jthread> bpm_thread_;
};

class App final : public wxApp
{
public:
    bool OnInit() override
    {
        if (auto result = engine_.init(); !result.has_value()) {
            wxMessageBox("No se pudo inicializar el motor de audio.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return false;
        }

        config_ = std::make_unique<wxFileConfig>(
            "ohs-audio-manager", "OHS", wxStandardPaths::Get().GetUserConfigDir() + "/ohs-audio-manager.conf");

        const std::filesystem::path data_dir = wxStandardPaths::Get().GetUserDataDir().ToStdWstring();
        std::filesystem::create_directories(data_dir);
        (void)app_logger.start(data_dir / "ohs-audio-manager.log");
        app_logger.info("aplicación iniciada");
        library_ = std::make_unique<ohs::library::LibraryManager>(data_dir / "library.db");

        // VS-06.5: iluminación sobre la MISMA library.db (segunda conexión; las
        // tablas de iluminación son propias e independientes). Destino sACN persistido.
        lighting_ = std::make_unique<ohs::app::LightingService>(
            data_dir / "library.db",
            config_->Read("lighting/sacn_host", wxString("127.0.0.1")).ToStdString(),
            static_cast<std::uint16_t>(config_->Read("lighting/sacn_port", 5568)));

        // Mapping MIDI persistente (VS-03.9): carga si existe, default si no.
        mapping_path_ = data_dir / "midi_mapping.json";
        if (std::filesystem::exists(mapping_path_)) {
            auto loaded = ohs::midi::load_mapping_json(mapping_path_);
            if (loaded.has_value()) {
                midi_.set_bindings(*loaded);
            }
        } else {
            (void)ohs::midi::save_mapping_json(midi_.bindings(), mapping_path_);
        }

        service_.set_volume(static_cast<float>(config_->Read("audio/volume", 100)) / 100.0F);
        service_.set_channel_gain(0, static_cast<float>(config_->Read("audio/fader_a", 100)) / 100.0F);
        service_.set_channel_gain(1, static_cast<float>(config_->Read("audio/fader_b", 100)) / 100.0F);
        service_.set_crossfader(static_cast<float>(config_->Read("audio/crossfader", 50)) / 100.0F);
        service_.set_limiter_enabled(config_->Read("audio/limiter", 1) != 0);
        for (int deck_index = 0; deck_index < 2; ++deck_index) {
            const wxString deck_key = deck_index == 1 ? "b" : "a";
            for (int band = 0; band < ohs::dsp::ThreeBandEq::kBandCount; ++band) {
                service_.set_eq_gain(
                    deck_index, band,
                    static_cast<float>(config_->Read(wxString::Format("audio/eq_%s%d", deck_key, band), 100))
                        / 100.0F);
            }
        }

        bool selection_fell_back = false;
        auto devices = engine_.list_devices();
        if (devices.has_value()) {
            const wxString saved = config_->Read("audio/output_device_id", wxString());
            const auto resolution =
                ohs::audio::resolve_selected_device(saved.ToStdString(), *devices);
            selection_fell_back = resolution.fell_back;
            if (resolution.device != nullptr) {
                (void)engine_.open_output(resolution.device->backend_id);
            }
        }

        auto* frame = new Frame(engine_, service_, *library_, midi_, mapping_path_, *config_,
                                selection_fell_back, *lighting_);
        frame->Show(true);
        return true;
    }

    int OnExit() override
    {
        app_logger.info("aplicación apagada");
        app_logger.stop();
        (void)engine_.shutdown();
        return wxApp::OnExit();
    }

private:
    ohs::audio::AudioEngine engine_;
    ohs::app::PlaybackService service_{engine_};
    std::unique_ptr<ohs::library::LibraryManager> library_;
    std::unique_ptr<ohs::app::LightingService> lighting_;
    ohs::midi::MidiEngine midi_;
    std::filesystem::path mapping_path_;
    std::unique_ptr<wxFileConfig> config_;
};

} // namespace

wxIMPLEMENT_APP(App);
