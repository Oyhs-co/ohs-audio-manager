#include <ohs/library/library_manager.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <filesystem>
#include <sqlite3.h>

namespace {

// Ruta de BD limpia: elimina cualquier resto de ejecuciones anteriores.
std::filesystem::path fresh_db_path(const std::string& name)
{
    const auto path = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove(path);
    return path;
}

struct DbHarness
{
    std::filesystem::path path;
    std::unique_ptr<ohs::library::LibraryManager> manager;

    DbHarness()
        : path(fresh_db_path("ohs_test_playlists.db"))
        , manager(std::make_unique<ohs::library::LibraryManager>(path))
    {
    }

    ~DbHarness()
    {
        manager.reset();
        std::filesystem::remove(path);
    }
};

std::filesystem::path make_v1_database(const std::string& name)
{
    const auto path = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove(path);
    sqlite3* db = nullptr;
    if (sqlite3_open(path.string().c_str(), &db) == SQLITE_OK) {
        sqlite3_exec(db,
                     "CREATE TABLE schema_version(version INTEGER NOT NULL);"
                     "INSERT INTO schema_version(version) VALUES(1);"
                     "CREATE TABLE tracks("
                     " id INTEGER PRIMARY KEY AUTOINCREMENT,"
                     " path TEXT NOT NULL UNIQUE,"
                     " title TEXT NOT NULL,"
                     " duration_seconds REAL NOT NULL,"
                     " sample_rate INTEGER NOT NULL,"
                     " channels INTEGER NOT NULL,"
                     " added_at TEXT NOT NULL);"
                     "INSERT INTO tracks(path,title,duration_seconds,sample_rate,channels,added_at)"
                     " VALUES('C:\\musica\\vieja.wav','vieja',5.0,48000,2,'2026-01-01T00:00:00Z');",
                     nullptr, nullptr, nullptr);
    }
    sqlite3_close(db);
    return path;
}

} // namespace

TEST(Playlists, CreateListAndRename)
{
    DbHarness h;
    const auto created = h.manager->create_playlist("Sesión viernes");
    ASSERT_TRUE(created.has_value());

    auto playlists = h.manager->list_playlists();
    ASSERT_TRUE(playlists.has_value());
    ASSERT_EQ(playlists->size(), 1u);
    EXPECT_EQ((*playlists)[0].name, "Sesión viernes");
    EXPECT_EQ((*playlists)[0].track_count, 0);

    ASSERT_TRUE(h.manager->rename_playlist(*created, "Sábado").has_value());
    playlists = h.manager->list_playlists();
    ASSERT_TRUE(playlists.has_value());
    EXPECT_EQ((*playlists)[0].name, "Sábado");
}

TEST(Playlists, DuplicateNameFails)
{
    DbHarness h;
    ASSERT_TRUE(h.manager->create_playlist("Mix").has_value());
    const auto second = h.manager->create_playlist("Mix");
    ASSERT_FALSE(second.has_value());
    EXPECT_EQ(second.error(), ohs::library::LibraryError::duplicate_name);

    // Renombrar a un nombre existente también falla.
    const auto other = h.manager->create_playlist("Otro");
    ASSERT_TRUE(other.has_value());
    const auto renamed = h.manager->rename_playlist(*other, "Mix");
    ASSERT_FALSE(renamed.has_value());
    EXPECT_EQ(renamed.error(), ohs::library::LibraryError::duplicate_name);
}

TEST(Playlists, DeleteRemovesAndCascade)
{
    DbHarness h;
    const auto playlist = h.manager->create_playlist("Borrable");
    ASSERT_TRUE(playlist.has_value());
    const auto file = ohs::test::write_fixture("ohs_pl_track.wav", ohs::test::make_wav_bytes(8000));
    const auto imported = h.manager->import({file});
    std::filesystem::remove(file);
    ASSERT_TRUE(imported.has_value());
    const auto tracks = h.manager->list();
    ASSERT_TRUE(h.manager->add_track_to_playlist(*playlist, (*tracks)[0].id).has_value());

    ASSERT_TRUE(h.manager->delete_playlist(*playlist).has_value());
    EXPECT_TRUE(h.manager->list_playlists()->empty());
    // La pista de la biblioteca NO se borra con la playlist (solo el vínculo).
    EXPECT_EQ(h.manager->list()->size(), 1u);
    EXPECT_TRUE(h.manager->playlist_tracks(*playlist)->empty());
}

TEST(Playlists, AddRemoveAndOrderTracks)
{
    DbHarness h;
    const auto playlist = h.manager->create_playlist("Set");
    ASSERT_TRUE(playlist.has_value());
    const auto file_a = ohs::test::write_fixture("ohs_pl_a.wav", ohs::test::make_wav_bytes(8000));
    const auto file_b = ohs::test::write_fixture("ohs_pl_b.wav", ohs::test::make_wav_bytes(8000));
    const auto file_c = ohs::test::write_fixture("ohs_pl_c.wav", ohs::test::make_wav_bytes(8000));
    ASSERT_TRUE(h.manager->import({file_a, file_b, file_c}).has_value());
    std::filesystem::remove(file_a);
    std::filesystem::remove(file_b);
    std::filesystem::remove(file_c);
    const auto tracks = h.manager->list();
    ASSERT_EQ(tracks->size(), 3u);

    // Inserción en orden de llegada: B, A, C (list() va por título: a, b, c).
    ASSERT_TRUE(h.manager->add_track_to_playlist(*playlist, (*tracks)[1].id).has_value());
    ASSERT_TRUE(h.manager->add_track_to_playlist(*playlist, (*tracks)[0].id).has_value());
    ASSERT_TRUE(h.manager->add_track_to_playlist(*playlist, (*tracks)[2].id).has_value());

    auto contents = h.manager->playlist_tracks(*playlist);
    ASSERT_TRUE(contents.has_value());
    ASSERT_EQ(contents->size(), 3u);
    EXPECT_EQ((*contents)[0].title, "ohs_pl_b");
    EXPECT_EQ((*contents)[1].title, "ohs_pl_a");
    EXPECT_EQ((*contents)[2].title, "ohs_pl_c");

    // Duplicada: rechazada.
    const auto dup = h.manager->add_track_to_playlist(*playlist, (*tracks)[1].id);
    EXPECT_EQ(dup.error(), ohs::library::LibraryError::duplicate_track);

    // Quitar la del medio renumera sin huecos.
    ASSERT_TRUE(h.manager->remove_track_from_playlist(*playlist, (*tracks)[0].id).has_value());
    contents = h.manager->playlist_tracks(*playlist);
    ASSERT_EQ(contents->size(), 2u);
    EXPECT_EQ((*contents)[0].title, "ohs_pl_b");
    EXPECT_EQ((*contents)[1].title, "ohs_pl_c");
}

TEST(Playlists, MoveTrackSwapsPositions)
{
    DbHarness h;
    const auto playlist = h.manager->create_playlist("Orden");
    ASSERT_TRUE(playlist.has_value());
    const auto file_a = ohs::test::write_fixture("ohs_mv_a.wav", ohs::test::make_wav_bytes(8000));
    const auto file_b = ohs::test::write_fixture("ohs_mv_b.wav", ohs::test::make_wav_bytes(8000));
    const auto file_c = ohs::test::write_fixture("ohs_mv_c.wav", ohs::test::make_wav_bytes(8000));
    ASSERT_TRUE(h.manager->import({file_a, file_b, file_c}).has_value());
    std::filesystem::remove(file_a);
    std::filesystem::remove(file_b);
    std::filesystem::remove(file_c);
    const auto tracks = h.manager->list();

    ASSERT_TRUE(h.manager->add_track_to_playlist(*playlist, (*tracks)[0].id).has_value()); // a
    ASSERT_TRUE(h.manager->add_track_to_playlist(*playlist, (*tracks)[1].id).has_value()); // b
    ASSERT_TRUE(h.manager->add_track_to_playlist(*playlist, (*tracks)[2].id).has_value()); // c

    // Mover 'c' una posición arriba → a, c, b.
    ASSERT_TRUE(h.manager->move_track(*playlist, (*tracks)[2].id, -1).has_value());
    auto contents = h.manager->playlist_tracks(*playlist);
    ASSERT_TRUE(contents.has_value());
    EXPECT_EQ((*contents)[1].title, "ohs_mv_c");

    // Fuera de rango: no-op sin error.
    EXPECT_TRUE(h.manager->move_track(*playlist, (*tracks)[2].id, 5).has_value());
    contents = h.manager->playlist_tracks(*playlist);
    ASSERT_EQ(contents->size(), 3u);
}

TEST(Playlists, MigrationV2PreservesV1Tracks)
{
    const auto path = make_v1_database("ohs_test_v1.db");
    {
        ohs::library::LibraryManager manager(path); // migra a v2 al abrir
        const auto tracks = manager.list();
        ASSERT_TRUE(tracks.has_value());
        ASSERT_EQ(tracks->size(), 1u);
        EXPECT_EQ((*tracks)[0].title, "vieja"); // sin pérdida de datos

        // El esquema v2 está operativo.
        const auto playlist = manager.create_playlist("Post-migración");
        ASSERT_TRUE(playlist.has_value());
        ASSERT_TRUE(manager.add_track_to_playlist(*playlist, (*tracks)[0].id).has_value());
        const auto contents = manager.playlist_tracks(*playlist);
        ASSERT_TRUE(contents.has_value());
        EXPECT_EQ(contents->size(), 1u);
    }
    std::filesystem::remove(path);
}
