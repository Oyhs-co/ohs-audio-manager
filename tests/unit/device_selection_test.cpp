#include <ohs/audio/device_selection.hpp>

#include <gtest/gtest.h>
#include <vector>

using ohs::audio::AudioDeviceInfo;
using ohs::audio::resolve_selected_device;

namespace {

AudioDeviceInfo make_device(const std::string& id, const std::string& name, bool is_default)
{
    return AudioDeviceInfo{
        .backend_id = id,
        .name = name,
        .is_default = is_default,
    };
}

std::vector<AudioDeviceInfo> sample_devices()
{
    return {
        make_device("aa", "Salida A", false),
        make_device("bb", "Salida B", true),
        make_device("cc", "Salida C", false),
    };
}

} // namespace

TEST(DeviceSelection, SavedIdPresentReturnsThatDevice)
{
    const auto devices = sample_devices();
    const auto result = resolve_selected_device("cc", devices);
    ASSERT_NE(result.device, nullptr);
    EXPECT_EQ(result.device->backend_id, "cc");
    EXPECT_FALSE(result.fell_back);
}

TEST(DeviceSelection, SavedIdMissingFallsBackToDefault)
{
    const auto devices = sample_devices();
    const auto result = resolve_selected_device("zz", devices);
    ASSERT_NE(result.device, nullptr);
    EXPECT_EQ(result.device->backend_id, "bb");
    EXPECT_TRUE(result.fell_back);
}

TEST(DeviceSelection, EmptySavedIdUsesDefaultWithoutFallbackFlag)
{
    const auto devices = sample_devices();
    const auto result = resolve_selected_device("", devices);
    ASSERT_NE(result.device, nullptr);
    EXPECT_EQ(result.device->backend_id, "bb");
    EXPECT_FALSE(result.fell_back);
}

TEST(DeviceSelection, NoDefaultMarkedUsesFirstAvailable)
{
    const std::vector<AudioDeviceInfo> devices = {
        make_device("aa", "Salida A", false),
        make_device("bb", "Salida B", false),
    };
    const auto result = resolve_selected_device("", devices);
    ASSERT_NE(result.device, nullptr);
    EXPECT_EQ(result.device->backend_id, "aa");
}

TEST(DeviceSelection, EmptyDeviceListYieldsNullDevice)
{
    const std::vector<AudioDeviceInfo> devices;
    const auto result = resolve_selected_device("zz", devices);
    EXPECT_EQ(result.device, nullptr);
}
