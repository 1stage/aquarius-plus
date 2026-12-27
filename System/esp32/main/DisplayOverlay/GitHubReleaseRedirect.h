#pragma once

#include <string>
#include <string_view>

enum class LatestReleaseState {
    FetchError,
    NoStableRelease,
    Found,
};

struct LatestRelease {
    LatestReleaseState state = LatestReleaseState::FetchError;
    std::string tag;
};

inline LatestRelease parseLatestReleaseRedirect(std::string_view location, std::string_view releasesUrl) {
    if (location.substr(0, releasesUrl.size()) != releasesUrl)
        return {};
    location.remove_prefix(releasesUrl.size());

    // GitHub redirects to the release list when there is no stable release.
    if (location.empty() || location == "/")
        return {LatestReleaseState::NoStableRelease, {}};

    constexpr std::string_view tagPrefix = "/tag/";
    if (location.substr(0, tagPrefix.size()) != tagPrefix)
        return {};
    location.remove_prefix(tagPrefix.size());

    if (location.empty() || location.find_first_of("/?# \t\r\n") != std::string_view::npos)
        return {};
    return {LatestReleaseState::Found, std::string(location)};
}
