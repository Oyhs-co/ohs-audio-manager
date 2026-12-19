#include "lighting_panel.hpp"

#include "theme.hpp"
#include "themed_button.hpp"

#include <wx/fileconf.h>

#include <ohs/version.hpp>

#include <string>

namespace ohs::ui {

LightingPanel::LightingPanel(wxWindow* parent, ohs::app::LightingService& service, wxFileConfig& config)
    : wxPanel(parent, wxID_ANY)
    , service_(service)
    , config_(config)
{
    auto* root = new wxBoxSizer(wxVERTICAL);
    root->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8("Iluminación (panel provisional):")), 0,
              wxBOTTOM, 4);

    auto* columns = new wxBoxSizer(wxHORIZONTAL);

    auto* fixtures_column = new wxBoxSizer(wxVERTICAL);
    fixtures_column->Add(new wxStaticText(this, wxID_ANY, "Fixtures:"), 0, wxBOTTOM, 2);
    fixture_list_ = new wxListBox(this, wxID_ANY);
    fixture_list_->SetMinSize(wxSize(-1, FromDIP(90)));
    fixtures_column->Add(fixture_list_, 1, wxEXPAND | wxBOTTOM, 4);
    auto* new_fixture_button = new ThemedButton(this, "Nuevo fixture...");
    auto* delete_fixture_button = new ThemedButton(this, "Eliminar fixture");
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
    scene_list_->SetMinSize(wxSize(-1, FromDIP(90)));
    scenes_column->Add(scene_list_, 1, wxEXPAND | wxBOTTOM, 4);
    auto* new_scene_button = new ThemedButton(this, "Nueva escena...");
    auto* delete_scene_button = new ThemedButton(this, "Eliminar escena");
    auto* assign_button = new ThemedButton(this, "Asignar canales");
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
    sequence_row->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8("Duración de paso (ms):")), 0,
                      wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    step_duration_ = new wxSpinCtrl(this, wxID_ANY, wxString(), wxDefaultPosition, wxDefaultSize,
                                    wxSP_ARROW_KEYS, 100, 60000, 1000);
    sequence_row->Add(step_duration_, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 12);
    auto* start_sequence_button = new ThemedButton(this, "Iniciar secuencia");
    auto* stop_sequence_button = new ThemedButton(this, "Detener secuencia");
    start_sequence_button->Bind(wxEVT_BUTTON, [this](auto&) { OnStartSequence(); });
    stop_sequence_button->Bind(wxEVT_BUTTON, [this](auto&) { OnStopSequence(); });
    sequence_row->Add(start_sequence_button, 0, wxRIGHT, 8);
    sequence_row->Add(stop_sequence_button, 0);
    root->Add(sequence_row, 0, wxEXPAND | wxBOTTOM, 8);

    auto* sacn_row = new wxBoxSizer(wxHORIZONTAL);
    sacn_row->Add(new wxStaticText(this, wxID_ANY, "sACN host:"), 0,
                  wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    host_ctrl_ = new wxTextCtrl(this, wxID_ANY,
                                wxString::FromUTF8(service_.destination_host().c_str()));
    sacn_row->Add(host_ctrl_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
    sacn_row->Add(new wxStaticText(this, wxID_ANY, "Puerto:"), 0,
                  wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    port_ctrl_ = new wxSpinCtrl(this, wxID_ANY, wxString(), wxDefaultPosition, wxDefaultSize,
                                wxSP_ARROW_KEYS, 1, 65535,
                                static_cast<int>(service_.destination_port()));
    sacn_row->Add(port_ctrl_, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 12);
    auto* test_button = new ThemedButton(this, wxString::FromUTF8("Probar envío"));
    test_button->Bind(wxEVT_BUTTON, [this](auto&) { OnTestSend(); });
    sacn_row->Add(test_button, 0, wxALIGN_CENTRE_VERTICAL);
    root->Add(sacn_row, 0, wxEXPAND | wxBOTTOM, 8);

    status_ = new wxStaticText(this, wxID_ANY, wxString());
    root->Add(status_, 0, wxEXPAND);
    SetSizer(root);
    // shortcut: listas y spinners conservan detalles nativos de selección/flechas
    // en MSW; crear controles temáticos solo si una revisión visual lo requiere.
    ApplyThemeTree(this, kDefaultTheme.surface_bg, kDefaultTheme.text_primary);
    ApplyTheme(status_, kDefaultTheme.surface_bg, kDefaultTheme.text_secondary);

    RefreshFixtures();
    RefreshScenes();
}

void LightingPanel::RefreshFixtures()
{
    fixture_list_->Clear();
    fixture_ids_.clear();
    auto fixtures = service_.list_fixtures();
    if (!fixtures.has_value()) {
        SetStatus(wxString::FromUTF8("No se pudieron listar los fixtures: ") + ErrorText(fixtures.error()));
        return;
    }
    for (const auto& fixture : *fixtures) {
        fixture_list_->Append(wxString::Format(
            wxString::FromUTF8("%s  [%s]  universo %d, dirección %d, %d canal(es)"),
            wxString::FromUTF8(fixture.name),
            fixture.type == ohs::lighting::FixtureType::rgb ? "RGB" : "Dimmer",
            fixture.universe, fixture.address, fixture.channel_count));
        fixture_ids_.push_back(fixture.id);
    }
}

void LightingPanel::RefreshScenes()
{
    scene_list_->Clear();
    scene_ids_.clear();
    auto scenes = service_.list_scenes();
    if (!scenes.has_value()) {
        SetStatus(wxString::FromUTF8("No se pudieron listar las escenas: ") + ErrorText(scenes.error()));
        return;
    }
    for (const auto& scene : *scenes) {
        scene_list_->Append(wxString::FromUTF8(scene.name));
        scene_ids_.push_back(scene.id);
    }
}

std::optional<std::int64_t> LightingPanel::SelectedFixtureId() const
{
    const int index = fixture_list_->GetSelection();
    if (index == wxNOT_FOUND || index >= static_cast<int>(fixture_ids_.size())) {
        return std::nullopt;
    }
    return fixture_ids_[static_cast<size_t>(index)];
}

std::optional<std::int64_t> LightingPanel::SelectedSceneId() const
{
    const int index = scene_list_->GetSelection();
    if (index == wxNOT_FOUND || index >= static_cast<int>(scene_ids_.size())) {
        return std::nullopt;
    }
    return scene_ids_[static_cast<size_t>(index)];
}

void LightingPanel::OnCreateFixture()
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
    grid->Add(new wxStaticText(&dialog, wxID_ANY, wxString::FromUTF8("Dirección (1-512):")), 0,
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
    // shortcut: Aceptar/Cancelar conservan el render nativo de MSW; migrarlos a
    // ThemedButton si el tema del sistema no respeta fondo y texto aplicados.
    ApplyThemeTree(&dialog, kDefaultTheme.surface_bg, kDefaultTheme.text_primary);
    if (dialog.ShowModal() != wxID_OK || name->GetValue().empty()) {
        return;
    }

    ohs::lighting::Fixture fixture;
    // El nombre viaja como UTF-8 a la base de datos (VS-07.1).
    fixture.name = name->GetValue().ToStdString(wxConvUTF8);
    fixture.type =
        type->GetSelection() == 1 ? ohs::lighting::FixtureType::rgb : ohs::lighting::FixtureType::dimmer;
    fixture.universe = static_cast<std::uint16_t>(universe->GetValue());
    fixture.address = static_cast<std::uint16_t>(address->GetValue());
    fixture.channel_count = static_cast<std::uint16_t>(channels->GetValue());
    if (auto result = service_.create_fixture(fixture); !result.has_value()) {
        SetStatus(wxString::FromUTF8("No se pudo crear el fixture: ") + ErrorText(result.error()));
        return;
    }
    RefreshFixtures();
}

void LightingPanel::OnDeleteFixture()
{
    const auto id = SelectedFixtureId();
    if (!id.has_value()) {
        return;
    }
    if (wxMessageBox(wxString::FromUTF8("¿Eliminar el fixture seleccionado?"),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxYES_NO | wxICON_QUESTION)
        != wxYES) {
        return;
    }
    if (auto result = service_.delete_fixture(*id); !result.has_value()) {
        SetStatus(wxString::FromUTF8("No se pudo eliminar el fixture: ") + ErrorText(result.error()));
        return;
    }
    RefreshFixtures();
}

void LightingPanel::OnCreateScene()
{
    wxTextEntryDialog dialog(this, "Nombre de la escena:", "Nueva escena");
    if (dialog.ShowModal() != wxID_OK || dialog.GetValue().empty()) {
        return;
    }
    // El nombre viaja como UTF-8 a la base de datos (VS-07.1).
    if (auto result = service_.create_scene(dialog.GetValue().ToStdString(wxConvUTF8)); !result.has_value()) {
        SetStatus(wxString::FromUTF8("No se pudo crear la escena: ") + ErrorText(result.error()));
        return;
    }
    RefreshScenes();
}

void LightingPanel::OnDeleteScene()
{
    const auto id = SelectedSceneId();
    if (!id.has_value()) {
        return;
    }
    if (wxMessageBox(wxString::FromUTF8("¿Eliminar la escena seleccionada?"),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxYES_NO | wxICON_QUESTION)
        != wxYES) {
        return;
    }
    if (auto result = service_.delete_scene(*id); !result.has_value()) {
        SetStatus(wxString::FromUTF8("No se pudo eliminar la escena: ") + ErrorText(result.error()));
        return;
    }
    RefreshScenes();
}

// Captura por defecto: un canal por cada canal DMX de cada fixture con valor
// fijo 255 (reemplaza el contenido previo de la escena).
void LightingPanel::OnAssignChannels()
{
    const auto scene_id = SelectedSceneId();
    if (!scene_id.has_value()) {
        SetStatus(wxString::FromUTF8("Selecciona una escena para asignar canales."));
        return;
    }
    auto result = service_.assign_fixture_channels(*scene_id, 255);
    if (!result.has_value()) {
        SetStatus(wxString::FromUTF8("No se pudieron asignar los canales: ") + ErrorText(result.error()));
        return;
    }
    SetStatus(wxString::Format("Escena actualizada: %d canal(es) de fixtures con valor 255.", *result));
}

void LightingPanel::OnStartSequence()
{
    ApplyDestination();
    if (!service_.start_sequence(step_duration_->GetValue(), 0)) {
        SetStatus(wxString::FromUTF8("No se pudo iniciar la secuencia (crea escenas o detén la actual)."));
        return;
    }
    SetStatus(wxString::FromUTF8("Secuencia en marcha: todas las escenas, en bucle."));
}

void LightingPanel::OnStopSequence()
{
    service_.stop_sequence();
    SetStatus(wxString::FromUTF8("Secuencia detenida."));
}

void LightingPanel::OnTestSend()
{
    // La secuencia y el envío de prueba competirían por el emisor (VS-06.4).
    if (service_.sequence_running()) {
        SetStatus(wxString::FromUTF8("Detén la secuencia antes de probar el envío."));
        return;
    }
    const auto scene_id = SelectedSceneId();
    if (!scene_id.has_value()) {
        SetStatus(wxString::FromUTF8("Selecciona una escena para probar el envío."));
        return;
    }
    ApplyDestination();
    auto result = service_.apply_scene_now(*scene_id);
    if (!result.has_value()) {
        SetStatus(wxString::FromUTF8("No se pudo aplicar la escena: ") + ErrorText(result.error()));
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
void LightingPanel::ApplyDestination()
{
    // El host viaja como UTF-8 al servicio (VS-07.1).
    const std::string host = host_ctrl_->GetValue().ToStdString(wxConvUTF8);
    const auto port = static_cast<std::uint16_t>(port_ctrl_->GetValue());
    service_.set_destination(host, port);
    config_.Write("lighting/sacn_host", wxString::FromUTF8(host));
    config_.Write("lighting/sacn_port", port_ctrl_->GetValue());
    config_.Flush();
}

void LightingPanel::SetStatus(const wxString& text)
{
    ApplyTheme(status_, kDefaultTheme.surface_bg, kDefaultTheme.text_secondary);
    status_->SetLabel(text);
}

wxString LightingPanel::ErrorText(ohs::lighting::LightingError error)
{
    switch (error) {
    case ohs::lighting::LightingError::cannot_open:
        return wxString::FromUTF8("no se pudo abrir la base de datos de iluminación");
    case ohs::lighting::LightingError::query_failed:
        return wxString::FromUTF8("error de base de datos");
    case ohs::lighting::LightingError::invalid_fixture:
        return wxString::FromUTF8("datos del fixture inválidos (revisa universo, dirección y canales)");
    case ohs::lighting::LightingError::duplicate_name:
        return wxString::FromUTF8("ya existe un elemento con ese nombre");
    case ohs::lighting::LightingError::not_found:
        return wxString::FromUTF8("no se encontró el elemento");
    }
    return wxString::FromUTF8("error desconocido");
}

} // namespace ohs::ui
