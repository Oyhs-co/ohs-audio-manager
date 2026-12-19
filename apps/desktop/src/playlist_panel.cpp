#include "playlist_panel.hpp"

#include "theme.hpp"
#include "themed_button.hpp"

#include <ohs/version.hpp>

namespace ohs::ui {

PlaylistPanel::PlaylistPanel(wxWindow* parent, ohs::library::LibraryManager& library,
                             SelectedLibraryTrack selected_library_track)
    : wxPanel(parent, wxID_ANY)
    , library_(library)
    , selected_library_track_(std::move(selected_library_track))
{
    auto* root = new wxBoxSizer(wxVERTICAL);
    root->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8("Playlists:")), 0, wxBOTTOM, 2);

    auto* lists_row = new wxBoxSizer(wxHORIZONTAL);
    playlist_list_ = new wxListBox(this, wxID_ANY);
    playlist_list_->Bind(wxEVT_LISTBOX, [this](auto&) { OnPlaylistSelected(); });
    lists_row->Add(playlist_list_, 1, wxEXPAND | wxRIGHT, 8);
    content_list_ = new wxListBox(this, wxID_ANY);
    lists_row->Add(content_list_, 1, wxEXPAND);
    root->Add(lists_row, 1, wxEXPAND | wxBOTTOM, 4);

    auto* new_playlist_button = new ThemedButton(this, "Nueva &lista...");
    auto* delete_playlist_button = new ThemedButton(this, "&Eliminar lista");
    auto* add_track_button = new ThemedButton(this, wxString::FromUTF8("&Añadir pista"));
    auto* remove_track_button = new ThemedButton(this, "&Quitar pista");
    auto* up_button = new ThemedButton(this, "Su&bir");
    auto* down_button = new ThemedButton(this, "&Bajar");
    new_playlist_button->Bind(wxEVT_BUTTON, [this](auto&) { OnNewPlaylist(); });
    delete_playlist_button->Bind(wxEVT_BUTTON, [this](auto&) { OnDeletePlaylist(); });
    add_track_button->Bind(wxEVT_BUTTON, [this](auto&) { OnAddTrackToPlaylist(); });
    remove_track_button->Bind(wxEVT_BUTTON, [this](auto&) { OnRemoveTrackFromPlaylist(); });
    up_button->Bind(wxEVT_BUTTON, [this](auto&) { OnMovePlaylistTrack(-1); });
    down_button->Bind(wxEVT_BUTTON, [this](auto&) { OnMovePlaylistTrack(1); });

    // Acciones de lista y de pistas en filas independientes para evitar cortes.
    auto* playlist_buttons = new wxBoxSizer(wxHORIZONTAL);
    playlist_buttons->Add(new_playlist_button, 0, wxRIGHT, 8);
    playlist_buttons->Add(delete_playlist_button, 0);
    root->Add(playlist_buttons, 0, wxBOTTOM, 4);

    auto* track_buttons = new wxBoxSizer(wxHORIZONTAL);
    track_buttons->Add(add_track_button, 0, wxRIGHT, 8);
    track_buttons->Add(remove_track_button, 0, wxRIGHT, 8);
    track_buttons->Add(up_button, 0, wxRIGHT, 8);
    track_buttons->Add(down_button, 0);
    root->Add(track_buttons, 0);

    SetSizer(root);
    ApplyThemeTree(this, kDefaultTheme.surface_bg, kDefaultTheme.text_primary);
    RefreshPlaylists();
}

void PlaylistPanel::RefreshPlaylists()
{
    // Conserva la selección activa: sin esto, añadir/quitar/mover perdía la
    // playlist seleccionada en cada refresco.
    const int selected = playlist_list_->GetSelection();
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
    if (selected != wxNOT_FOUND && selected < static_cast<int>(playlists_.size())) {
        playlist_list_->SetSelection(selected);
    }
    OnPlaylistSelected();
}

void PlaylistPanel::OnPlaylistSelected()
{
    content_list_->Clear();
    content_tracks_.clear();
    const auto playlist = SelectedPlaylist();
    if (!playlist.has_value()) {
        return;
    }
    auto tracks = library_.playlist_tracks(*playlist);
    if (!tracks.has_value()) {
        return;
    }
    for (const auto& track : *tracks) {
        content_list_->Append(wxString::FromUTF8(track.title));
        content_tracks_.push_back(track);
    }
}

std::optional<std::int64_t> PlaylistPanel::SelectedPlaylist() const
{
    const int index = playlist_list_->GetSelection();
    if (index == wxNOT_FOUND || index >= static_cast<int>(playlists_.size())) {
        return std::nullopt;
    }
    return playlists_[static_cast<size_t>(index)].id;
}

void PlaylistPanel::OnNewPlaylist()
{
    wxTextEntryDialog dialog(this, "Nombre de la playlist:", "Nueva playlist");
    if (dialog.ShowModal() != wxID_OK || dialog.GetValue().empty()) {
        return;
    }
    // El nombre viaja como UTF-8 a la base de datos (VS-07.1).
    if (auto result = library_.create_playlist(dialog.GetValue().ToStdString(wxConvUTF8)); !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("Ya existe una playlist con ese nombre."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    RefreshPlaylists();
}

void PlaylistPanel::OnDeletePlaylist()
{
    const auto playlist = SelectedPlaylist();
    if (!playlist.has_value()) {
        return;
    }
    if (wxMessageBox(wxString::FromUTF8("¿Eliminar la playlist seleccionada?"),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxYES_NO | wxICON_QUESTION)
        != wxYES) {
        return;
    }
    if (auto result = library_.delete_playlist(*playlist); !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo eliminar la playlist."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
    }
    RefreshPlaylists();
}

void PlaylistPanel::OnAddTrackToPlaylist()
{
    const auto playlist = SelectedPlaylist();
    const auto track_id = selected_library_track_();
    if (!playlist.has_value() || !track_id.has_value()) {
        wxMessageBox(wxString::FromUTF8("Selecciona una playlist y una pista de la biblioteca."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_INFORMATION);
        return;
    }
    if (auto result = library_.add_track_to_playlist(*playlist, *track_id); !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo añadir la pista (¿ya está en la playlist?)."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    OnPlaylistSelected();
    RefreshPlaylists();
}

void PlaylistPanel::OnRemoveTrackFromPlaylist()
{
    const auto playlist = SelectedPlaylist();
    const int index = content_list_->GetSelection();
    if (!playlist.has_value() || index == wxNOT_FOUND
        || index >= static_cast<int>(content_tracks_.size())) {
        return;
    }
    if (auto result = library_.remove_track_from_playlist(
            *playlist, content_tracks_[static_cast<size_t>(index)].id);
        !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo quitar la pista."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    OnPlaylistSelected();
    RefreshPlaylists();
}

void PlaylistPanel::OnMovePlaylistTrack(const int delta)
{
    const auto playlist = SelectedPlaylist();
    const int index = content_list_->GetSelection();
    if (!playlist.has_value() || index == wxNOT_FOUND
        || index >= static_cast<int>(content_tracks_.size())) {
        return;
    }
    if (auto result = library_.move_track(*playlist,
                                          content_tracks_[static_cast<size_t>(index)].id, delta);
        !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo mover la pista."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    // Refresco completo: el contador "(n)" de la lista de playlists queda al día.
    RefreshPlaylists();
    content_list_->SetSelection(index + delta);
}

} // namespace ohs::ui
