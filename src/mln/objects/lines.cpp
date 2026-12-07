#include <mln/objects/lines.hpp>

#include <mln/objects/object_specs.hpp>
#include <mln/objects/vary.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <numbers>
#include <unordered_map>

namespace mln {
namespace objects {

namespace {

constexpr double pi = std::numbers::pi;
constexpr double metresPerDegree = 2 * pi * 6371008.8 / 360;
constexpr double longestPiece = 20;
constexpr double substationSpan = 80;
constexpr double cutAngle = 3 * pi / 180;

struct LineKind {
    std::string span;
    std::optional<std::string> joint;
    double height;
    std::optional<double> every;
    bool seated = false;
};

const LineKind* lineKind(const std::string& kind) {
    static const std::unordered_map<std::string, LineKind> kinds{
        {"fence", {"fence-span", "fence-post", 1.5, std::nullopt, false}},
        {"wall", {"wall-span", std::nullopt, 1.8, std::nullopt, false}},
        {"retaining_wall", {"wall-span", std::nullopt, 1.2, std::nullopt, false}},
        {"city_wall", {"wall-span", std::nullopt, 6, std::nullopt, false}},
        {"hedge", {"hedge-span", std::nullopt, 1.6, std::nullopt, false}},
        {"guard_rail", {"guard-rail-span", std::nullopt, 0.8, std::nullopt, true}},
        {"catenary", {"catenary-wires", "catenary-mast", 7.4, 55.0, true}},
    };
    const auto it = kinds.find(kind);
    return it == kinds.end() ? nullptr : &it->second;
}

bool insideDegrees(const std::optional<std::array<double, 4>>& b, double lng, double lat) {
    return !b || (lng >= (*b)[0] && lng < (*b)[2] && lat >= (*b)[1] && lat < (*b)[3]);
}

double headingOf(double bearing) {
    return *bearingOf(Value(std::fmod(bearing + 90, 360)));
}

int32_t toInt32(double v) {
    return static_cast<int32_t>(static_cast<int64_t>(v));
}

// --- Stitching (the web's `tile-lines.ts`) ---

struct LineNode {
    double lng, lat;
};

struct Run {
    std::vector<LngLat> verts;
    std::optional<LngLat> before, after;
    const SourceFeature* feature;
};

struct LineEdge {
    const LineNode* from;
    const LineNode* to;
    const SourceFeature* feature;
};

const Run* continuation(const LngLat& v, const LngLat& cut, const std::vector<Run*>& group) {
    const double k = std::cos(v[1] * pi / 180) * metresPerDegree;
    const auto local = [&](const LngLat& p) -> std::array<double, 2> {
        return {(p[0] - v[0]) * k, (p[1] - v[1]) * metresPerDegree};
    };
    const auto [dx, dy] = local(cut);
    const double reach = std::hypot(dx, dy);
    if (!reach) return nullptr;
    const double ux = dx / reach, uy = dy / reach;
    const Run* best = nullptr;
    double nearest = std::numeric_limits<double>::infinity();
    for (const auto* run : group) {
        if (!run->before) continue;
        const auto [wx, wy] = local(run->verts[0]);
        const double along = wx * ux + wy * uy;
        if (along <= 0 || along >= nearest) continue;
        if (std::abs(wx * uy - wy * ux) > std::max(1.0, along * std::sin(cutAngle))) continue;
        const auto [bx, by] = local(*run->before);
        const double ix = wx - bx, iy = wy - by;
        const double inward = std::hypot(ix, iy);
        if (!inward || (ix * ux + iy * uy) / inward < std::cos(cutAngle)) continue;
        best = run;
        nearest = along;
    }
    return best;
}

// --- Power (the web's `power.ts`) ---

struct Structure {
    double height;
    std::vector<std::array<double, 2>> phases;
};

const std::map<std::string, Structure>& structures() {
    static const std::map<std::string, Structure> s{
        {"power-tower", {30, {{21.3, -6.5}, {25.8, -4.2}, {29.7, 0}, {25.8, 4.2}, {21.3, 6.5}}}},
        {"power-portal", {13.5, {{12.3, -3.6}, {12.3, 0}, {12.3, 3.6}}}},
        {"power-pole", {11.2, {{10.7, -1.2}, {11.2, 0}, {10.7, 1.2}}}},
    };
    return s;
}

struct Arm {
    double bearing, length;
    std::string kind;
    bool yard;
};

struct Standing {
    std::string model;
    double bearing;
};

struct Attachment {
    double lng, lat, height, side;
};

double axisOf(const std::vector<Arm>& arms) {
    if (arms.size() == 1) return arms[0].bearing;
    std::array<double, 2> pair{arms[0].bearing, arms[1].bearing};
    double straightest = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < arms.size(); i++) {
        for (std::size_t j = i + 1; j < arms.size(); j++) {
            const double turn = std::cos((arms[i].bearing - arms[j].bearing) * pi / 180);
            if (turn < straightest) {
                straightest = turn;
                pair = {arms[i].bearing, arms[j].bearing};
            }
        }
    }
    return between(pair[1], pair[0] + 180);
}

std::string structureFor(const std::vector<Arm>& arms) {
    if (std::ranges::any_of(arms, [](const Arm& a) { return a.yard; })) return "power-portal";
    if (!std::ranges::any_of(arms, [](const Arm& a) { return a.kind == "power_line"; })) return "power-pole";
    double longest = -std::numeric_limits<double>::infinity();
    for (const auto& a : arms) longest = std::max(longest, a.length);
    return longest < substationSpan ? "power-portal" : "power-tower";
}

std::vector<Attachment> attachments(const LineNode& node, const Standing& standing, double travel) {
    const double facing = std::cos((standing.bearing - travel) * pi / 180) < 0 ? standing.bearing + 180
                                                                              : standing.bearing;
    const double r = facing * pi / 180;
    const double k = std::cos(node.lat * pi / 180) * metresPerDegree;
    std::vector<Attachment> out;
    for (const auto& [height, side] : structures().at(standing.model).phases) {
        out.push_back({node.lng - (std::cos(r) * side) / k, node.lat + (std::sin(r) * side) / metresPerDegree, height, side});
    }
    return out;
}

std::vector<std::pair<Attachment, Attachment>> pairs(const std::vector<Attachment>& from, const std::vector<Attachment>& to) {
    struct At {
        Attachment a;
        double at;
    };
    const auto row = [](const std::vector<Attachment>& list) {
        double reach = 0;
        for (const auto& a : list) reach = std::max(reach, std::abs(a.side));
        if (!reach) reach = 1;
        std::vector<At> out;
        for (const auto& a : list) out.push_back({a, a.side / reach});
        return out;
    };
    const auto nearest = [](double at, const std::vector<At>& list) {
        const At* best = &list[0];
        for (const auto& x : list) {
            if (std::abs(x.at - at) < std::abs(best->at - at)) best = &x;
        }
        return best->a;
    };
    const auto f = row(from), t = row(to);
    std::vector<std::pair<Attachment, Attachment>> out;
    if (f.size() >= t.size()) {
        for (const auto& x : f) out.emplace_back(x.a, nearest(x.at, t));
    } else {
        for (const auto& x : t) out.emplace_back(nearest(x.at, f), x.a);
    }
    return out;
}

std::string conductorFor(const Arm& arm) {
    if (arm.yard) return "power-busbar";
    if (arm.kind != "power_line") return "pole-conductor";
    return arm.length < substationSpan ? "power-busbar" : "power-conductor";
}

} // namespace

Measure measure(const LngLat& a, const LngLat& b) {
    const double k = std::cos(((a[1] + b[1]) / 2) * pi / 180);
    const double east = (b[0] - a[0]) * k * metresPerDegree;
    const double north = (b[1] - a[1]) * metresPerDegree;
    return {std::fmod(std::atan2(east, north) * 180 / pi + 360, 360), std::hypot(east, north)};
}

double between(double b1, double b2) {
    const auto r = [](double d) {
        return d * pi / 180;
    };
    return std::fmod(
        std::atan2(std::sin(r(b1)) + std::sin(r(b2)), std::cos(r(b1)) + std::cos(r(b2))) * 180 / pi + 360, 360);
}

std::vector<LinePlacement> placeLine(const std::string& kind,
                                     const std::vector<std::vector<LngLat>>& lines,
                                     const std::optional<std::array<double, 4>>& bounds) {
    const auto* spec = lineKind(kind);
    if (!spec) return {};
    std::vector<LinePlacement> out;
    struct Segment {
        LngLat a, b;
        Measure m;
    };
    for (const auto& line : lines) {
        std::vector<Segment> segments;
        for (std::size_t k = 1; k < line.size(); k++) segments.push_back({line[k - 1], line[k], measure(line[k - 1], line[k])});
        for (std::size_t k = 0; k < segments.size(); k++) {
            const auto& s = segments[k];
            if (s.m.length <= 0.2) continue;
            const double pieces = std::ceil(s.m.length / longestPiece);
            for (int i = 0; i < pieces; i++) {
                const double t = (i + 0.5) / pieces;
                const double lng = s.a[0] + (s.b[0] - s.a[0]) * t;
                const double lat = s.a[1] + (s.b[1] - s.a[1]) * t;
                if (insideDegrees(bounds, lng, lat)) {
                    out.push_back({lng, lat, spec->span, s.m.bearing, s.m.length / pieces, static_cast<int32_t>(k)});
                }
            }
        }
        if (!spec->joint) continue;
        if (spec->every) {
            const double every = *spec->every;
            double carried = every / 2;
            for (std::size_t k = 0; k < segments.size(); k++) {
                const auto& s = segments[k];
                for (double d = carried; d < s.m.length; d += every) {
                    const double t = d / s.m.length;
                    const double lng = s.a[0] + (s.b[0] - s.a[0]) * t;
                    const double lat = s.a[1] + (s.b[1] - s.a[1]) * t;
                    if (insideDegrees(bounds, lng, lat)) {
                        out.push_back({lng, lat, *spec->joint, s.m.bearing, std::nullopt, static_cast<int32_t>(k)});
                    }
                }
                carried = std::fmod(carried - s.m.length, every);
                if (carried < 0) carried += every;
            }
        } else {
            for (std::size_t k = 0; k < line.size(); k++) {
                const auto& p = line[k];
                if (!insideDegrees(bounds, p[0], p[1])) continue;
                const std::optional<double> before = k > 0 ? std::optional<double>(segments[k - 1].m.bearing)
                                                           : std::nullopt;
                const std::optional<double> after = k < segments.size() ? std::optional<double>(segments[k].m.bearing)
                                                                        : std::nullopt;
                const std::optional<double> bearing = !before ? after : !after ? before : between(*before, *after);
                if (bearing) out.push_back({p[0], p[1], *spec->joint, *bearing, std::nullopt, static_cast<int32_t>(k)});
            }
        }
    }
    return out;
}

ObjectInstance lineInstance(const std::string& kind, const std::optional<Value>& tagHeight, const LinePlacement& p) {
    const auto* spec = lineKind(kind);
    const bool span = p.length.has_value();
    const double height = span && !spec->seated ? tagged(tagHeight, 0.3, 30).value_or(spec->height) : spec->height;
    ObjectInstance o;
    o.lng = p.lng;
    o.lat = p.lat;
    o.height = height;
    o.spread = span && !spec->seated ? 1 : height;
    if (span) {
        o.length = p.length;
        o.conform = true;
    }
    o.heading = headingOf(p.bearing);
    o.shade = 0.92 + cellHash(p.seed, toInt32(jsRound(p.lng * 1e5)), 1) * 0.12;
    o.model = p.model;
    return o;
}

bool isPowerKind(const std::optional<std::string>& kind) {
    return kind == "power_line" || kind == "power_minor_line";
}

std::vector<ObjectInstance> powerNetwork(const std::vector<const SourceFeature*>& features) {
    // Rejoin each line's tile pieces into its real vertices and segments.
    std::map<std::string, std::vector<std::unique_ptr<Run>>> runs;
    for (const auto* feature : features) {
        const auto id = feature->id();
        if (!id) continue;
        const auto bounds = feature->tileDegrees();
        auto& group = runs[*id + "/" + std::to_string(feature->tile.z)];
        for (const auto& line : feature->lines()) {
            Run* run = nullptr;
            for (std::size_t k = 0; k < line.size(); k++) {
                const auto& p = line[k];
                if (insideDegrees(bounds, p[0], p[1])) {
                    if (!run) {
                        group.push_back(std::make_unique<Run>(Run{
                            {}, k > 0 ? std::optional<LngLat>(line[k - 1]) : std::nullopt, std::nullopt, feature}));
                        run = group.back().get();
                    }
                    run->verts.push_back(p);
                } else if (run) {
                    run->after = p;
                    run = nullptr;
                }
            }
        }
    }

    std::map<std::pair<double, double>, std::unique_ptr<LineNode>> nodes;
    std::vector<const LineNode*> nodeOrder;
    const auto node = [&](const LngLat& p) -> const LineNode* {
        auto& n = nodes[{p[0], p[1]}];
        if (!n) {
            n = std::make_unique<LineNode>(LineNode{p[0], p[1]});
            nodeOrder.push_back(n.get());
        }
        return n.get();
    };
    std::vector<LineEdge> edges;
    for (auto& [key, group] : runs) {
        std::vector<Run*> list;
        for (auto& run : group) list.push_back(run.get());
        for (const auto* run : list) {
            for (std::size_t k = 1; k < run->verts.size(); k++) {
                edges.push_back({node(run->verts[k - 1]), node(run->verts[k]), run->feature});
            }
            if (!run->after) continue;
            if (const auto* next = continuation(run->verts.back(), *run->after, list)) {
                edges.push_back({node(run->verts.back()), node(next->verts[0]), run->feature});
            }
        }
    }

    struct Edge {
        const LineNode* from;
        const LineNode* to;
        Arm arm;
    };
    std::vector<Edge> measured;
    for (const auto& e : edges) {
        const auto m = measure({e.from->lng, e.from->lat}, {e.to->lng, e.to->lat});
        if (!(m.length > 0.2)) continue;
        const auto line = e.feature->string("line");
        measured.push_back(
            {e.from, e.to, {m.bearing, m.length, e.feature->string("kind").value_or(""), line == "busbar" || line == "bay"}});
    }
    std::map<const LineNode*, std::vector<Arm>> arms;
    std::vector<const LineNode*> armOrder;
    const auto arm = [&](const LineNode* n, Arm a) {
        auto [it, added] = arms.try_emplace(n);
        if (added) armOrder.push_back(n);
        it->second.push_back(std::move(a));
    };
    for (const auto& e : measured) {
        arm(e.from, e.arm);
        Arm back = e.arm;
        back.bearing = std::fmod(e.arm.bearing + 180, 360);
        arm(e.to, back);
    }

    std::vector<ObjectInstance> out;
    std::map<const LineNode*, Standing> standing;
    for (const auto* n : armOrder) {
        const auto& list = arms.at(n);
        const Standing s{structureFor(list), axisOf(list)};
        standing.emplace(n, s);
        const double height = structures().at(s.model).height;
        ObjectInstance o;
        o.lng = n->lng;
        o.lat = n->lat;
        o.height = height;
        o.spread = height;
        o.heading = headingOf(s.bearing);
        o.shade = 0.94 + cellHash(toInt32(jsRound(n->lng * 1e5)), toInt32(jsRound(n->lat * 1e5)), 1) * 0.1;
        o.model = s.model;
        out.push_back(std::move(o));
    }
    for (const auto& e : measured) {
        const auto from = attachments(*e.from, standing.at(e.from), e.arm.bearing);
        const auto to = attachments(*e.to, standing.at(e.to), e.arm.bearing);
        const auto model = conductorFor(e.arm);
        for (const auto& [a, b] : pairs(from, to)) {
            const auto m = measure({a.lng, a.lat}, {b.lng, b.lat});
            const double height = (a.height + b.height) / 2;
            ObjectInstance o;
            o.lng = (a.lng + b.lng) / 2;
            o.lat = (a.lat + b.lat) / 2;
            o.height = height;
            o.spread = height;
            o.length = m.length;
            o.rise = b.height - a.height;
            o.conform = true;
            o.heading = headingOf(m.bearing);
            o.shade = 1;
            o.model = model;
            out.push_back(std::move(o));
        }
    }
    return out;
}

} // namespace objects
} // namespace mln
