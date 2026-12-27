#include "GitHubReleaseRedirect.h"

#include <cassert>

int main() {
    constexpr std::string_view forkReleases = "https://github.com/1stage/aquarius-plus/releases";
    constexpr std::string_view upstreamReleases = "https://github.com/fvdhoef/aquarius-plus/releases";

    const auto empty = parseLatestReleaseRedirect(forkReleases, forkReleases);
    assert(empty.state == LatestReleaseState::NoStableRelease);
    assert(empty.tag.empty());
    assert(parseLatestReleaseRedirect("https://github.com/1stage/aquarius-plus/releases/", forkReleases).state ==
           LatestReleaseState::NoStableRelease);

    const auto stable =
        parseLatestReleaseRedirect("https://github.com/fvdhoef/aquarius-plus/releases/tag/V1.8", upstreamReleases);
    assert(stable.state == LatestReleaseState::Found);
    assert(stable.tag == "V1.8");

    const auto transition =
        parseLatestReleaseRedirect("https://github.com/1stage/aquarius-plus/releases/tag/V1.8a", forkReleases);
    assert(transition.state == LatestReleaseState::Found);
    assert(transition.tag == "V1.8a");

    const auto development =
        parseLatestReleaseRedirect("https://github.com/1stage/aquarius-plus/releases/tag/V1.dev", forkReleases);
    assert(development.state == LatestReleaseState::Found);
    assert(development.tag == "V1.dev");

    for (auto location : {"", "https://github.com/fvdhoef/aquarius-plus/releases/tag/V1.8",
                          "https://github.com/1stage/aquarius-plus/releases-other/tag/V1.8",
                          "https://github.com/1stage/aquarius-plus/releases/tag/",
                          "https://github.com/1stage/aquarius-plus/releases/tag/V1.8/other",
                          "https://github.com/1stage/aquarius-plus/releases/tag/V1.8?source=latest"}) {
        const auto invalid = parseLatestReleaseRedirect(location, forkReleases);
        assert(invalid.state == LatestReleaseState::FetchError);
        assert(invalid.tag.empty());
    }
}
