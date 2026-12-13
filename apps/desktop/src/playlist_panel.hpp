#pragma once

#include <ohs/library/library_manager.hpp>

#include <wx/wx.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace ohs::ui {

// Playlists (VS-03.3): CRUD persistente, contenido y orden. Para "Añadir pista"
// consulta la pista seleccionada de la biblioteca vía callback (sin acoplarse
// a LibraryPanel).
class PlaylistPanel final : public wxPanel
{
public:
    using SelectedLibraryTrack = std::function<std::optional<std::int64_t>()>;

    PlaylistPanel(wxWindow* parent, ohs::library::LibraryManager& library,
                  SelectedLibraryTrack selected_library_track);

private:
    void RefreshPlaylists();
    void OnPlaylistSelected();
    [[nodiscard]] std::optional<std::int64_t> SelectedPlaylist() const;
    void OnNewPlaylist();
    void OnDeletePlaylist();
    void OnAddTrackToPlaylist();
    void OnRemoveTrackFromPlaylist();
    void OnMovePlaylistTrack(int delta);

    ohs::library::LibraryManager& library_;
    SelectedLibraryTrack selected_library_track_;
    wxListBox* playlist_list_ = nullptr;
    wxListBox* content_list_ = nullptr;
    std::vector<ohs::library::Playlist> playlists_;
    std::vector<ohs::library::LibraryTrack> content_tracks_;
};

} // namespace ohs::ui
