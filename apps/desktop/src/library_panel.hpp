#pragma once

#include <ohs/library/library_manager.hpp>

#include <wx/wx.h>

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ohs::ui {

// Biblioteca (VS-03.1/03.2) con acciones de carga por deck (VS-07.2): búsqueda
// en vivo, cargar archivo, importar carpeta y cargar la pista seleccionada en A/B.
class LibraryPanel final : public wxPanel
{
public:
    // Carga asíncrona en un deck (el worker vive en DeckPanel); este panel solo pide.
    using LoadIntoDeck = std::function<void(int deck_index, std::filesystem::path path, wxString display_name)>;
    // Mensajes transitorios para la barra de estado del frame.
    using ReportStatus = std::function<void(const wxString&)>;

    LibraryPanel(wxWindow* parent, ohs::library::LibraryManager& library, LoadIntoDeck load_into_deck,
                 ReportStatus report_status);

    // Pista seleccionada en la lista (para playlists); nullopt si no hay selección.
    [[nodiscard]] std::optional<std::int64_t> SelectedTrackId() const;

private:
    void RefreshLibrary(const std::string& query);
    [[nodiscard]] std::optional<std::size_t> SelectedTrackIndex() const;
    void LoadFileInto(int deck_index);
    void LoadSelectedInto(int deck_index);
    void ImportFolder();
    void OnImported(std::expected<int, ohs::library::LibraryError>&& result);

    ohs::library::LibraryManager& library_;
    LoadIntoDeck load_into_deck_;
    ReportStatus report_status_;
    wxListBox* track_list_ = nullptr;
    wxTextCtrl* search_box_ = nullptr;
    std::vector<ohs::library::LibraryTrack> tracks_;
    std::atomic_bool loading_{false};
    // Último: worker de importación; la destrucción del panel lo espera (join).
    std::optional<std::jthread> import_thread_;
};

} // namespace ohs::ui
