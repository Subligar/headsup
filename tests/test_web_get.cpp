#include "test.h"
#include "web_get.h"

using namespace headsup;

TEST(web_requests_are_off_only_when_the_offline_variable_has_a_value)
{
    CHECK(!WebOff(nullptr));
    CHECK(!WebOff(""));
    CHECK(WebOff("1"));
}
