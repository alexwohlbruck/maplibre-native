#include <mln/landmarks/landmarks.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>

namespace mln {
namespace landmarks {

namespace {

constexpr double contactCells = 48;
constexpr double contactCellMin = 2;
constexpr std::size_t maxContacts = 256;
constexpr double contactBand = 1;
constexpr double followMargin = 1.25;
constexpr std::size_t minContacts = 8;
constexpr double floorShare = 0.3;
constexpr double level = 0.05;
constexpr double groundQuantile = 0.8;
constexpr double buried = 0.05;
constexpr double noFloor = 1e6;

/// The items in the band `width` wide at the bottom of a set by value, past its buried share; sorted.
template <typename T>
std::vector<T> bottom(std::vector<T> items, double width, const std::function<double(const T&)>& value) {
    std::ranges::stable_sort(items, [&](const T& a, const T& b) { return value(a) < value(b); });
    const auto from = static_cast<std::size_t>(std::floor(static_cast<double>(items.size()) * buried));
    std::size_t to = from;
    while (to < items.size() && value(items[to]) - value(items[from]) <= width) to++;
    return {items.begin() + std::min(from, items.size()), items.begin() + to};
}

/// The most of a set of heights that stand within `width` of each other.
std::size_t onLevel(std::vector<double> heights, double width) {
    std::ranges::sort(heights);
    std::size_t most = 0;
    for (std::size_t i = 0, j = 0; i < heights.size(); i++) {
        while (heights[i] - heights[j] > width) j++;
        most = std::max(most, i - j + 1);
    }
    return most;
}

double median(std::vector<double> values) {
    std::ranges::sort(values);
    const std::size_t mid = values.size() / 2;
    return values.size() % 2 ? values[mid] : (values[mid - 1] + values[mid]) / 2;
}

} // namespace

std::vector<Contact> groundContacts(const std::vector<objects::GlbPrimitive>& primitives, const Footprint& f) {
    const double size = std::max({contactCellMin, (f.maxX - f.minX) / contactCells, (f.maxZ - f.minZ) / contactCells});
    const double cols = std::floor((f.maxX - f.minX) / size) + 1;
    std::map<double, Contact> lowest;
    for (const auto& p : primitives) {
        if (p.node >= 0) continue;
        const auto& a = p.position;
        for (std::size_t i = 0; i + 2 < a.size(); i += 3) {
            const double key = std::floor((a[i + 2] - f.minZ) / size) * cols + std::floor((a[i] - f.minX) / size);
            const auto it = lowest.find(key);
            if (it == lowest.end() || a[i + 1] < it->second[1]) lowest[key] = {a[i], a[i + 1], a[i + 2]};
        }
    }
    std::vector<Contact> all;
    all.reserve(lowest.size());
    for (const auto& [key, contact] : lowest) all.push_back(contact);
    if (all.size() <= maxContacts) return all;
    const double step = static_cast<double>(all.size()) / maxContacts;
    std::vector<Contact> out;
    out.reserve(maxContacts);
    for (std::size_t i = 0; i < maxContacts; i++) out.push_back(all[static_cast<std::size_t>(std::floor(i * step))]);
    return out;
}

ModelGround modelGround(const std::vector<Contact>& contacts, const std::vector<double>& raw, double scale) {
    struct OnTerrain {
        double y, at;
    };
    std::vector<double> flat;
    std::vector<OnTerrain> terrain;
    double lowest = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < contacts.size(); i++) {
        if (i >= raw.size() || !std::isfinite(raw[i])) continue;
        const double y = contacts[i][1];
        flat.push_back(y);
        terrain.push_back({y, y - raw[i] / scale});
        lowest = std::min(lowest, raw[i] / scale);
    }
    const double band = contactBand / scale;
    const auto onFlat = bottom<double>(flat, band, [](const double& y) { return y; });
    const auto onTerrain = bottom<OnTerrain>(terrain, band, [](const OnTerrain& c) { return c.at; });
    if (onTerrain.size() < minContacts || static_cast<double>(onTerrain.size()) < onFlat.size() * followMargin) {
        return {};
    }
    const auto quantile = std::min(onTerrain.size() - 1,
                                   static_cast<std::size_t>(std::floor(onTerrain.size() * groundQuantile)));
    const double offset = onTerrain[quantile].at;
    const double origin = lowest + offset;
    std::vector<double> ys;
    ys.reserve(onTerrain.size());
    for (const auto& c : onTerrain) ys.push_back(c.y);
    const bool isFloor = static_cast<double>(onLevel(ys, level / scale)) >= onTerrain.size() * floorShare;
    if (isFloor && std::abs(origin) > band) return {};
    return {.follows = true, .offset = offset};
}

Grounded groundModel(const std::vector<double>& heights,
                     double exaggeration,
                     const ModelGround& model,
                     double scale,
                     double sink,
                     const std::vector<double>& raw,
                     const std::vector<double>& under) {
    const bool loaded = std::ranges::any_of(heights, [](double h) { return h != 0; });
    double lowest = std::numeric_limits<double>::infinity();
    bool stands = false;
    for (const double h : under) {
        if (h == 0) continue;
        stands = true;
        lowest = std::min(lowest, h);
    }
    if (!stands) {
        for (const double h : heights) {
            if (!loaded || h != 0) lowest = std::min(lowest, h);
        }
    }
    double offset = 0;
    if (model.follows && loaded) {
        std::vector<double> shifts;
        for (std::size_t i = 0; i < heights.size(); i++) {
            const double h = heights[i];
            if (h == 0) continue;
            const double built = i < raw.size() && std::isfinite(raw[i]) ? raw[i] : h / exaggeration;
            shifts.push_back((h - lowest - built) / scale - model.offset);
        }
        offset = median(std::move(shifts));
    }
    std::vector<float> ground;
    ground.reserve(heights.size());
    for (const double h : heights) {
        const double drawn = loaded && h == 0 ? lowest : h;
        ground.push_back(static_cast<float>((drawn - lowest + sink) / scale - offset));
    }
    return {lowest, offset, std::move(ground)};
}

double groundSink(const ModelGround& model, bool terrain) {
    return terrain && !model.follows ? groundSinkMetres : 0;
}

ElevationGround elevationGround(double elevation, double scale, bool terrain) {
    return {std::max(-elevation, 0.0) / scale, terrain ? -noFloor : -elevation};
}

} // namespace landmarks
} // namespace mln
