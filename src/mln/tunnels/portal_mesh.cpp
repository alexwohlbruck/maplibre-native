#include <mln/tunnels/portal_mesh.hpp>

#include <mln/util/string.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace mln {
namespace tunnels {

namespace {

constexpr double nan = std::numeric_limits<double>::quiet_NaN();

/// The furthest, in metres, a skewed headwall's corner may stand along the bore from where a square one would
constexpr double skewLimit = 1.5;
/// How far a wall's top stands over the ground beside it, in metres
constexpr double cap = 0.15;
/// How far a wall's face runs down past the floor, so the terrain never shows a gap under it
constexpr double foot = 0.5;

/// JavaScript's `Number(text)`
double number(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\n\r\f\v");
    if (first == std::string_view::npos) return 0;
    const auto last = text.find_last_not_of(" \t\n\r\f\v");
    const std::string trimmed(text.substr(first, last - first + 1));
    const std::string_view unsigned_ = trimmed[0] == '+' || trimmed[0] == '-' ? std::string_view(trimmed).substr(1)
                                                                              : std::string_view(trimmed);
    if (unsigned_ == "Infinity")
        return trimmed[0] == '-' ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::infinity();
    if (unsigned_.empty() || !(std::isdigit(static_cast<unsigned char>(unsigned_[0])) || unsigned_[0] == '.')) {
        return nan;
    }
    char* end = nullptr;
    const double value = std::strtod(trimmed.c_str(), &end);
    return end == trimmed.c_str() + trimmed.size() ? value : nan;
}

/// JavaScript's `Number(value)`, NaN for a property that is missing
double number(const PropertyMap& props, const char* name) {
    const auto it = props.find(name);
    if (it == props.end()) return nan;
    return it->second.match([](const std::string& s) { return number(s); },
                            [](bool b) { return b ? 1.0 : 0.0; },
                            [](uint64_t n) { return static_cast<double>(n); },
                            [](int64_t n) { return static_cast<double>(n); },
                            [](double n) { return n; },
                            [](const NullValue&) { return 0.0; },
                            [](const auto&) { return nan; });
}

const std::string* text(const PropertyMap& props, const char* name) {
    const auto it = props.find(name);
    return it != props.end() && it->second.is<std::string>() ? &it->second.get<std::string>() : nullptr;
}

std::vector<std::string_view> split(std::string_view s, char separator) {
    std::vector<std::string_view> out;
    for (std::size_t start = 0;;) {
        const auto end = s.find(separator, start);
        out.push_back(s.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));
        if (end == std::string_view::npos) return out;
        start = end + 1;
    }
}

/// A profile served as decimetres joined by commas, in metres
std::vector<double> parseProfile(const std::string* text) {
    std::vector<double> out;
    if (!text || text->empty()) return out;
    for (const auto part : split(*text, ',')) out.push_back(number(part) / 10);
    return out;
}

/// A served line's exact samples: the first as lng,lat and each after as a step from the last, in 1e-7 degrees
std::vector<Point> parseLine(const std::string* text) {
    std::vector<Point> out;
    if (!text || text->empty()) return out;
    double x = 0, y = 0;
    for (const auto pair : split(*text, ';')) {
        const auto parts = split(pair, ',');
        x += number(parts[0]);
        y += parts.size() > 1 ? number(parts[1]) : nan;
        out.push_back(mercator(x / 1e7, y / 1e7));
    }
    return out;
}

std::string idOf(const PropertyMap& props) {
    const auto it = props.find("id");
    if (it == props.end()) return "undefined";
    return it->second.match([](const std::string& s) { return s; },
                            [](bool b) { return std::string(b ? "true" : "false"); },
                            [](uint64_t n) { return util::toString(n); },
                            [](int64_t n) { return util::toString(n); },
                            [](double n) { return util::toString(n); },
                            [](const NullValue&) { return std::string("null"); },
                            [](const auto&) { return std::string(); });
}

std::optional<BoreKind> kindOf(const std::string* kind) {
    if (!kind) return std::nullopt;
    if (*kind == "road") return BoreKind::Road;
    if (*kind == "path") return BoreKind::Path;
    if (*kind == "rail") return BoreKind::Rail;
    return std::nullopt;
}

/// An index served as a number: whole and not negative, or nullopt
std::optional<std::size_t> indexOf(double value) {
    if (!(value >= 0) || std::floor(value) != value) return std::nullopt;
    return static_cast<std::size_t>(value);
}

Point heading(const Point& a, const Point& b) {
    const double length = std::hypot(b[0] - a[0], b[1] - a[1]);
    const double l = length != 0 ? length : 1;
    return {(b[0] - a[0]) / l, (b[1] - a[1]) / l};
}

double sign(double v) {
    return v > 0 ? 1 : v < 0 ? -1 : v;
}

Vertex3 at3(const Point& p, double z) {
    return {p[0], p[1], z};
}

Rgb scaled(const Rgb& color, double k) {
    return {color[0] * k, color[1] * k, color[2] * k};
}

} // namespace

std::optional<ServedCut> parseCut(const PropertyMap& props) {
    auto points = parseLine(text(props, "line"));
    auto floor = parseProfile(text(props, "floor"));
    std::array<std::vector<double>, 2> walls{parseProfile(text(props, "wall_left")),
                                             parseProfile(text(props, "wall_right"))};
    const double atValue = number(props, "at");
    const double openValue = number(props, "open");
    const auto kind = kindOf(text(props, "kind"));
    if (!kind || !(openValue >= 0 && openValue < atValue && atValue < static_cast<double>(points.size()) - 1)) {
        return std::nullopt;
    }
    const auto at = indexOf(atValue);
    const auto open = indexOf(openValue);
    if (!at || !open) return std::nullopt;
    if (floor.size() != points.size() || walls[0].size() != points.size() || walls[1].size() != points.size()) {
        return std::nullopt;
    }
    const auto spans = parseProfile(text(props, "piers"));
    std::vector<std::array<double, 2>> piers;
    for (std::size_t i = 0; i + 1 < spans.size(); i += 2) piers.push_back({spans[i], spans[i + 1]});
    std::optional<Point> face;
    if (const auto* served = text(props, "face"); served && !served->empty()) {
        const auto parts = split(*served, ',');
        face = Point{number(parts[0]), parts.size() > 1 ? number(parts[1]) : nan};
    }
    auto cover = parseProfile(text(props, "cover"));
    const auto under = props.find("under");
    const auto* shared = text(props, "shared");
    const std::size_t count = points.size();
    return ServedCut{
        .key = idOf(props),
        .points = std::move(points),
        .at = *at,
        .edges = {number(props, "left_edge"), number(props, "right_edge")},
        .cut = Cut{.floor = std::move(floor),
                   .walls = std::move(walls),
                   .open = *open,
                   .crown = number(props, "crown"),
                   .headroom = number(props, "headroom"),
                   .base = number(props, "base")},
        .kind = *kind,
        .face = face,
        .piers = std::move(piers),
        .cover = cover.size() == count - *at ? std::optional(std::move(cover)) : std::nullopt,
        .under = under != props.end() && under->second.is<bool>() && under->second.get<bool>(),
        .shared = shared && !shared->empty() ? std::optional(*shared) : std::nullopt,
    };
}

std::vector<Point> truncate(const std::vector<Point>& points, double metres) {
    const auto d = along(points);
    std::vector<Point> out{points[0]};
    for (std::size_t i = 1; i < points.size(); i++) {
        if (d[i] < metres) {
            out.push_back(points[i]);
            continue;
        }
        const double span = d[i] - d[i - 1];
        const double t = (metres - d[i - 1]) / (span != 0 ? span : 1);
        out.push_back({points[i - 1][0] + (points[i][0] - points[i - 1][0]) * t,
                       points[i - 1][1] + (points[i][1] - points[i - 1][1]) * t});
        break;
    }
    return out;
}

HeadwallFrame headwallFrame(const std::vector<Point>& points,
                            std::size_t at,
                            const std::array<double, 2>& edges,
                            const Point& origin,
                            const std::optional<Point>& face) {
    const std::size_t n = points.size();
    const double scale = 1 / terrain::metresPerUnit(points[at][1]);
    const auto [tx, ty] = heading(points[std::min(at, n - 2)], points[std::min(at + 1, n - 1)]);
    const double across = face ? std::abs((*face)[1] * tx - (*face)[0] * ty) : 1;
    // Askew by more than the samples either side can follow, the walls beside it would cross; it stands square
    const bool askew = face &&
                       (std::max(edges[0], edges[1]) + kerb + margin) * std::sqrt(1 - across * across) / across <=
                           skewLimit;
    const double lean = askew ? sign((*face)[1] * tx - (*face)[0] * ty) : 1;
    const double wx = askew ? (*face)[0] * lean : -ty;
    const double wy = askew ? (*face)[1] * lean : tx;
    const double skew = wy * tx - wx * ty;
    const Point base = points[at];
    auto onFace = [=](double metres) -> Point {
        return {base[0] + (wx * metres * scale) / skew - origin[0], base[1] + (wy * metres * scale) / skew - origin[1]};
    };
    return {.heading = {tx, ty},
            .scale = scale,
            .onFace = onFace,
            .corners = {onFace(edges[0] + kerb + margin), onFace(-(edges[1] + kerb + margin))}};
}

void portalMesh(const std::vector<Point>& points,
                std::size_t at,
                const std::array<double, 2>& edges,
                const Cut& cut,
                const Point& origin,
                const PortalColors& colors,
                PortalMesh& out,
                const std::optional<Point>& face,
                const std::vector<std::array<double, 2>>& piers,
                bool through) {
    std::size_t n = points.size();
    if (!through) {
        const auto inBore = along({points.begin() + static_cast<std::ptrdiff_t>(at), points.end()});
        n = std::min(n, at + 1 + static_cast<std::size_t>(std::ranges::count_if(inBore, [](double m) {
                            return m > 0 && m <= boreDrawn;
                        })));
    }
    const auto frame = headwallFrame(points, at, edges, origin, face);
    const auto [tx, ty] = frame.heading;
    const auto& onFace = frame.onFace;
    const auto h = [&](double m) {
        return m * frame.scale;
    };
    auto wall = outline(points, {edges[0] + kerb, edges[1] + kerb}, origin);
    auto back = outline(points, {edges[0] + kerb + margin, edges[1] + kerb + margin}, origin);
    const auto square = [&](double left, double right) {
        return Edges{.left = onFace(left), .right = onFace(-right)};
    };
    wall[at] = square(edges[0] + kerb, edges[1] + kerb);
    back[at] = square(edges[0] + kerb + margin, edges[1] + kerb + margin);
    const auto v = [&](const Point& p, double m) {
        return at3(p, h(m));
    };
    const auto& floor = cut.floor;
    const auto& walls = cut.walls;
    const auto d = along(points);
    const auto shade = [&](std::size_t i, const Rgb& color) {
        return scaled(color, 0.05 + 0.45 * std::exp(-(d[i] - d[at]) / 5));
    };
    enum Side {
        Left,
        Right
    };
    const auto pick = [](const Edges& e, Side side) {
        return side == Left ? e.left : e.right;
    };
    // A quad given as its left-side corners, mirrored for the right so both face the same way
    const auto sided = [&](Side side, const std::array<Vertex3, 4>& c, const Rgb& color) {
        if (side == Left) {
            quad(out.walls, c[0], c[1], c[2], c[3], color);
        } else {
            quad(out.walls, c[3], c[2], c[1], c[0], color);
        }
    };
    // The opening the lid marks stops at the headwall's top at the face: a wall standing higher beside the portal
    // holds back ground, not open air over the bore
    const auto lidTop = [&](int side, std::size_t i) {
        return (i == at ? std::min(walls[side][i], cut.crown) : walls[side][i]) + cap;
    };
    for (std::size_t i = cut.open + 1; i <= at; i++) {
        const std::size_t a = i - 1, b = i;
        quad(out.lid,
             v(wall[a].left, lidTop(0, a)),
             v(wall[a].right, lidTop(1, a)),
             v(wall[b].right, lidTop(1, b)),
             v(wall[b].left, lidTop(0, b)),
             colors.concrete);
        quad(out.floor,
             v(wall[a].left, floor[a]),
             v(wall[a].right, floor[a]),
             v(wall[b].right, floor[b]),
             v(wall[b].left, floor[b]),
             colors.surface);
        for (const Side side : {Left, Right}) {
            const auto& top = walls[side == Left ? 0 : 1];
            if (top[a] - floor[a] < 0.05 && top[b] - floor[b] < 0.05) continue;
            const double t0 = top[a] + cap, t1 = top[b] + cap;
            sided(side,
                  {v(pick(wall[a], side), floor[a] - foot),
                   v(pick(wall[b], side), floor[b] - foot),
                   v(pick(wall[b], side), t1),
                   v(pick(wall[a], side), t0)},
                  colors.concrete);
            sided(side,
                  {v(pick(wall[a], side), t0),
                   v(pick(wall[b], side), t1),
                   v(pick(back[b], side), t1),
                   v(pick(back[a], side), t0)},
                  colors.parapet);
            // Its back runs down to the floor too, so a wall the ground beside falls away from stands solid
            sided(side,
                  {v(pick(back[a], side), t0),
                   v(pick(back[b], side), t1),
                   v(pick(back[b], side), floor[b] - foot),
                   v(pick(back[a], side), floor[a] - foot)},
                  colors.parapet);
        }
    }
    // The headwall: its face over the mouth and beside it, and its top
    const double mouth = floor[at] + cut.headroom;
    const double crownL = cut.crown + cap, crownR = cut.crown + cap;
    const auto behind = [&](const Point& p) -> Point {
        return {p[0] + tx * h(headwallDepth), p[1] + ty * h(headwallDepth)};
    };
    const Point l = back[at].left, r = back[at].right;
    const Point bl = behind(l), br = behind(r);
    quad(out.walls, v(r, mouth), v(l, mouth), v(l, crownL), v(r, crownR), colors.concrete);
    // Down to the lowest ground beside it, so a headwall over a falling bank does not hang in the air
    const double base = std::min(floor[at], cut.base) - foot;
    for (const Side side : {Left, Right}) {
        sided(side,
              {v(pick(back[at], side), base),
               v(pick(wall[at], side), base),
               v(pick(wall[at], side), mouth),
               v(pick(back[at], side), mouth)},
              colors.concrete);
    }
    quad(out.walls, v(l, crownL), v(r, crownR), v(br, crownR), v(bl, crownL), colors.parapet);
    // Its back and sides, down into the ground, so it stands solid from behind; the bore runs through
    const Point wl = behind(wall[at].left), wr = behind(wall[at].right);
    quad(out.walls, v(br, mouth), v(bl, mouth), v(bl, crownL), v(br, crownR), colors.concrete);
    quad(out.walls, v(bl, base), v(wl, base), v(wl, mouth), v(bl, mouth), colors.concrete);
    quad(out.walls, v(wr, base), v(br, base), v(br, mouth), v(wr, mouth), colors.concrete);
    quad(out.walls, v(l, base), v(bl, base), v(bl, crownL), v(l, crownL), colors.concrete);
    quad(out.walls, v(br, base), v(r, base), v(r, crownR), v(br, crownR), colors.concrete);
    // One opening between each pier and the next; each pier's face stands in the headwall
    std::vector<double> bounds{-(edges[1] + kerb)};
    for (const auto& [from, to] : piers) {
        bounds.push_back(from);
        bounds.push_back(to);
    }
    bounds.push_back(edges[0] + kerb);
    for (std::size_t k = 0; k + 1 < bounds.size(); k += 2) {
        const Point right = onFace(bounds[k]), left = onFace(bounds[k + 1]);
        quad(out.mouth,
             v(left, floor[at] - foot),
             v(right, floor[at] - foot),
             v(right, mouth),
             v(left, mouth),
             colors.bore);
        if (k) {
            quad(out.walls,
                 v(onFace(bounds[k - 1]), floor[at] - foot),
                 v(right, floor[at] - foot),
                 v(right, mouth),
                 v(onFace(bounds[k - 1]), mouth),
                 colors.concrete);
        }
    }
    std::vector<std::array<std::vector<Point>, 2>> pierSides;
    for (const auto& [from, to] : piers) {
        const auto sides = outline(points, {to, -from}, origin);
        std::array<std::vector<Point>, 2> pier;
        for (std::size_t i = 0; i < sides.size(); i++) {
            pier[0].push_back(i == at ? onFace(from) : sides[i].right);
            pier[1].push_back(i == at ? onFace(to) : sides[i].left);
        }
        pierSides.push_back(std::move(pier));
    }
    // The bore, darkening away from the light, closed off at its far end.
    for (std::size_t i = at + 1; i < n; i++) {
        const std::size_t a = i - 1, b = i;
        const double fa = floor[a], fb = floor[b];
        // Never lower than the mouth's top: a floor falling away inside would leave a gap over the bore
        const double ca = std::max(fa + cut.headroom, mouth), cb = std::max(fb + cut.headroom, mouth);
        const Point la = wall[a].left, lb = wall[b].left, ra = wall[a].right, rb = wall[b].right;
        quad(out.bore, v(la, fa), v(ra, fa), v(rb, fb), v(lb, fb), shade(a, colors.surface));
        quad(out.bore, v(la, fa), v(lb, fb), v(lb, cb), v(la, ca), shade(a, colors.bore));
        quad(out.bore, v(ra, ca), v(rb, cb), v(rb, fb), v(ra, fa), shade(a, colors.bore));
        quad(out.bore, v(la, ca), v(lb, cb), v(rb, cb), v(ra, ca), shade(a, colors.bore));
        for (const auto& [right, left] : pierSides) {
            quad(out.bore, v(right[a], fa), v(right[b], fb), v(right[b], cb), v(right[a], ca), shade(a, colors.bore));
            quad(out.bore, v(left[a], ca), v(left[b], cb), v(left[b], fb), v(left[a], fa), shade(a, colors.bore));
        }
    }
    const std::size_t last = n - 1;
    if (last > at) {
        const double roof = std::max(floor[last] + cut.headroom, mouth);
        quad(out.bore,
             v(wall[last].left, floor[last] - foot),
             v(wall[last].right, floor[last] - foot),
             v(wall[last].right, roof),
             v(wall[last].left, roof),
             shade(last, colors.bore));
    }
}

std::vector<HeadwallJoin> joinHeadwalls(const std::vector<Headwall>& walls,
                                        const PortalColors& colors,
                                        PortalMesh& out) {
    std::vector<HeadwallJoin> joins;
    if (walls.empty()) return joins;
    const auto& lead = walls[0];
    const auto left = [&](const Point& p) {
        return p[0] * -lead.heading[1] + p[1] * lead.heading[0];
    };
    auto sorted = walls;
    std::ranges::stable_sort(sorted, [&](const Headwall& a, const Headwall& b) {
        return left(a.corners[0]) + left(a.corners[1]) - left(b.corners[0]) - left(b.corners[1]) < 0;
    });
    for (std::size_t i = 1; i < sorted.size(); i++) {
        const auto& a = sorted[i - 1];
        const auto& b = sorted[i];
        // The facing corners: a's left and b's right, as sorted from right to left
        const Point p = a.corners[0], q = b.corners[1];
        const double hx = (a.heading[0] + b.heading[0]) / 2, hy = (a.heading[1] + b.heading[1]) / 2;
        const double depth = headwallDepth * a.scale;
        const Point pb{p[0] + hx * depth, p[1] + hy * depth}, qb{q[0] + hx * depth, q[1] + hy * depth};
        const double top = std::max(a.top, b.top), low = std::min(a.foot, b.foot);
        const auto v = [&](const Point& r, double m) {
            return at3(r, m * a.scale);
        };
        quad(out.walls, v(p, low), v(q, low), v(q, top), v(p, top), colors.concrete);
        quad(out.walls, v(qb, low), v(pb, low), v(pb, top), v(qb, top), colors.concrete);
        quad(out.walls, v(p, top), v(q, top), v(qb, top), v(pb, top), colors.parapet);
        joins.push_back({.from = p, .to = q, .behind = {hx, hy}, .top = std::min(a.top, b.top)});
    }
    return joins;
}

} // namespace tunnels
} // namespace mln
