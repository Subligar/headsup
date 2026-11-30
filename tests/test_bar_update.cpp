#include "bar_update.h"
#include "test.h"

#include <string>

using namespace headsup;

TEST(a_release_is_newer_by_its_numbers_part_by_part_a_missing_part_counting_as_0)
{
    CHECK(NewerVersion("0.6.1", "0.6.0"));
    CHECK(NewerVersion("0.10.0", "0.9.9"));
    CHECK(NewerVersion("1.0", "0.6.0"));
    CHECK(NewerVersion("0.6.0.1", "0.6.0"));
    CHECK(!NewerVersion("0.6.0", "0.6.0"));
    CHECK(!NewerVersion("0.6", "0.6.0"));
    CHECK(!NewerVersion("0.5.9", "0.6.0"));
    CHECK(!NewerVersion("0.9.10", "0.10.0"));
}

TEST(githubs_latest_release_reads_as_its_tags_version_and_anything_else_as_none)
{
    CHECK(ReleaseVersion(R"({"url":"x","tag_name":"v0.6.1","name":"HeadsUp 0.6.1"})") == std::optional<std::string>("0.6.1"));
    CHECK(ReleaseVersion(R"({"tag_name":"0.7.0"})") == std::optional<std::string>("0.7.0"));
    CHECK(!ReleaseVersion(R"({"tag_name":"nightly"})"));
    CHECK(!ReleaseVersion(R"({"tag_name":"v0.6.1-beta"})"));
    CHECK(!ReleaseVersion(R"({"tag_name":"v"})"));
    CHECK(!ReleaseVersion(R"({"tag_name":"v0..1"})"));
    CHECK(!ReleaseVersion(R"({"tag_name":7})"));
    CHECK(!ReleaseVersion(R"({"message":"Not Found"})"));
    CHECK(!ReleaseVersion("<html><body>Rate limited</body></html>"));
    CHECK(!ReleaseVersion(R"({"tag_name":"v1.2.3.4.5.6.7.8.9.10.11"})")); // past what the panel shows
}
