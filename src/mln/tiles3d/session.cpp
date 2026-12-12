#include <mln/tiles3d/session.hpp>

#include <mln/storage/response.hpp>

#include <rapidjson/document.h>

#include <charconv>
#include <vector>

namespace mln {
namespace tiles3d {

namespace {

constexpr int expired = 400;

std::optional<std::string> sessionParam(std::string_view uri) {
    const auto q = uri.find('?');
    if (q == std::string_view::npos) return std::nullopt;
    auto query = uri.substr(q + 1);
    while (!query.empty()) {
        const auto amp = query.find('&');
        const auto pair = query.substr(0, amp);
        if (pair.starts_with("session=") && pair.size() > 8) return std::string(pair.substr(8));
        if (amp == std::string_view::npos) break;
        query.remove_prefix(amp + 1);
    }
    return std::nullopt;
}

} // namespace

std::optional<std::string> sessionParamOf(std::string_view url) {
    return sessionParam(url);
}

bool isRefusal(int status) {
    return status == 401 || status == 403 || status == 429 || status == 501;
}

SessionVerdict verdictFor(const SessionAttempt& attempt) {
    if (!attempt.status) return SessionVerdict::Keep;
    if (isRefusal(*attempt.status)) return SessionVerdict::Refuse;
    if (*attempt.status != expired || !attempt.sentSession) return SessionVerdict::Keep;
    if (attempt.renewing || attempt.sentSession != attempt.session) return SessionVerdict::Retry;
    if (attempt.renewedAt && attempt.now - *attempt.renewedAt < renewInterval) return SessionVerdict::Keep;
    return SessionVerdict::Renew;
}

std::optional<int> statusOf(const Response& response) {
    if (!response.error) return std::nullopt;
    const auto& error = *response.error;
    if (error.reason == Response::Error::Reason::RateLimit) return 429;
    if (error.reason == Response::Error::Reason::NotFound) return 404;
    constexpr std::string_view prefix = "HTTP status code ";
    const std::string_view message = error.message;
    if (!message.starts_with(prefix)) return std::nullopt;
    int status = 0;
    const auto digits = message.substr(prefix.size());
    const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), status);
    if (ec != std::errc() || end == digits.data()) return std::nullopt;
    return status;
}

std::optional<std::string> sessionOf(std::string_view tilesetJson) {
    rapidjson::Document doc;
    doc.Parse(tilesetJson.data(), tilesetJson.size());
    if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("root")) return std::nullopt;
    std::vector<const rapidjson::Value*> pending{&doc["root"]};
    while (!pending.empty()) {
        const auto* tile = pending.back();
        pending.pop_back();
        if (!tile->IsObject()) continue;
        if (tile->HasMember("content") && (*tile)["content"].IsObject()) {
            const auto& content = (*tile)["content"];
            for (const char* key : {"uri", "url"}) {
                if (content.HasMember(key) && content[key].IsString()) {
                    if (auto session = sessionParam(content[key].GetString())) return session;
                }
            }
        }
        if (tile->HasMember("children") && (*tile)["children"].IsArray()) {
            for (const auto& child : (*tile)["children"].GetArray()) pending.push_back(&child);
        }
    }
    return std::nullopt;
}

} // namespace tiles3d
} // namespace mln
