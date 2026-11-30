#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace headsup
{
    // GitHub's newest HeadsUp release, which the Update widget asks for at load and every kUpdateCheckSeconds.
    constexpr const wchar_t* kReleaseHost = L"api.github.com";
    constexpr const wchar_t* kReleasePath = L"/repos/Subligar/headsup/releases/latest";
    // What a click on the widget opens: fixed here, so no text from the web ever reaches ShellExecute.
    constexpr const wchar_t* kReleasePage = L"https://github.com/Subligar/headsup/releases/latest";
    constexpr double kUpdateCheckSeconds = 4.0 * 3600.0;

    // The version of the release's tag ("v0.6.1" reads 0.6.1); none for an answer that is no release or a tag that is
    // not numbers between dots.
    std::optional<std::string> ReleaseVersion(std::string_view json);
    // Whether candidate is a later version than current, number by number, a missing number counting as 0.
    bool NewerVersion(std::string_view candidate, std::string_view current);
}
