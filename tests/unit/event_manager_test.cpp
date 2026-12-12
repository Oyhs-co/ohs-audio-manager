#include <ohs/event/event_manager.hpp>

#include <gtest/gtest.h>
#include <filesystem>
#include <utility>

namespace {

// Carpeta de eventos limpia: borra cualquier rest antes y después (con
// std::error_code para no lanzar desde el limpiador).
struct EventsHarness
{
    std::filesystem::path dir;

    explicit EventsHarness(std::string name)
        : dir(std::filesystem::temp_directory_path() / std::move(name))
    {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }

    ~EventsHarness()
    {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

} // namespace

TEST(EventManager, CreateListSortedAndDuplicateRejected)
{
    EventsHarness h("ohs_test_events_basic");
    ohs::event::EventManager manager(h.dir);

    ASSERT_TRUE(manager.create("beta").has_value());
    ASSERT_TRUE(manager.create("alpha").has_value());

    const auto names = manager.list();
    ASSERT_TRUE(names.has_value());
    ASSERT_EQ(names->size(), 2u);
    EXPECT_EQ((*names)[0], "alpha");
    EXPECT_EQ((*names)[1], "beta");

    const auto duplicated = manager.create("alpha");
    ASSERT_FALSE(duplicated.has_value());
    EXPECT_EQ(duplicated.error(), ohs::event::EventError::duplicate_name);
}

TEST(EventManager, InvalidNamesAndMissingEvents)
{
    EventsHarness h("ohs_test_events_invalid");
    ohs::event::EventManager manager(h.dir);

    const auto missing = manager.load("no_existe");
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error(), ohs::event::EventError::not_found);

    const auto empty = manager.create("");
    ASSERT_FALSE(empty.has_value());
    EXPECT_EQ(empty.error(), ohs::event::EventError::invalid_format);

    const auto with_path = manager.create("a/b");
    ASSERT_FALSE(with_path.has_value());
    EXPECT_EQ(with_path.error(), ohs::event::EventError::invalid_format);
}

TEST(EventManager, ProfileRoundTripPreservesEquipmentAndChecklist)
{
    EventsHarness h("ohs_test_events_roundtrip");
    ohs::event::EventManager manager(h.dir);

    ohs::event::EventProfile profile;
    profile.name = "fiesta_pueblo";
    profile.date = "2026-12-31";
    profile.equipment.push_back(ohs::event::EquipmentEntry{.kind = "audio", .name = "Salida activa"});
    profile.equipment.push_back(
        ohs::event::EquipmentEntry{.kind = "midi-in", .name = "Controlador X"});
    profile.checklist.push_back(
        ohs::event::ChecklistItem{.text = "Probar salida de audio", .done = true});
    profile.checklist.push_back(
        ohs::event::ChecklistItem{.text = "Verificar cableado DMX", .done = false});

    ASSERT_TRUE(manager.save(profile).has_value());

    const auto loaded = manager.load("fiesta_pueblo");
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(loaded->name, profile.name);
    EXPECT_EQ(loaded->date, profile.date);
    ASSERT_EQ(loaded->equipment.size(), 2u);
    EXPECT_EQ(loaded->equipment[0].kind, "audio");
    EXPECT_EQ(loaded->equipment[0].name, "Salida activa");
    EXPECT_EQ(loaded->equipment[1].kind, "midi-in");
    EXPECT_EQ(loaded->equipment[1].name, "Controlador X");
    ASSERT_EQ(loaded->checklist.size(), 2u);
    EXPECT_EQ(loaded->checklist[0].text, "Probar salida de audio");
    EXPECT_TRUE(loaded->checklist[0].done);
    EXPECT_EQ(loaded->checklist[1].text, "Verificar cableado DMX");
    EXPECT_FALSE(loaded->checklist[1].done);
}

TEST(EventManager, ChecklistCompleteRequiresAllDone)
{
    ohs::event::EventProfile profile;
    profile.checklist.push_back(
        ohs::event::ChecklistItem{.text = "Probar salida de audio", .done = true});
    profile.checklist.push_back(ohs::event::ChecklistItem{.text = "Sonorizar sala", .done = false});
    EXPECT_FALSE(ohs::event::EventManager::checklist_complete(profile));

    profile.checklist[1].done = true;
    EXPECT_TRUE(ohs::event::EventManager::checklist_complete(profile));
}

TEST(EventManager, RemoveThenNotFound)
{
    EventsHarness h("ohs_test_events_remove");
    ohs::event::EventManager manager(h.dir);

    ASSERT_TRUE(manager.create("show").has_value());
    ASSERT_TRUE(manager.remove("show").has_value());

    const auto repeated = manager.remove("show");
    ASSERT_FALSE(repeated.has_value());
    EXPECT_EQ(repeated.error(), ohs::event::EventError::not_found);

    const auto loaded = manager.load("show");
    ASSERT_FALSE(loaded.has_value());
    EXPECT_EQ(loaded.error(), ohs::event::EventError::not_found);
}
