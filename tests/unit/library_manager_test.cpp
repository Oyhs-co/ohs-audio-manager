#include <ohs/library/library_manager.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <filesystem>
#include <iostream>

namespace {

// Ruta de BD limpia: elimina cualquier rest de ejecuciones anteriores.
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
        : path(fresh_db_path("ohs_test_library.db"))
        , manager(std::make_unique<ohs::library::LibraryManager>(path))
    {
    }

    ~DbHarness()
    {
        // Cerrar la BD ANTES de borrar el archivo (remove sobre archivo abierto lanza).
        manager.reset();
        std::filesystem::remove(path);
    }
};

std::vector<std::filesystem::path> write_two_tones()
{
    return {ohs::test::write_fixture("ohs_lib_a.wav", ohs::test::make_wav_bytes(8000)),
            ohs::test::write_fixture("ohs_lib_b.wav", ohs::test::make_wav_bytes(16000))};
}

} // namespace

TEST(LibraryManager, FreshDbHasEmptyList)
{
    DbHarness h;
    const auto tracks = h.manager->list();
    ASSERT_TRUE(tracks.has_value());
    EXPECT_TRUE(tracks->empty());
}

TEST(LibraryManager, ImportAddsTracksWithMetadata)
{
    DbHarness h;
    const auto files = write_two_tones();
    const auto imported = h.manager->import(files);
    ASSERT_TRUE(imported.has_value());
    EXPECT_EQ(*imported, 2);

    const auto tracks = h.manager->list();
    ASSERT_TRUE(tracks.has_value());
    ASSERT_EQ(tracks->size(), 2u);
    // Orden alfabÃ©tico por tÃ­tulo: ohs_lib_a antes que ohs_lib_b.
    EXPECT_EQ((*tracks)[0].title, "ohs_lib_a");
    EXPECT_GT((*tracks)[0].duration_seconds, 0.0);
    EXPECT_EQ((*tracks)[0].sample_rate, 48000u);
    EXPECT_EQ((*tracks)[0].channels, 2u);
    EXPECT_FALSE((*tracks)[0].added_at.empty());
    EXPECT_FALSE((*tracks)[0].path.empty());
}

TEST(LibraryManager, ReimportSkipsDuplicates)
{
    DbHarness h;
    const auto files = write_two_tones();
    ASSERT_TRUE(h.manager->import(files).has_value());
    const auto second = h.manager->import(files);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(*second, 0); // rutas duplicadas: omitidas
    const auto tracks = h.manager->list();
    ASSERT_TRUE(tracks.has_value());
    EXPECT_EQ(tracks->size(), 2u);
}

TEST(LibraryManager, PersistsAcrossReopen)
{
    const auto path = fresh_db_path("ohs_test_library_reopen.db");
    {
        ohs::library::LibraryManager manager(path);
        ASSERT_TRUE(manager.import({ohs::test::write_fixture("ohs_reopen.wav", ohs::test::make_wav_bytes(8000))})
                        .has_value());
    }
    {
        ohs::library::LibraryManager reopened(path);
        const auto tracks = reopened.list();
        ASSERT_TRUE(tracks.has_value());
        EXPECT_EQ(tracks->size(), 1u);
    }
    std::filesystem::remove(path);
}

TEST(LibraryManager, SearchFiltersByTitleSubstring)
{
    DbHarness h;
    const auto files = write_two_tones(); // ohs_lib_a, ohs_lib_b
    ASSERT_TRUE(h.manager->import(files).has_value());

    const auto all = h.manager->search("");
    ASSERT_TRUE(all.has_value());
    EXPECT_EQ(all->size(), 2u); // consulta vacía = todo

    const auto by_lower = h.manager->search("lib_a");
    ASSERT_TRUE(by_lower.has_value());
    ASSERT_EQ(by_lower->size(), 1u);
    EXPECT_EQ((*by_lower)[0].title, "ohs_lib_a");

    const auto by_upper = h.manager->search("LIB_A"); // insensible a mayúsculas
    ASSERT_TRUE(by_upper.has_value());
    EXPECT_EQ(by_upper->size(), 1u);

    const auto none = h.manager->search("zzz");
    ASSERT_TRUE(none.has_value());
    EXPECT_TRUE(none->empty());
}

TEST(LibraryManager, SearchEscapesLikeWildcards)
{
    DbHarness h;
    const auto file = ohs::test::write_fixture("ohs_lib_100.wav", ohs::test::make_wav_bytes(8000));
    ASSERT_TRUE(h.manager->import({file}).has_value());
    std::filesystem::remove(file);

    // "%" del usuario busca literalmente, no casar con todo.
    const auto wildcard = h.manager->search("100%");
    ASSERT_TRUE(wildcard.has_value());
    EXPECT_TRUE(wildcard->empty());

    const auto literal = h.manager->search("ohs_lib_100");
    ASSERT_TRUE(literal.has_value());
    EXPECT_EQ(literal->size(), 1u);
}

TEST(LibraryManager, UnreadableFilesAreSkipped)
{
    DbHarness h;
    const auto garbage = ohs::test::write_fixture("ohs_lib_garbage.wav", "no es un wav");
    const auto imported = h.manager->import({garbage});
    std::filesystem::remove(garbage);
    ASSERT_TRUE(imported.has_value());
    EXPECT_EQ(*imported, 0);
}



