#pragma once

#include <mln/util/chrono.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace mln {

class Response;

namespace tiles3d {

/// Fewest seconds between two requests for a fresh session: each is a root request, which Google bills.
constexpr Seconds renewInterval{10 * 60};

/// What to do with a tile request's failure (the web app's `photorealisticVerdict`): fail the tile as before, send it
/// again with the current session, ask the root for a fresh session first, or stop the source.
enum class SessionVerdict : uint8_t { Keep, Retry, Renew, Refuse };

struct SessionAttempt {
    /// The HTTP status of the failure, if it has one
    std::optional<int> status;
    /// The session the request carried
    std::optional<std::string> sentSession;
    /// The session requests carry now, which a renewal may have replaced since this one was sent
    std::optional<std::string> session;
    bool renewing = false;
    std::optional<TimePoint> renewedAt;
    TimePoint now;
};

/// A 401, 403, 429 or 501 from the proxy: signed out, no permission, the day's budget spent, or no Google key.
bool isRefusal(int status);

/// A 400 on a request that carried a session is Google's answer to a session that expired.
SessionVerdict verdictFor(const SessionAttempt&);

/// The HTTP status a failed response reports
std::optional<int> statusOf(const Response&);

/// The session a URL carries
std::optional<std::string> sessionParamOf(std::string_view url);

/// The session in a root tileset's content links, the first found walking down from the root
std::optional<std::string> sessionOf(std::string_view tilesetJson);

} // namespace tiles3d
} // namespace mln
