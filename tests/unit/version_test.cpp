#include <ohs/version.hpp>

#include <gtest/gtest.h>
#include <string>

TEST(Version, TitleIncludesNameAndVersion)
{
    const std::string title = ohs::app_title();
    EXPECT_EQ(title, "OHS AudioManager v0.1.0");
    EXPECT_NE(title.find("0.1.0"), std::string::npos);
}
