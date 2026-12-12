#include <ohs/library/library_manager.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <filesystem>

namespace {

// Fixture con una pista importada de duración ~1 s.
struct CueHarness
{
    std::filesystem::path file = ohs::test::write_fixture("ohs_cue_tone.wav",
                                                          ohs::test::make_wav_bytes(8000));
    std::filesystem::path db_path = fresh_db_path("ohs_test_cues.db");
    std::unique_ptr<ohs::library::LibraryManager> manager =
        std::make_unique<ohs::library::LibraryManager>(db_path);
    std::int64_t track_id = 0;

    CueHarness()
    {
        (void)manager->import({file});
        if (const auto id = manager->track_id_by_path(file); id.has_value()) {
            track_id = *id;
        }
    }

    ~CueHarness()
    {
        // Cerrar la BD antes de borrar los archivos (remove sobre abierto lanza).
        manager.reset();
        std::error_code ec;
        std::filesystem::remove(file, ec);
        std::filesystem::remove(db_path, ec);
    }

    static std::filesystem::path fresh_db_path(const std::string& name)
    {
        const auto path = std::filesystem::temp_directory_path() / name;
        std::error_code ec;
        std::filesystem::remove(path, ec);
        return path;
    }
};

} // namespace

TEST(CuePoints, AddAndListOrderedByPosition)
{
    CueHarness h;
    ASSERT_NE(h.track_id, 0);

    ASSERT_TRUE(h.manager->add_cue_point(h.track_id, 0.8, "fina").has_value());
    ASSERT_TRUE(h.manager->add_cue_point(h.track_id, 0.1, "inicio").has_value());
    ASSERT_TRUE(h.manager->add_cue_point(h.track_id, 0.4, "medio").has_value());

    const auto cues = h.manager->cue_points(h.track_id);
    ASSERT_TRUE(cues.has_value());
    ASSERT_EQ(cues->size(), 3u);
    EXPECT_NEAR((*cues)[0].position_seconds, 0.1, 0.001);
    EXPECT_NEAR((*cues)[1].position_seconds, 0.4, 0.001);
    EXPECT_EQ((*cues)[0].name, "inicio");
}

TEST(CuePoints, PositionBeyondDurationRejected)
{
    CueHarness h;
    // Duración ~1 s: 5 s y −0.1 quedan fuera.
    const auto beyond = h.manager->add_cue_point(h.track_id, 5.0, "");
    ASSERT_FALSE(beyond.has_value());
    EXPECT_EQ(beyond.error(), ohs::library::LibraryError::out_of_range);

    const auto negative = h.manager->add_cue_point(h.track_id, -0.1, "");
    ASSERT_FALSE(negative.has_value());
    EXPECT_EQ(negative.error(), ohs::library::LibraryError::out_of_range);

    EXPECT_TRUE(h.manager->cue_points(h.track_id)->empty());
}

TEST(CuePoints, RemoveCue)
{
    CueHarness h;
    ASSERT_TRUE(h.manager->add_cue_point(h.track_id, 0.5, "").has_value());
    const auto cues = h.manager->cue_points(h.track_id);
    ASSERT_EQ(cues->size(), 1u);

    ASSERT_TRUE(h.manager->remove_cue_point((*cues)[0].id).has_value());
    EXPECT_TRUE(h.manager->cue_points(h.track_id)->empty());
    const auto again = h.manager->remove_cue_point((*cues)[0].id);
    EXPECT_EQ(again.error(), ohs::library::LibraryError::not_found);
}

TEST(Loops, AddAndValidateRange)
{
    CueHarness h;
    // Dentro de la pista: OK.
    ASSERT_TRUE(h.manager->add_loop(h.track_id, 0.2, 0.9, "loop corto").has_value());

    // Fin <= inicio: rango inválido.
    const auto backwards = h.manager->add_loop(h.track_id, 0.8, 0.2, "");
    ASSERT_FALSE(backwards.has_value());
    EXPECT_EQ(backwards.error(), ohs::library::LibraryError::invalid_range);

    // Se sale de la pista: fuera de rango.
    const auto beyond = h.manager->add_loop(h.track_id, 0.5, 2.0, "");
    ASSERT_FALSE(beyond.has_value());
    EXPECT_EQ(beyond.error(), ohs::library::LibraryError::out_of_range);

    const auto loops = h.manager->loops(h.track_id);
    ASSERT_TRUE(loops.has_value());
    ASSERT_EQ(loops->size(), 1u);
    EXPECT_NEAR((*loops)[0].start_seconds, 0.2, 0.001);
    EXPECT_NEAR((*loops)[0].end_seconds, 0.9, 0.001);
}

TEST(Loops, RemoveLoop)
{
    CueHarness h;
    ASSERT_TRUE(h.manager->add_loop(h.track_id, 0.1, 0.5, "").has_value());
    const auto loops = h.manager->loops(h.track_id);
    ASSERT_EQ(loops->size(), 1u);

    ASSERT_TRUE(h.manager->remove_loop((*loops)[0].id).has_value());
    EXPECT_TRUE(h.manager->loops(h.track_id)->empty());
}

TEST(CuePoints, UnknownTrackRejected)
{
    CueHarness h;
    const auto cue = h.manager->add_cue_point(9999, 0.5, "");
    ASSERT_FALSE(cue.has_value());
    EXPECT_EQ(cue.error(), ohs::library::LibraryError::not_found);
    const auto loop = h.manager->add_loop(9999, 0.0, 0.5, "");
    ASSERT_FALSE(loop.has_value());
    EXPECT_EQ(loop.error(), ohs::library::LibraryError::not_found);
}
