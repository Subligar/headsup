#include "bar_update.h"

#include "json_text.h"

#include <cctype>
#include <charconv>
#include <cstdint>

namespace headsup
{
    namespace
    {
        constexpr char kTagMark = 'v', kDot = '.';
        constexpr size_t kMostVersionChars = 16; // what the panel shows; every number in it fits a uint64_t

        // The number before the next dot, and view moved past both; 0 once view is empty.
        uint64_t NextNumber(std::string_view& view)
        {
            uint64_t number = 0;
            const auto [end, error] = std::from_chars(view.data(), view.data() + view.size(), number);
            view.remove_prefix(static_cast<size_t>(end - view.data()));
            if (!view.empty()) view.remove_prefix(1);
            return number;
        }
    }

    std::optional<std::string> ReleaseVersion(std::string_view json)
    {
        std::string problem;
        const std::optional<JsonValue> root = ParseJson(json, problem);
        const JsonValue* tag = root ? root->Field("tag_name") : nullptr;
        if (tag == nullptr || tag->kind != JsonValue::Kind::Text) return std::nullopt;
        std::string_view version = tag->text;
        if (version.starts_with(kTagMark)) version.remove_prefix(1);
        if (version.size() > kMostVersionChars) return std::nullopt;
        char last = kDot; // a dot first, last or after a dot fails
        for (const char c : version)
        {
            if (c == kDot ? last == kDot : !std::isdigit(static_cast<unsigned char>(c))) return std::nullopt;
            last = c;
        }
        if (last == kDot) return std::nullopt;
        return std::string(version);
    }

    bool NewerVersion(std::string_view candidate, std::string_view current)
    {
        while (!candidate.empty() || !current.empty())
        {
            const uint64_t theirs = NextNumber(candidate), ours = NextNumber(current);
            if (theirs != ours) return theirs > ours;
        }
        return false;
    }
}
