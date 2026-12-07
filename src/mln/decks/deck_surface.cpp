#include <mln/decks/deck_surface.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <utility>

namespace mln {
namespace decks {

namespace {

constexpr double inf = std::numeric_limits<double>::infinity();

/// Degrees past the best-aligned deck that another may stray from a mark's heading and still run its way.
constexpr double aligned = 12;

/// Metres within which a line that follows a centreline counts two decks as equally near.
constexpr double centredTie = 0.25;

/// Metres past a deck's edge an object may stand and still be on it.
constexpr double standSlack = 0.5;

/// How closely a linear object must run with a deck to stand on it, as a cosine.
const double standAligned = std::cos(25 * std::numbers::pi / 180);

int64_t floorCell(double v, double cell) {
    return static_cast<int64_t>(std::floor(v / cell));
}

/// A point's weights on a triangle's first two corners (the third takes the rest); none for a flat triangle.
std::optional<std::array<double, 2>> barycentric(const std::array<double, 3>& a,
                                                 const std::array<double, 3>& b,
                                                 const std::array<double, 3>& c,
                                                 const Point& p) {
    const double det = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
    if (det == 0 || std::isnan(det)) return std::nullopt;
    return std::array<double, 2>{((b[1] - c[1]) * (p[0] - c[0]) + (c[0] - b[0]) * (p[1] - c[1])) / det,
                                 ((c[1] - a[1]) * (p[0] - c[0]) + (a[0] - c[0]) * (p[1] - c[1])) / det};
}

/// The decks under a point, each at its nearest segment, by deck.
std::vector<Hit> hitsAt(const std::vector<const DeckSurface*>& decks, const SurfaceIndex& index, const Point& p) {
    const auto list = index.cells.find(cellKey(floorCell(p[0], index.cell), floorCell(p[1], index.cell)));
    if (list == index.cells.end()) return {};
    const double scale = metresPerUnit(p[1]);
    std::map<std::size_t, Hit> best;
    for (const auto& [k, i] : list->second) {
        const DeckSurface& deck = *decks[k];
        const auto& a = deck.points[i - 1];
        const auto& b = deck.points[i];
        const double dx = b[0] - a[0];
        const double dy = b[1] - a[1];
        const double length2 = dx * dx + dy * dy;
        const double t = std::max(
            0.0, std::min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (length2 != 0 ? length2 : 1)));
        const double distance = std::hypot(a[0] + dx * t - p[0], a[1] + dy * t - p[1]) * scale;
        const auto found = best.find(k);
        if (distance < deck.width / 2 + 0.5 && distance < (found != best.end() ? found->second.distance : inf)) {
            const double z = topZ(deck, i, p).value_or(deck.z[i - 1] + (deck.z[i] - deck.z[i - 1]) * t);
            best[k] = {.deck = k, .distance = distance, .z = z, .segment = i, .t = t};
        }
    }
    std::vector<Hit> hits;
    hits.reserve(best.size());
    for (const auto& [k, hit] : best) hits.push_back(hit);
    return hits;
}

const Hit& nearest(const std::vector<Hit>& hits) {
    const Hit* best = &hits[0];
    for (const auto& hit : hits) {
        if (hit.distance < best->distance) best = &hit;
    }
    return *best;
}

/// The hits whose deck runs the way of the step (dx, dy), or across it.
std::vector<Hit> runningWith(
    const std::vector<Hit>& hits, const std::vector<const DeckSurface*>& decks, double dx, double dy, bool across) {
    const double length = std::hypot(dx, dy);
    if (hits.size() < 2 || length == 0 || std::isnan(length)) return hits;
    std::vector<double> off;
    off.reserve(hits.size());
    for (const auto& hit : hits) {
        const auto& a = decks[hit.deck]->points[hit.segment - 1];
        const auto& b = decks[hit.deck]->points[hit.segment];
        const double segment = std::hypot(b[0] - a[0], b[1] - a[1]);
        const double cos = std::min(
            1.0, std::abs((dx * (b[0] - a[0]) + dy * (b[1] - a[1])) / (length * (segment != 0 ? segment : 1))));
        const double angle = std::acos(cos) * 180 / std::numbers::pi;
        off.push_back(across ? 90 - angle : angle);
    }
    const double best = *std::min_element(off.begin(), off.end());
    std::vector<Hit> out;
    for (std::size_t i = 0; i < hits.size(); i++) {
        if (off[i] <= best + aligned) out.push_back(hits[i]);
    }
    return out;
}

bool alignedWith(const std::array<double, 2>& along, const Point& a, const Point& b) {
    const double segment = std::hypot(b[0] - a[0], b[1] - a[1]);
    return std::abs(along[0] * (b[0] - a[0]) + along[1] * (b[1] - a[1])) >=
           standAligned * std::hypot(along[0], along[1]) * (segment != 0 ? segment : 1);
}

} // namespace

double atHit(const std::optional<std::vector<double>>& values, const Hit& hit) {
    if (!values) return 0;
    const auto& v = *values;
    return v[hit.segment - 1] + (v[hit.segment] - v[hit.segment - 1]) * hit.t;
}

std::optional<double> topZ(const DeckSurface& deck, std::size_t i, const Point& p) {
    if (!deck.tops) return std::nullopt;
    // The nearest centreline segment is not always the drawn one over a point at a bend or a skewed end.
    for (const std::size_t j : {i, i - 1, i + 1}) {
        if (j < 1 || j - 1 >= deck.tops->size()) continue;
        const Top& q = (*deck.tops)[j - 1];
        for (const auto& [a, b, c] : {std::array{q[0], q[1], q[2]}, std::array{q[0], q[2], q[3]}}) {
            const auto w = barycentric(a, b, c, p);
            if (w && (*w)[0] >= -1e-6 && (*w)[1] >= -1e-6 && (*w)[0] + (*w)[1] <= 1 + 1e-6) {
                return (*w)[0] * a[2] + (*w)[1] * b[2] + (1 - (*w)[0] - (*w)[1]) * c[2];
            }
        }
    }
    return std::nullopt;
}

SurfaceIndex surfaceIndex(const std::vector<const DeckSurface*>& decks) {
    const double y0 = !decks.empty() && !decks[0]->points.empty() ? decks[0]->points[0][1] : 0.5;
    SurfaceIndex index{.cell = indexCell / metresPerUnit(y0), .cells = {}};
    const double cell = index.cell;
    for (std::size_t k = 0; k < decks.size(); k++) {
        const DeckSurface& deck = *decks[k];
        if (deck.points.size() < 2) continue;
        const double pad = (deck.width / 2 + 0.5) / metresPerUnit(deck.points[0][1]);
        for (std::size_t i = 1; i < deck.points.size(); i++) {
            const auto& a = deck.points[i - 1];
            const auto& b = deck.points[i];
            for (auto x = floorCell(std::min(a[0], b[0]) - pad, cell); x <= floorCell(std::max(a[0], b[0]) + pad, cell);
                 x++) {
                for (auto y = floorCell(std::min(a[1], b[1]) - pad, cell);
                     y <= floorCell(std::max(a[1], b[1]) + pad, cell);
                     y++) {
                    index.cells[cellKey(x, y)].push_back({k, i});
                }
            }
        }
    }
    return index;
}

OwnDeck onOwnDeck(const std::vector<std::vector<Point>>& lines,
                  const std::vector<std::vector<Point>>& rings,
                  const std::vector<const DeckSurface*>& decks,
                  const SurfaceIndex& index,
                  OwnDeckOptions options) {
    std::vector<const std::vector<Point>*> all;
    for (const auto& line : lines) all.push_back(&line);
    for (const auto& ring : rings) all.push_back(&ring);

    std::vector<std::vector<std::vector<Hit>>> hits;
    hits.reserve(all.size());
    for (const auto* line : all) {
        auto& under = hits.emplace_back(line->size());
        if (decks.empty()) continue;
        for (std::size_t i = 0; i < line->size(); i++) under[i] = hitsAt(decks, index, (*line)[i]);
    }

    const auto result = [&](std::vector<std::vector<std::optional<Hit>>> laid) {
        OwnDeck out;
        for (std::size_t l = 0; l < laid.size(); l++) {
            std::vector<std::optional<double>> z;
            z.reserve(laid[l].size());
            for (const auto& hit : laid[l]) z.push_back(hit ? std::optional(hit->z) : std::nullopt);
            const bool line = l < lines.size();
            (line ? out.lines : out.rings).push_back(std::move(z));
            (line ? out.under.lines : out.under.rings).push_back(std::move(laid[l]));
        }
        return out;
    };

    const bool single = std::all_of(hits.begin(), hits.end(), [](const auto& line) {
        return std::all_of(line.begin(), line.end(), [](const auto& h) { return h.size() < 2; });
    });
    if (single) {
        std::vector<std::vector<std::optional<Hit>>> laid;
        for (const auto& line : hits) {
            auto& out = laid.emplace_back();
            for (const auto& h : line) out.push_back(h.empty() ? std::nullopt : std::optional(h[0]));
        }
        return result(std::move(laid));
    }

    // Kept in first-voted order, so the earliest of two equal tallies wins.
    std::vector<std::pair<std::size_t, double>> votes;
    for (std::size_t l = 0; l < all.size(); l++) {
        const auto& line = *all[l];
        for (std::size_t i = 1; i < line.size(); i++) {
            std::vector<Hit> both;
            for (const auto& h : hits[l][i]) {
                if (std::any_of(
                        hits[l][i - 1].begin(), hits[l][i - 1].end(), [&](const Hit& g) { return g.deck == h.deck; }))
                    both.push_back(h);
            }
            if (both.empty()) continue;
            const double dx = line[i][0] - line[i - 1][0];
            const double dy = line[i][1] - line[i - 1][1];
            const std::size_t deck = nearest(runningWith(both, decks, dx, dy, options.across)).deck;
            const auto vote = std::find_if(votes.begin(), votes.end(), [&](const auto& v) { return v.first == deck; });
            if (vote != votes.end())
                vote->second += std::hypot(dx, dy);
            else
                votes.emplace_back(deck, std::hypot(dx, dy));
        }
    }
    std::optional<std::size_t> owner;
    if (!votes.empty()) {
        const auto* best = &votes[0];
        for (const auto& vote : votes) {
            if (vote.second > best->second) best = &vote;
        }
        owner = best->first;
    }

    std::vector<std::vector<std::optional<Hit>>> laidAll;
    laidAll.reserve(all.size());
    for (std::size_t l = 0; l < all.size(); l++) {
        const auto& line = *all[l];
        const std::size_t n = line.size();
        // A ring's corners have no heading of their own; a line's points keep to the decks running their way.
        std::vector<std::vector<Hit>> candidates;
        if (l >= lines.size()) {
            candidates = hits[l];
        } else {
            candidates.reserve(n);
            for (std::size_t i = 0; i < n; i++) {
                const auto& a = line[i > 0 ? i - 1 : 0];
                const auto& b = line[std::min(n - 1, i + 1)];
                candidates.push_back(runningWith(hits[l][i], decks, b[0] - a[0], b[1] - a[1], options.across));
            }
        }
        std::vector<std::optional<Hit>> laid(n);
        const auto lay = [&](std::size_t i, std::optional<double> last) -> std::optional<double> {
            std::vector<Hit> here = candidates[i];
            if (here.empty()) return last;
            if (options.centred) {
                const double closest = nearest(here).distance;
                std::erase_if(here, [&](const Hit& h) { return !(h.distance <= closest + centredTie); });
            }
            const auto own = std::find_if(here.begin(), here.end(), [&](const Hit& h) { return h.deck == owner; });
            if (own != here.end()) {
                laid[i] = *own;
            } else if (!last) {
                laid[i] = nearest(here);
            } else {
                const Hit* best = &here[0];
                for (const auto& h : here) {
                    if (std::abs(h.z - *last) < std::abs(best->z - *last)) best = &h;
                }
                laid[i] = *best;
            }
            return laid[i]->z;
        };
        const auto owned = [&](const std::vector<Hit>& here) {
            return std::any_of(here.begin(), here.end(), [&](const Hit& h) { return h.deck == owner; });
        };
        const auto first = std::find_if(candidates.begin(), candidates.end(), owned);
        const std::size_t start = first == candidates.end() ? 0 : static_cast<std::size_t>(first - candidates.begin());
        std::optional<double> last;
        for (std::size_t i = start; i < n; i++) last = lay(i, last);
        last = start < n && laid[start] ? std::optional(laid[start]->z) : std::nullopt;
        for (std::size_t i = start; i-- > 0;) last = lay(i, last);
        laidAll.push_back(std::move(laid));
    }
    return result(std::move(laidAll));
}

IndexedStand indexStand(const Stand& stand) {
    const auto& edges = stand.chain.edges;
    IndexedStand indexed{.chain = &stand.chain, .surface = &stand.surface, .index = std::nullopt, .reach = inf};
    if (stand.chain.points.size() > 1 && std::isfinite(edges[0]) && std::isfinite(edges[1])) {
        indexed.index = segmentIndex(stand.chain.points);
        indexed.reach = std::max(edges[0], edges[1]) + standSlack;
    }
    return indexed;
}

std::optional<StandHit> standing(std::span<const IndexedStand> decks,
                                 const Point& p,
                                 std::optional<std::array<double, 2>> along) {
    std::optional<StandHit> best;
    double bestDistance = inf;
    for (const auto& deck : decks) {
        const Chain& chain = *deck.chain;
        const DeckSurface& surface = *deck.surface;
        if (surface.bounds && !holds(*surface.bounds, p)) continue;
        std::optional<std::vector<std::size_t>> segments;
        if (deck.index) segments = nearSegments(*deck.index, p, deck.reach);
        const Beside near = beside(chain.points, p, segments ? &*segments : nullptr);
        if (!near.alongside || near.distance > sideAt(chain, near.left ? 0 : 1, near.segment - 1, near.t) + standSlack)
            continue;
        if (best && near.distance >= bestDistance) continue;
        if (along && !alignedWith(*along, chain.points[near.segment - 1], chain.points[near.segment])) continue;
        const auto at = [&](const std::vector<double>& v) {
            return v[near.segment - 1] + (v[near.segment] - v[near.segment - 1]) * near.t;
        };
        const double z = at(surface.z);
        best = StandHit{.z = z,
                        .height = z - at(surface.ground ? *surface.ground : surface.z),
                        .lift = surface.lift ? at(*surface.lift) : z};
        bestDistance = near.distance;
    }
    return best;
}

bool runsWith(std::span<const UnderWay> ways, const Point& p, std::array<double, 2> along, double reach) {
    return std::any_of(ways.begin(), ways.end(), [&](const UnderWay& w) {
        if (!holds(w.bounds, p)) return false;
        const Beside near = beside(w.points, p);
        if (near.distance > w.half + reach) return false;
        return alignedWith(along, w.points[near.segment - 1], w.points[near.segment]);
    });
}

bool underWay(std::span<const UnderWay> ways, const Point& p, std::optional<std::array<double, 2>> along) {
    if (along) return runsWith(ways, p, *along, underSlack);
    return std::any_of(ways.begin(), ways.end(), [&](const UnderWay& w) {
        if (!holds(w.bounds, p)) return false;
        const double distance = beside(w.points, p).distance;
        return distance > w.half && distance <= w.half + underSlack;
    });
}

} // namespace decks
} // namespace mln
