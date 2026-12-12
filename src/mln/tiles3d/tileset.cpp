#include <mln/tiles3d/tileset.hpp>

#include <rapidjson/document.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace mln {
namespace tiles3d {

namespace {

/// Where Google's tilesets name their children: on its own host, or as a bare path that resolves against ours.
constexpr std::string_view googlePrefix = "/v1/3dtiles/";

std::string_view originOf(std::string_view url) {
    const auto scheme = url.find("://");
    if (scheme == std::string_view::npos) return {};
    const auto slash = url.find('/', scheme + 3);
    return url.substr(0, slash);
}

std::string_view directoryOf(std::string_view url) {
    const auto path = pathOf(url);
    return path.substr(0, path.rfind('/') + 1);
}

std::optional<std::string> queryParam(std::string_view url, std::string_view name) {
    const auto q = url.find('?');
    if (q == std::string_view::npos) return std::nullopt;
    auto query = url.substr(q + 1);
    while (!query.empty()) {
        const auto amp = query.find('&');
        const auto pair = query.substr(0, amp);
        const auto eq = pair.find('=');
        if (eq != std::string_view::npos && pair.substr(0, eq) == name) return std::string(pair.substr(eq + 1));
        if (amp == std::string_view::npos) break;
        query.remove_prefix(amp + 1);
    }
    return std::nullopt;
}

std::string withParam(const std::string& url, std::string_view name, const std::string& value) {
    return url + (url.find('?') == std::string::npos ? "?" : "&") + std::string(name) + "=" + value;
}

std::string withoutParam(const std::string& url, std::string_view name) {
    const auto q = url.find('?');
    if (q == std::string::npos) return url;
    std::string kept;
    std::string_view query = std::string_view(url).substr(q + 1);
    while (!query.empty()) {
        const auto amp = query.find('&');
        const auto pair = query.substr(0, amp);
        const auto eq = pair.find('=');
        if (pair.substr(0, eq) != name) {
            kept += kept.empty() ? "" : "&";
            kept += pair;
        }
        if (amp == std::string_view::npos) break;
        query.remove_prefix(amp + 1);
    }
    return url.substr(0, q) + (kept.empty() ? "" : "?" + kept);
}

Vec3 vec3(const rapidjson::Value& array, rapidjson::SizeType at) {
    return {array[at].GetDouble(), array[at + 1].GetDouble(), array[at + 2].GetDouble()};
}

Box boxOfPoints(const std::vector<Vec3>& points) {
    Vec3 lo{std::numeric_limits<double>::max(), std::numeric_limits<double>::max(), std::numeric_limits<double>::max()};
    Vec3 hi{-lo[0], -lo[1], -lo[2]};
    for (const auto& p : points) {
        for (int i = 0; i < 3; i++) {
            lo[i] = std::min(lo[i], p[i]);
            hi[i] = std::max(hi[i], p[i]);
        }
    }
    Box box;
    for (int i = 0; i < 3; i++) {
        box.centre[i] = (lo[i] + hi[i]) / 2;
        box.halfAxes[i] = {0, 0, 0};
        box.halfAxes[i][i] = (hi[i] - lo[i]) / 2;
    }
    return box;
}

Box readVolume(const rapidjson::Value& volume, const Mat4& transform) {
    if (volume.HasMember("box") && volume["box"].IsArray() && volume["box"].Size() == 12) {
        const auto& b = volume["box"];
        Box box;
        box.centre = transformPoint(transform, vec3(b, 0));
        for (rapidjson::SizeType i = 0; i < 3; i++) box.halfAxes[i] = transformDirection(transform, vec3(b, 3 + i * 3));
        return box;
    }
    if (volume.HasMember("sphere") && volume["sphere"].IsArray() && volume["sphere"].Size() == 4) {
        const auto& s = volume["sphere"];
        const Vec3 centre = transformPoint(transform, vec3(s, 0));
        const double scale = length(transformDirection(transform, {1, 0, 0}));
        const double r = s[3].GetDouble() * scale;
        Box box;
        box.centre = centre;
        box.halfAxes = {Vec3{r, 0, 0}, Vec3{0, r, 0}, Vec3{0, 0, r}};
        return box;
    }
    if (volume.HasMember("region") && volume["region"].IsArray() && volume["region"].Size() == 6) {
        // Radians west, south, east, north and metres low, high; regions ignore the transform.
        const auto& r = volume["region"];
        constexpr double toDeg = 180 / 3.14159265358979323846;
        std::vector<Vec3> points;
        for (int i = 0; i <= 2; i++) {
            for (int j = 0; j <= 2; j++) {
                for (int k : {4, 5}) {
                    const double lng = (r[0].GetDouble() + (r[2].GetDouble() - r[0].GetDouble()) * i / 2) * toDeg;
                    const double lat = (r[1].GetDouble() + (r[3].GetDouble() - r[1].GetDouble()) * j / 2) * toDeg;
                    points.push_back(toEcef({lng, lat, r[k].GetDouble()}));
                }
            }
        }
        return boxOfPoints(points);
    }
    throw std::runtime_error("3D tile without a box, sphere or region");
}

std::shared_ptr<Tile> readTile(const rapidjson::Value& json,
                               const std::string& url,
                               UrlRules& rules,
                               const Mat4& parentTransform,
                               bool parentReplace,
                               int depth) {
    auto tile = std::make_shared<Tile>();
    tile->transform = parentTransform;
    if (json.HasMember("transform") && json["transform"].IsArray() && json["transform"].Size() == 16) {
        Mat4 local{};
        for (rapidjson::SizeType i = 0; i < 16; i++) local[i] = json["transform"][i].GetDouble();
        tile->transform = multiply(parentTransform, local);
    }
    if (!json.HasMember("boundingVolume")) throw std::runtime_error("3D tile without a bounding volume");
    tile->volume = readVolume(json["boundingVolume"], tile->transform);
    tile->geometricError = json.HasMember("geometricError") && json["geometricError"].IsNumber()
                               ? json["geometricError"].GetDouble()
                               : 0;
    tile->replace = parentReplace;
    if (json.HasMember("refine") && json["refine"].IsString()) {
        tile->replace = std::string_view(json["refine"].GetString()) != "ADD";
    }
    tile->depth = depth;
    if (json.HasMember("content") && json["content"].IsObject()) {
        const auto& content = json["content"];
        const char* key = content.HasMember("uri") ? "uri" : content.HasMember("url") ? "url" : nullptr;
        if (key && content[key].IsString()) {
            tile->url = rules.resolve(url, content[key].GetString());
            const auto path = pathOf(tile->url);
            tile->content = path.ends_with(".json") ? Tile::Content::Tileset : Tile::Content::Mesh;
        }
    }
    if (json.HasMember("children") && json["children"].IsArray()) {
        for (const auto& child : json["children"].GetArray()) {
            auto c = readTile(child, url, rules, tile->transform, tile->replace, depth + 1);
            c->parent = tile.get();
            tile->children.push_back(std::move(c));
        }
    }
    return tile;
}

} // namespace

double Box::distanceTo(const Vec3& point) const {
    const Vec3 d{point[0] - centre[0], point[1] - centre[1], point[2] - centre[2]};
    double sum = 0;
    for (const auto& axis : halfAxes) {
        const double half = length(axis);
        if (half <= 0) continue;
        const double along = std::abs(dot(d, axis)) / half;
        if (along > half) sum += (along - half) * (along - half);
    }
    return std::sqrt(sum);
}

std::array<Vec3, 8> Box::corners() const {
    std::array<Vec3, 8> out{};
    for (int i = 0; i < 8; i++) {
        const double sx = (i & 1) ? 1 : -1, sy = (i & 2) ? 1 : -1, sz = (i & 4) ? 1 : -1;
        for (int k = 0; k < 3; k++) {
            out[i][k] = centre[k] + sx * halfAxes[0][k] + sy * halfAxes[1][k] + sz * halfAxes[2][k];
        }
    }
    return out;
}

double Box::largestHalfAxis() const {
    return std::max({length(halfAxes[0]), length(halfAxes[1]), length(halfAxes[2])});
}

std::string_view pathOf(std::string_view url) {
    return url.substr(0, url.find('?'));
}

UrlRules::UrlRules(std::string rootUrl_)
    : rootUrl(std::move(rootUrl_)),
      proxyBase(directoryOf(rootUrl)) {}

std::string UrlRules::resolve(const std::string& base, const std::string& ref) {
    std::string url;
    if (ref.find("://") != std::string::npos) {
        url = ref;
    } else if (ref.starts_with("/")) {
        url = std::string(originOf(base)) + ref;
    } else {
        url = std::string(directoryOf(base)) + ref;
    }
    const auto origin = originOf(url);
    if (std::string_view(url).substr(origin.size()).starts_with(googlePrefix)) {
        url = proxyBase + url.substr(origin.size() + googlePrefix.size());
    }
    if (auto found = queryParam(url, "session")) {
        if (!session_) session_ = std::move(found);
    } else if (session_) {
        url = withParam(url, "session", *session_);
    }
    if (!queryParam(url, "key")) {
        if (auto key = queryParam(rootUrl, "key")) url = withParam(url, "key", *key);
    }
    return url;
}

std::string UrlRules::sign(const std::string& url) const {
    if (!renewed || !session_) return url;
    return withParam(withoutParam(url, "session"), "session", *session_);
}

void UrlRules::renew(std::string session) {
    session_ = std::move(session);
    renewed = true;
}

std::shared_ptr<Tile> parseTileset(std::string_view json, const std::string& url, UrlRules& rules, const Tile* parent) {
    rapidjson::Document doc;
    doc.Parse(json.data(), json.size());
    if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("root") || !doc["root"].IsObject()) {
        throw std::runtime_error("not a 3D Tiles tileset");
    }
    return readTile(doc["root"],
                    url,
                    rules,
                    parent ? parent->transform : identity(),
                    parent ? parent->replace : true,
                    parent ? parent->depth + 1 : 0);
}

} // namespace tiles3d
} // namespace mln
