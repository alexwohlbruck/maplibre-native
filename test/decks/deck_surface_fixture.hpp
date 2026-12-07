#pragma once

#include <mln/test/util.hpp>

#include <mln/decks/deck_geometry.hpp>
#include <mln/decks/mesh_file.hpp>
#include <mln/util/io.hpp>
#include <mln/util/rapidjson.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace mln {
namespace decks {
namespace fixture {

/// A straight two-point road deck with its drawn top; `half` metres each side (the web's `testSurface`).
inline DeckSurface testSurface(const std::array<Point, 2>& points,
                               const std::array<double, 2>& z,
                               std::optional<std::vector<double>> ground = std::nullopt,
                               double half = 6) {
    const auto& [a, b] = points;
    const double reach = half / metresPerUnit(a[1]) / std::hypot(b[0] - a[0], b[1] - a[1]);
    const Point left{-(b[1] - a[1]) * reach, (b[0] - a[0]) * reach};
    const auto side = [&](const Point& p, double sign) {
        return Point{p[0] + sign * left[0], p[1] + sign * left[1]};
    };
    const std::array<std::vector<Point>, 2> edges{{{side(a, 1), side(b, 1)}, {side(a, -1), side(b, -1)}}};
    const auto corner = [](const Point& p, double height) {
        return std::array<double, 3>{p[0], p[1], height};
    };
    const Top top{
        corner(edges[0][0], z[0]), corner(edges[1][0], z[0]), corner(edges[1][1], z[1]), corner(edges[0][1], z[1])};
    const std::vector<Point> line{a, b};
    return {.points = line,
            .z = {z[0], z[1]},
            .d = along(line),
            .width = 2 * half + 1,
            .bounds = boundsOf(line, half + 1),
            .bias = std::nullopt,
            .low = std::nullopt,
            .ground = ground ? std::move(ground) : std::vector<double>{z[0] - 8, z[1] - 8},
            .lift = std::nullopt,
            .kind = WayKind::Road,
            .edges = edges,
            .tops = std::vector<Top>{top},
            .sidewalks = false,
            .roofed = false};
}

inline JSDocument readGolden(const std::string& file) {
    JSDocument d;
    d.Parse<rapidjson::kParseFullPrecisionFlag>(util::read_file("test/fixtures/parchment/decks/" + file).c_str());
    return d;
}

inline bool close(double a, double b) {
    return std::abs(a - b) <= 1e-6 * std::max(std::abs(a), std::abs(b)) + 1e-15;
}

inline Point readPoint(const JSValue& v) {
    return {v[0].GetDouble(), v[1].GetDouble()};
}

inline std::vector<Point> readPoints(const JSValue& v) {
    std::vector<Point> out;
    for (const auto& p : v.GetArray()) out.push_back(readPoint(p));
    return out;
}

inline std::vector<double> readNumbers(const JSValue& v) {
    std::vector<double> out;
    for (const auto& n : v.GetArray()) out.push_back(n.GetDouble());
    return out;
}

inline std::optional<std::vector<double>> readOptionalNumbers(const JSValue& v, const char* key) {
    if (!v.HasMember(key)) return std::nullopt;
    return readNumbers(v[key]);
}

inline Bounds readBounds(const JSValue& v) {
    return {.minX = v["minX"].GetDouble(),
            .minY = v["minY"].GetDouble(),
            .maxX = v["maxX"].GetDouble(),
            .maxY = v["maxY"].GetDouble()};
}

inline WayKind readKind(const JSValue& v) {
    const std::string kind = v.GetString();
    return kind == "rail" ? WayKind::Rail : kind == "path" ? WayKind::Path : WayKind::Road;
}

inline DeckSurface readSurface(const JSValue& v) {
    DeckSurface s{.points = readPoints(v["points"]),
                  .z = readNumbers(v["z"]),
                  .d = readNumbers(v["d"]),
                  .width = v["width"].GetDouble(),
                  .bounds = std::nullopt,
                  .bias = readOptionalNumbers(v, "bias"),
                  .low = readOptionalNumbers(v, "low"),
                  .ground = readOptionalNumbers(v, "ground"),
                  .lift = readOptionalNumbers(v, "lift"),
                  .kind = std::nullopt,
                  .edges = std::nullopt,
                  .tops = std::nullopt,
                  .sidewalks = false,
                  .roofed = false};
    if (v.HasMember("bounds")) s.bounds = readBounds(v["bounds"]);
    if (v.HasMember("kind")) s.kind = readKind(v["kind"]);
    if (v.HasMember("edges")) s.edges = std::array{readPoints(v["edges"][0]), readPoints(v["edges"][1])};
    if (v.HasMember("tops")) {
        s.tops.emplace();
        for (const auto& top : v["tops"].GetArray()) {
            Top t;
            for (rapidjson::SizeType c = 0; c < 4; c++) {
                t[c] = {top[c][0].GetDouble(), top[c][1].GetDouble(), top[c][2].GetDouble()};
            }
            s.tops->push_back(t);
        }
    }
    return s;
}

inline Chain readChain(const JSValue& v) {
    return {.points = readPoints(v["points"]),
            .layer = v["layer"].GetInt(),
            .width = v["width"].GetDouble(),
            .kind = readKind(v["kind"]),
            .zoom = std::nullopt,
            .tile = std::nullopt,
            .road = std::nullopt,
            .grounded = {v["grounded"][0].GetBool(), v["grounded"][1].GetBool()},
            .edges = {v["edges"][0].GetDouble(), v["edges"][1].GetDouble()},
            .sides = std::nullopt,
            .caps = std::nullopt};
}

} // namespace fixture
} // namespace decks
} // namespace mln
