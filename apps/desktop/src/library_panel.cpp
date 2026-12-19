#include "library_panel.hpp"

#include "theme.hpp"
#include "themed_button.hpp"

#include <ohs/version.hpp>

namespace ohs::ui {

namespace {

// La biblioteca guarda rutas UTF-8 en Windows (generic_u8string) y nativas en
// el resto; reconstruye std::filesystem::path sin pasar por el codepage ANSI.
std::filesystem::path PathFromLibrary(const std::string& stored)
{
#ifdef _WIN32
    return std::filesystem::path(reinterpret_cast<const char8_t*>(stored.c_str()));
#else
    return std::filesystem::path(stored);
#endif
}

} // namespace

LibraryPanel::LibraryPanel(wxWindow* parent, ohs::library::LibraryManager& library,
                           LoadIntoDeck load_into_deck, ReportStatus report_status)
    : wxPanel(parent, wxID_ANY)
    , library_(library)
    , load_into_deck_(std::move(load_into_deck))
    , report_status_(std::move(report_status))
{
    auto* root = new wxBoxSizer(wxVERTICAL);
    root->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8("Biblioteca:")), 0, wxBOTTOM, 2);

    // Búsqueda en vivo (VS-03.2): filtra la lista por título en cada pulsación.
    auto* search_row = new wxBoxSizer(wxHORIZONTAL);
    search_row->Add(new wxStaticText(this, wxID_ANY, "Buscar:"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    search_box_ = new wxTextCtrl(this, wxID_ANY, wxString());
    search_box_->Bind(wxEVT_TEXT, [this](auto&) { RefreshLibrary(search_box_->GetValue().ToStdString(wxConvUTF8)); });
    search_row->Add(search_box_, 1, wxALIGN_CENTRE_VERTICAL);
    root->Add(search_row, 0, wxEXPAND | wxBOTTOM, 4);

    track_list_ = new wxListBox(this, wxID_ANY);
    root->Add(track_list_, 1, wxEXPAND | wxBOTTOM, 4);

    auto* file_buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* load_a_button = new ThemedButton(this, "Cargar archivo en A...");
    auto* load_b_button = new ThemedButton(this, "Cargar archivo en B...");
    auto* import_button = new ThemedButton(this, "Importar &carpeta...");
    load_a_button->Bind(wxEVT_BUTTON, [this](auto&) { LoadFileInto(0); });
    load_b_button->Bind(wxEVT_BUTTON, [this](auto&) { LoadFileInto(1); });
    import_button->Bind(wxEVT_BUTTON, [this](auto&) { ImportFolder(); });
    file_buttons->Add(load_a_button, 0, wxRIGHT, 8);
    file_buttons->Add(load_b_button, 0);
    root->Add(file_buttons, 0, wxBOTTOM, 4);

    // Dos filas equilibradas: importación y selección caben también a 1280 px.
    auto* deck_buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* into_a_button = new ThemedButton(this, wxString::FromUTF8("Selección → A"));
    auto* into_b_button = new ThemedButton(this, wxString::FromUTF8("Selección → B"));
    into_a_button->Bind(wxEVT_BUTTON, [this](auto&) { LoadSelectedInto(0); });
    into_b_button->Bind(wxEVT_BUTTON, [this](auto&) { LoadSelectedInto(1); });
    deck_buttons->Add(import_button, 0, wxRIGHT, 8);
    deck_buttons->Add(into_a_button, 0, wxRIGHT, 8);
    deck_buttons->Add(into_b_button, 0);
    root->Add(deck_buttons, 0);

    SetSizer(root);
    ApplyThemeTree(this, kDefaultTheme.surface_bg, kDefaultTheme.text_primary);
    RefreshLibrary("");
}

void LibraryPanel::RefreshLibrary(const std::string& query)
{
    track_list_->Clear();
    tracks_.clear();
    auto tracks = library_.search(query);
    if (!tracks.has_value()) {
        return;
    }
    for (const auto& track : *tracks) {
        const int total = static_cast<int>(track.duration_seconds + 0.5);
        track_list_->Append(wxString::Format(wxString::FromUTF8("%s — %02d:%02d"),
                                             wxString::FromUTF8(track.title), total / 60, total % 60));
        tracks_.push_back(track);
    }
}

std::optional<std::int64_t> LibraryPanel::SelectedTrackId() const
{
    const auto index = SelectedTrackIndex();
    if (!index.has_value()) {
        return std::nullopt;
    }
    return tracks_[*index].id;
}

std::optional<std::size_t> LibraryPanel::SelectedTrackIndex() const
{
    const int index = track_list_->GetSelection();
    if (index == wxNOT_FOUND || index >= static_cast<int>(tracks_.size())) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(index);
}

void LibraryPanel::LoadFileInto(const int deck_index)
{
    wxFileDialog dialog(this, wxString::FromUTF8("Abrir archivo de audio"), "", "",
                        wxString::FromUTF8("Audio (WAV/MP3)|*.wav;*.mp3|WAV|*.wav|MP3|*.mp3|Todos los archivos|*.*"),
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() != wxID_OK) {
        return;
    }
    const std::filesystem::path path(dialog.GetPath().ToStdWstring());
    load_into_deck_(deck_index, path, dialog.GetFilename());
}

void LibraryPanel::LoadSelectedInto(const int deck_index)
{
    const auto index = SelectedTrackIndex();
    if (!index.has_value()) {
        wxMessageBox(wxString::FromUTF8("Selecciona primero una pista de la biblioteca."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_INFORMATION);
        return;
    }
    const auto& track = tracks_[*index];
    load_into_deck_(deck_index, PathFromLibrary(track.path), wxString::FromUTF8(track.title));
}

// VS-03.1: escaneo recursivo de carpeta en worker; la biblioteca persiste en SQLite.
void LibraryPanel::ImportFolder()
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
    import_thread_ = std::jthread([this, folder] {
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

void LibraryPanel::OnImported(std::expected<int, ohs::library::LibraryError>&& result)
{
    loading_.store(false);
    if (!result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo importar la carpeta (error de biblioteca)."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    RefreshLibrary(search_box_->GetValue().ToStdString(wxConvUTF8));
    report_status_(wxString::Format("Importadas %d pistas nuevas.", *result));
}

} // namespace ohs::ui
