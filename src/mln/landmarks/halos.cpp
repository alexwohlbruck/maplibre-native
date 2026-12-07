#include <mln/landmarks/landmarks.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <string>
#include <unordered_map>

namespace mln {
namespace landmarks {

namespace {

using Vec3 = std::array<double, 3>;
using Prim = objects::GlbPrimitive;

constexpr double gap = 1.2;
constexpr double reachShare = 0.3, minReach = 0.8, maxReach = 5;
constexpr double chunky = 0.5;
constexpr double parallel = 0.866;
constexpr double planarShare = 0.85;
constexpr double smallest = 0.6;
constexpr double faint = 1;
constexpr std::size_t maxHalos = 64;

struct Axis {
    Vec3 axis;
    double mid, half;
};
struct Shape {
    Vec3 mean;
    std::array<Axis, 3> axes;
    bool flat;
};
struct Piece {
    std::vector<std::size_t> tris;
    Vec3 min, max;
    Shape shape;
};

double dot(const Vec3& a, const Vec3& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

double at(const Prim& p, uint32_t i, int k) {
    return p.position[static_cast<std::size_t>(i) * 3 + k];
}

Vec3 triangleCross(const Prim& p, std::size_t t) {
    Vec3 e1, e2;
    for (int k = 0; k < 3; k++) {
        e1[k] = at(p, p.index[t + 1], k) - at(p, p.index[t], k);
        e2[k] = at(p, p.index[t + 2], k) - at(p, p.index[t], k);
    }
    return {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
}

/// The distinct vertices of some triangles, in first-seen order as a JavaScript Set keeps them.
std::vector<uint32_t> corners(const Prim& p, const std::vector<std::size_t>& tris) {
    std::vector<uint32_t> out;
    std::unordered_map<uint32_t, bool> seen;
    for (const auto t : tris) {
        for (int j = 0; j < 3; j++) {
            if (seen.emplace(p.index[t + j], true).second) out.push_back(p.index[t + j]);
        }
    }
    return out;
}

double facingArea(const Prim& p, const std::vector<std::size_t>& tris, const Vec3* normal) {
    double area = 0;
    for (const auto t : tris) {
        const auto cross = triangleCross(p, t);
        area += (normal ? std::abs(dot(cross, *normal)) : std::hypot(cross[0], cross[1], cross[2]) / 4) / 2;
    }
    return area;
}

Shape shapeOf(const Prim& p, const std::vector<std::size_t>& tris) {
    const auto points = corners(p, tris);
    Vec3 mean{0, 0, 0};
    for (const auto i : points) {
        for (int k = 0; k < 3; k++) mean[k] += at(p, i, k) / static_cast<double>(points.size());
    }
    std::array<std::array<double, 3>, 3> cov{};
    for (const auto i : points) {
        Vec3 d;
        for (int k = 0; k < 3; k++) d[k] = at(p, i, k) - mean[k];
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) cov[r][c] += d[r] * d[c];
        }
    }
    const auto principal = principalAxes(cov);
    std::array<Axis, 3> axes;
    for (int a = 0; a < 3; a++) {
        double lo = std::numeric_limits<double>::infinity(), hi = -lo;
        for (const auto i : points) {
            const double t = (at(p, i, 0) - mean[0]) * principal[a][0] + (at(p, i, 1) - mean[1]) * principal[a][1] +
                             (at(p, i, 2) - mean[2]) * principal[a][2];
            lo = std::min(lo, t);
            hi = std::max(hi, t);
        }
        axes[a] = {principal[a], (lo + hi) / 2, (hi - lo) / 2};
    }
    std::ranges::stable_sort(axes, [](const Axis& a, const Axis& b) { return b.half < a.half; });
    return {mean, axes, axes[2].half <= axes[1].half * chunky};
}

std::optional<Piece> pieceOf(const Prim& p, std::vector<std::size_t> tris) {
    Vec3 min{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(),
             std::numeric_limits<double>::infinity()};
    Vec3 max{-min[0], -min[0], -min[0]};
    for (const auto i : corners(p, tris)) {
        for (int k = 0; k < 3; k++) {
            min[k] = std::min(min[k], at(p, i, k));
            max[k] = std::max(max[k], at(p, i, k));
        }
    }
    if (std::max({max[0] - min[0], max[1] - min[1], max[2] - min[2]}) < smallest) return std::nullopt;
    auto shape = shapeOf(p, tris);
    return Piece{std::move(tris), min, max, shape};
}

std::vector<int> unionFind(std::size_t n) {
    std::vector<int> parent(n);
    for (std::size_t i = 0; i < n; i++) parent[i] = static_cast<int>(i);
    return parent;
}

int find(std::vector<int>& parent, int i) {
    while (parent[i] != i) i = parent[i] = parent[parent[i]];
    return i;
}

/// Connected pieces of some triangles, joined where they share a vertex position (to the centimetre).
std::vector<Piece> pieces(const Prim& p, const std::vector<std::size_t>& tris) {
    std::map<std::array<long long, 3>, int> ids;
    const auto idOf = [&](uint32_t i) {
        std::array<long long, 3> key{};
        for (int k = 0; k < 3; k++) key[k] = static_cast<long long>(std::floor(at(p, i, k) * 100 + 0.5));
        const auto [it, added] = ids.try_emplace(key, static_cast<int>(ids.size()));
        return it->second;
    };
    std::vector<std::array<int, 3>> vertexIds;
    vertexIds.reserve(tris.size());
    for (const auto t : tris) vertexIds.push_back({idOf(p.index[t]), idOf(p.index[t + 1]), idOf(p.index[t + 2])});
    auto parent = unionFind(ids.size());
    for (const auto& [a, b, c] : vertexIds) {
        parent[find(parent, b)] = find(parent, a);
        parent[find(parent, c)] = find(parent, a);
    }
    std::vector<int> roots;
    std::map<int, std::vector<std::size_t>> byRoot;
    for (std::size_t i = 0; i < tris.size(); i++) {
        const int root = find(parent, vertexIds[i][0]);
        auto [it, added] = byRoot.try_emplace(root);
        if (added) roots.push_back(root);
        it->second.push_back(tris[i]);
    }
    std::vector<Piece> out;
    for (const int root : roots) {
        if (auto piece = pieceOf(p, std::move(byRoot[root]))) out.push_back(std::move(*piece));
    }
    return out;
}

std::vector<std::vector<std::size_t>> facings(const Prim& p, const std::vector<std::size_t>& tris) {
    std::vector<std::pair<Vec3, std::vector<std::size_t>>> groups;
    for (const auto t : tris) {
        const auto n = triangleCross(p, t);
        const double length = std::hypot(n[0], n[1], n[2]);
        if (length < 1e-9) continue;
        const Vec3 unit{n[0] / length, n[1] / length, n[2] / length};
        auto group = std::ranges::find_if(groups, [&](const auto& g) { return std::abs(dot(g.first, unit)) >= parallel; });
        if (group != groups.end()) {
            group->second.push_back(t);
        } else {
            groups.push_back({unit, {t}});
        }
    }
    std::vector<std::vector<std::size_t>> out;
    for (auto& g : groups) out.push_back(std::move(g.second));
    return out;
}

bool planar(const Prim& p, const Piece& piece) {
    if (!piece.shape.flat) return facings(p, piece.tris).size() > 2;
    return facingArea(p, piece.tris, &piece.shape.axes[2].axis) >= planarShare * facingArea(p, piece.tris, nullptr) * 4;
}

std::vector<Piece> split(const Prim& p, const Piece& piece) {
    std::vector<Piece> out;
    for (const auto& tris : facings(p, piece.tris)) {
        for (auto& part : pieces(p, tris)) out.push_back(std::move(part));
    }
    return out;
}

std::vector<Piece> merge(const Prim& p, std::vector<Piece> list) {
    const auto near = [](const Piece& a, const Piece& b) {
        return a.min[1] - gap <= b.max[1] && b.min[1] - gap <= a.max[1] && a.min[2] - gap <= b.max[2] &&
               b.min[2] - gap <= a.max[2];
    };
    const auto facing = [](const Piece& a, const Piece& b) {
        return a.shape.flat && b.shape.flat && std::abs(dot(a.shape.axes[2].axis, b.shape.axes[2].axis)) >= parallel;
    };
    std::ranges::stable_sort(list, [](const Piece& a, const Piece& b) { return a.min[0] < b.min[0]; });
    auto parent = unionFind(list.size());
    for (std::size_t i = 0; i < list.size(); i++) {
        for (std::size_t j = i + 1; j < list.size() && list[j].min[0] - gap <= list[i].max[0]; j++) {
            if (near(list[i], list[j]) && facing(list[i], list[j])) {
                parent[find(parent, static_cast<int>(j))] = find(parent, static_cast<int>(i));
            }
        }
    }
    std::vector<int> roots;
    std::map<int, std::vector<std::size_t>> groups;
    for (std::size_t i = 0; i < list.size(); i++) {
        const int root = find(parent, static_cast<int>(i));
        auto [it, added] = groups.try_emplace(root);
        if (added) roots.push_back(root);
        it->second.push_back(i);
    }
    std::vector<Piece> out;
    for (const int root : roots) {
        const auto& group = groups[root];
        if (group.size() == 1) {
            out.push_back(list[group[0]]);
            continue;
        }
        std::vector<std::size_t> tris;
        for (const auto i : group) tris.insert(tris.end(), list[i].tris.begin(), list[i].tris.end());
        auto merged = pieceOf(p, tris);
        const bool along = merged && merged->shape.flat && std::ranges::all_of(group, [&](std::size_t i) {
                               return std::abs(dot(list[i].shape.axes[2].axis, merged->shape.axes[2].axis)) >=
                                      parallel;
                           });
        if (along) {
            out.push_back(std::move(*merged));
        } else {
            for (const auto i : group) out.push_back(list[i]);
        }
    }
    return out;
}

std::optional<Halo> fit(const Prim& p, const Piece& piece, const Vec3& color) {
    const auto& [mean, axes, flat] = piece.shape;
    if (axes[0].half < 0.05) return std::nullopt;
    Vec3 centre;
    for (int k = 0; k < 3; k++) {
        double s = 0;
        for (const auto& a : axes) s += a.axis[k] * a.mid;
        centre[k] = mean[k] + s;
    }
    const auto scaled = [](const Axis& a) { return Vec3{a.axis[0] * a.half, a.axis[1] * a.half, a.axis[2] * a.half}; };
    const double margin = std::min(maxReach, std::max(minReach, axes[0].half * reachShare));
    const double card = flat ? 4 * axes[0].half * std::max(axes[1].half, 0.05)
                             : std::numbers::pi * axes[0].half * axes[0].half;
    return Halo{.centre = centre,
                .u = scaled(axes[0]),
                .v = scaled(axes[1]),
                .color = color,
                .margin = margin,
                .strength = std::min(1.0, facingArea(p, piece.tris, flat ? &axes[2].axis : nullptr) / card),
                .billboard = !flat};
}

double sizeOf(const Halo& h) {
    return std::hypot(h.u[0], h.u[1], h.u[2]) * std::max(std::hypot(h.v[0], h.v[1], h.v[2]), 0.1);
}

} // namespace

std::array<std::array<double, 3>, 3> principalAxes(std::array<std::array<double, 3>, 3> a) {
    std::array<std::array<double, 3>, 3> v{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    for (int sweep = 0; sweep < 24; sweep++) {
        double off = 0;
        for (int p = 0; p < 2; p++) {
            for (int q = p + 1; q < 3; q++) off += a[p][q] * a[p][q];
        }
        if (off < 1e-18) break;
        for (int p = 0; p < 2; p++) {
            for (int q = p + 1; q < 3; q++) {
                if (std::abs(a[p][q]) < 1e-12) continue;
                const double theta = (a[q][q] - a[p][p]) / (2 * a[p][q]);
                const double sign = theta > 0 ? 1 : theta < 0 ? -1 : 1;
                const double t = sign / (std::abs(theta) + std::sqrt(theta * theta + 1));
                const double c = 1 / std::sqrt(t * t + 1), s = t * c;
                for (int k = 0; k < 3; k++) {
                    const double akp = a[k][p], akq = a[k][q];
                    a[k][p] = c * akp - s * akq;
                    a[k][q] = s * akp + c * akq;
                }
                for (int k = 0; k < 3; k++) {
                    const double apk = a[p][k], aqk = a[q][k];
                    a[p][k] = c * apk - s * aqk;
                    a[q][k] = s * apk + c * aqk;
                }
                for (int k = 0; k < 3; k++) {
                    const double vkp = v[k][p], vkq = v[k][q];
                    v[k][p] = c * vkp - s * vkq;
                    v[k][q] = s * vkp + c * vkq;
                }
            }
        }
    }
    return {{{v[0][0], v[1][0], v[2][0]}, {v[0][1], v[1][1], v[2][1]}, {v[0][2], v[1][2], v[2][2]}}};
}

std::vector<Halo> neonHalos(const std::vector<Prim>& primitives) {
    std::vector<Halo> halos;
    for (const auto& p : primitives) {
        if (!isNeon(p.material) || p.node >= 0) continue;
        Vec3 color;
        for (int i = 0; i < 3; i++) {
            color[i] = std::pow(std::min(1.0, static_cast<double>(p.color[i]) * neonGain + neonLift), 1 / 2.2);
        }
        std::vector<std::size_t> all;
        for (std::size_t t = 0; t + 2 < p.index.size(); t += 3) all.push_back(t);
        std::vector<Piece> flatPieces;
        for (auto& piece : pieces(p, all)) {
            if (planar(p, piece)) {
                flatPieces.push_back(std::move(piece));
            } else {
                for (auto& part : split(p, piece)) flatPieces.push_back(std::move(part));
            }
        }
        for (const auto& piece : merge(p, std::move(flatPieces))) {
            const auto halo = fit(p, piece, color);
            if (halo && 4 * sizeOf(*halo) * halo->strength >= faint) halos.push_back(*halo);
        }
    }
    std::ranges::stable_sort(halos, [](const Halo& a, const Halo& b) { return sizeOf(b) < sizeOf(a); });
    if (halos.size() > maxHalos) halos.resize(maxHalos);
    return halos;
}

std::vector<float> packHalos(const std::vector<Halo>& halos) {
    std::vector<float> out;
    out.reserve(halos.size() * haloFloats);
    for (const auto& h : halos) {
        for (const auto* v : {&h.centre, &h.u, &h.v, &h.color}) {
            for (const double c : *v) out.push_back(static_cast<float>(c));
        }
        out.push_back(static_cast<float>(h.margin));
        out.push_back(static_cast<float>(h.strength));
        out.push_back(h.billboard ? 1.0f : 0.0f);
    }
    return out;
}

} // namespace landmarks
} // namespace mln
