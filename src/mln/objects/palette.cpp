#include <mln/objects/palette.hpp>

#include <mln/objects/models.hpp>

#include <cmath>
#include <unordered_map>

namespace mln {
namespace objects {

namespace {

using Palette = std::unordered_map<std::string_view, RGB>;

const Palette& lightPalette() {
    static const Palette palette{
        {"bark", {0.56f, 0.45f, 0.36f}},
        {"palm-bark", {0.62f, 0.58f, 0.52f}},
        {"metal", {0.3f, 0.36f, 0.33f}},
        {"wood", {0.62f, 0.47f, 0.31f}},
        {"paint", {0.22f, 0.47f, 0.36f}},
        {"interior", {0.16f, 0.18f, 0.17f}},
        {"bench", {0.88f, 0.8f, 0.68f}},
        {"bin", {0.35f, 0.37f, 0.4f}},
        {"recycling", {0.22f, 0.36f, 0.56f}},
        {"spray", {0.92f, 0.96f, 1}},
        {"stone", {0.8f, 0.78f, 0.74f}},
        {"water", {0.55f, 0.72f, 0.82f}},
        {"lamp", {1, 0.95f, 0.82f}},
        {"panel", {0.95f, 0.94f, 0.91f}},
        {"thatch", {0.74f, 0.64f, 0.48f}},
        {"net", {0.45f, 0.48f, 0.48f}},
        {"tape", {0.97f, 0.97f, 0.95f}},
        {"rim", {0.88f, 0.42f, 0.18f}},
        {"frame", {0.97f, 0.97f, 0.96f}},
        {"goalpost", {0.96f, 0.8f, 0.22f}},
        {"pennant", {0.8f, 0.3f, 0.26f}},
        {"wire", {0.38f, 0.39f, 0.41f}},
        {"mesh", {0.72f, 0.74f, 0.74f}},
        {"pv", {0.26f, 0.34f, 0.5f}},
        {"lattice", {0.66f, 0.68f, 0.7f}},
        {"housing", {0.2f, 0.21f, 0.21f}},
        {"steel", {0.36f, 0.38f, 0.4f}},
        {"reflector", {0.96f, 0.8f, 0.22f}},
        {"lens-red", {0.9f, 0.24f, 0.2f}},
        {"lens-amber", {0.98f, 0.7f, 0.2f}},
        {"lens-green", {0.24f, 0.78f, 0.52f}},
        {"sign", {0.97f, 0.97f, 0.95f}},
    };
    return palette;
}

const Palette& darkPalette() {
    static const Palette palette{
        {"bark", {0.17f, 0.14f, 0.12f}},
        {"palm-bark", {0.2f, 0.19f, 0.17f}},
        {"metal", {0.2f, 0.23f, 0.26f}},
        {"wood", {0.24f, 0.18f, 0.13f}},
        {"paint", {0.12f, 0.23f, 0.17f}},
        {"interior", {0.06f, 0.07f, 0.07f}},
        {"bench", {0.36f, 0.32f, 0.27f}},
        {"bin", {0.16f, 0.17f, 0.19f}},
        {"recycling", {0.1f, 0.16f, 0.26f}},
        {"spray", {0.7f, 0.78f, 0.84f}},
        {"stone", {0.3f, 0.3f, 0.29f}},
        {"water", {0.13f, 0.2f, 0.26f}},
        {"lamp", {1, 0.86f, 0.58f}},
        {"panel", {0.42f, 0.42f, 0.4f}},
        {"thatch", {0.25f, 0.21f, 0.16f}},
        {"net", {0.2f, 0.22f, 0.22f}},
        {"tape", {0.6f, 0.6f, 0.58f}},
        {"rim", {0.55f, 0.27f, 0.12f}},
        {"frame", {0.62f, 0.62f, 0.6f}},
        {"goalpost", {0.6f, 0.5f, 0.16f}},
        {"pennant", {0.55f, 0.22f, 0.19f}},
        {"wire", {0.3f, 0.31f, 0.33f}},
        {"mesh", {0.3f, 0.31f, 0.32f}},
        {"pv", {0.22f, 0.29f, 0.45f}},
        {"lattice", {0.32f, 0.34f, 0.36f}},
        {"housing", {0.1f, 0.11f, 0.11f}},
        {"steel", {0.22f, 0.23f, 0.25f}},
        {"reflector", {0.6f, 0.5f, 0.16f}},
        {"lens-red", {0.86f, 0.22f, 0.18f}},
        {"lens-amber", {0.92f, 0.64f, 0.18f}},
        {"lens-green", {0.2f, 0.7f, 0.46f}},
        {"sign", {0.62f, 0.62f, 0.6f}},
    };
    return palette;
}

using Rgb = std::array<double, 3>;
struct Key {
    double day;
    std::vector<Rgb> colors;
    double leaf;
};

constexpr Rgb dormant{0.62, 0.5, 0.38};

const std::vector<std::pair<std::string, std::vector<Key>>>& seasonKeys() {
    static const std::vector<std::pair<std::string, std::vector<Key>>> keys{
        {"foliage",
         {
             {80, {{0.74, 0.84, 0.42}, {0.7, 0.8, 0.44}}, 0},
             {100, {{0.8, 0.92, 0.45}, {0.72, 0.9, 0.5}}, 0.45},
             {125, {{0.74, 0.9, 0.44}, {0.64, 0.86, 0.5}}, 1},
             {165, {{0.62, 0.81, 0.47}, {0.52, 0.75, 0.5}}, 1},
             {230, {{0.58, 0.76, 0.44}, {0.5, 0.7, 0.46}}, 1},
             {268,
              {{0.54, 0.73, 0.44}, {0.68, 0.79, 0.4}, {0.78, 0.78, 0.36}, {0.8, 0.66, 0.3}, {0.72, 0.44, 0.26},
               {0.62, 0.6, 0.42}},
              1},
             {298,
              {{0.5, 0.68, 0.38}, {0.98, 0.84, 0.3}, {0.97, 0.66, 0.2}, {0.92, 0.45, 0.17}, {0.8, 0.21, 0.15},
               {0.66, 0.53, 0.4}},
              1},
             {315,
              {{0.62, 0.7, 0.36}, {0.95, 0.78, 0.3}, {0.92, 0.58, 0.22}, {0.86, 0.4, 0.18}, {0.7, 0.2, 0.16},
               {0.62, 0.5, 0.38}},
              1},
             {330,
              {{0.72, 0.68, 0.36}, {0.88, 0.7, 0.32}, {0.84, 0.52, 0.24}, {0.76, 0.38, 0.2}, {0.6, 0.24, 0.18},
               {0.58, 0.47, 0.36}},
              0.75},
             {345,
              {{0.66, 0.56, 0.36}, {0.74, 0.58, 0.32}, {0.7, 0.5, 0.3}, {0.64, 0.4, 0.26}, {0.56, 0.32, 0.24},
               {0.56, 0.46, 0.36}},
              0.35},
             {356, {dormant}, 0},
         }},
        {"blossom",
         {
             {78, {{0.98, 0.74, 0.84}, {0.99, 0.9, 0.93}}, 0},
             {88, {{0.98, 0.74, 0.84}, {0.99, 0.9, 0.93}}, 0.8},
             {104, {{0.98, 0.76, 0.86}, {0.99, 0.9, 0.93}}, 1},
             {116, {{0.84, 0.86, 0.6}, {0.9, 0.84, 0.78}}, 1},
             {132, {{0.66, 0.86, 0.47}, {0.58, 0.82, 0.5}}, 1},
             {170, {{0.58, 0.78, 0.46}, {0.5, 0.73, 0.48}}, 1},
             {268, {{0.62, 0.76, 0.42}, {0.56, 0.7, 0.42}}, 1},
             {295,
              {{0.6, 0.66, 0.34}, {0.95, 0.74, 0.3}, {0.93, 0.56, 0.24}, {0.88, 0.42, 0.2}, {0.76, 0.24, 0.2},
               {0.62, 0.48, 0.36}},
              1},
             {318,
              {{0.72, 0.6, 0.32}, {0.88, 0.62, 0.28}, {0.86, 0.48, 0.24}, {0.8, 0.38, 0.22}, {0.68, 0.26, 0.2},
               {0.58, 0.46, 0.34}},
              0.75},
             {335, {{0.74, 0.52, 0.3}, {0.62, 0.34, 0.24}, {0.56, 0.45, 0.34}}, 0.3},
             {348, {{0.7, 0.45, 0.3}, {0.6, 0.36, 0.26}}, 0},
         }},
        {"needles",
         {
             {15, {{0.4, 0.56, 0.42}, {0.35, 0.5, 0.43}}, 1},
             {130, {{0.54, 0.75, 0.47}, {0.47, 0.69, 0.49}}, 1},
             {190, {{0.5, 0.7, 0.46}, {0.43, 0.64, 0.48}}, 1},
             {290, {{0.47, 0.65, 0.45}, {0.41, 0.6, 0.46}}, 1},
             {345, {{0.41, 0.57, 0.42}, {0.36, 0.51, 0.43}}, 1},
         }},
        {"frond", {{0, {{0.66, 0.83, 0.5}, {0.55, 0.77, 0.52}}, 1}}},
        {"shrub",
         {
             {15, {{0.52, 0.6, 0.42}, {0.6, 0.52, 0.42}}, 1},
             {115, {{0.7, 0.88, 0.46}, {0.62, 0.84, 0.5}}, 1},
             {190, {{0.62, 0.8, 0.48}, {0.54, 0.75, 0.5}}, 1},
             {262, {{0.62, 0.76, 0.44}, {0.62, 0.62, 0.38}}, 1},
             {293, {{0.6, 0.68, 0.4}, {0.8, 0.62, 0.3}, {0.78, 0.42, 0.26}, {0.62, 0.5, 0.38}}, 1},
             {335, {{0.54, 0.6, 0.42}, {0.6, 0.52, 0.42}}, 1},
         }},
        {"bloom",
         {
             {60, {dormant}, 0},
             {80, {{0.99, 0.86, 0.34}, {0.99, 0.94, 0.7}}, 0.5},
             {110, {{0.96, 0.46, 0.58}, {0.99, 0.86, 0.34}}, 1},
             {180, {{0.9, 0.52, 0.68}, {0.96, 0.82, 0.36}}, 1},
             {245, {{0.84, 0.4, 0.62}, {0.95, 0.7, 0.3}}, 1},
             {283, {{0.94, 0.62, 0.22}, {0.64, 0.22, 0.3}}, 1},
             {318, {{0.7, 0.45, 0.3}, {0.6, 0.36, 0.26}}, 0.4},
             {340, {dormant}, 0},
         }},
        {"twigs", {{0, {{0.66, 0.6, 0.58}, {0.6, 0.55, 0.54}}, 0.45}}},
    };
    return keys;
}

/// With seasons off, the year a role holds instead of high summer: cherries all in pink blossom.
const std::vector<Key>* held(std::string_view role) {
    static const std::vector<Key> blossom{{0, {{0.98, 0.72, 0.84}, {0.96, 0.64, 0.78}}, 1}};
    return role == "blossom" ? &blossom : nullptr;
}

Rgb lerpRgb(const Rgb& x, const Rgb& y, double t) {
    return {x[0] + (y[0] - x[0]) * t, x[1] + (y[1] - x[1]) * t, x[2] + (y[2] - x[2]) * t};
}

std::vector<Rgb> spread(const std::vector<Rgb>& colors) {
    std::vector<Rgb> out;
    for (int s = 0; s < rampStops; s++) {
        const double at = (static_cast<double>(s) / (rampStops - 1)) * (static_cast<double>(colors.size()) - 1);
        const int k = std::min(static_cast<int>(std::floor(at)), static_cast<int>(colors.size()) - 2);
        out.push_back(k < 0 ? colors[0] : lerpRgb(colors[k], colors[k + 1], at - k));
    }
    return out;
}

Rgb night(const Rgb& c) {
    const Rgb deep{std::pow(c[0], 2.2) * 0.48, std::pow(c[1], 2.2) * 0.48, std::pow(c[2], 2.2) * 0.48};
    const double grey = (deep[0] + deep[1] + deep[2]) / 3;
    return {deep[0] * 0.8 + grey * 0.2, deep[1] * 0.8 + grey * 0.2, deep[2] * 0.8 + grey * 0.2};
}

double jsMod(double a, double b) {
    return std::fmod(a, b);
}

void sample(const std::vector<Key>& keys, double day, std::vector<Rgb>& colors, double& leaf) {
    int next = -1;
    for (std::size_t i = 0; i < keys.size(); i++) {
        if (keys[i].day > day) {
            next = static_cast<int>(i);
            break;
        }
    }
    const Key& b = keys[next == -1 ? 0 : next];
    const Key& a = keys[next <= 0 ? keys.size() - 1 : next - 1];
    double span = jsMod(b.day - a.day + 365, 365);
    if (span == 0) span = 365;
    const double t = jsMod(day - a.day + 365, 365) / span;
    const auto from = spread(a.colors), to = spread(b.colors);
    colors.clear();
    for (int s = 0; s < rampStops; s++) colors.push_back(lerpRgb(from[s], to[s], t));
    leaf = a.leaf + (b.leaf - a.leaf) * t;
}

SeasonRamps makeRamps(ObjectFlavor flavor, bool seasonal) {
    SeasonRamps ramps;
    for (const auto& [role, roleKeys] : seasonKeys()) {
        const auto* keys = &roleKeys;
        std::optional<double> hold;
        if (!seasonal) {
            if (const auto* h = held(role)) {
                keys = h;
            } else {
                hold = midsummer * 365;
            }
        }
        const std::size_t first = ramps.texels.size();
        ramps.texels.resize(first + static_cast<std::size_t>(rampStops * rampSteps * 4));
        std::vector<Rgb> colors;
        double leaf = 0;
        for (int i = 0; i < rampSteps; i++) {
            sample(*keys, hold.value_or((static_cast<double>(i) / rampSteps) * 365), colors, leaf);
            for (int s = 0; s < rampStops; s++) {
                const Rgb c = flavor == ObjectFlavor::Dark ? night(colors[s]) : colors[s];
                const std::size_t at = first + static_cast<std::size_t>((s * rampSteps + i) * 4);
                ramps.texels[at] = static_cast<float>(c[0]);
                ramps.texels[at + 1] = static_cast<float>(c[1]);
                ramps.texels[at + 2] = static_cast<float>(c[2]);
                ramps.texels[at + 3] = static_cast<float>(leaf);
            }
        }
        ramps.roles.push_back(role);
    }
    return ramps;
}

} // namespace

std::optional<RGB> paletteColor(ObjectFlavor flavor, std::string_view role) {
    const auto& palette = flavor == ObjectFlavor::Dark ? darkPalette() : lightPalette();
    const auto it = palette.find(role);
    if (it == palette.end()) return std::nullopt;
    return it->second;
}

int SeasonRamps::rowOf(std::string_view role) const {
    for (std::size_t i = 0; i < roles.size(); i++) {
        if (roles[i] == role) return static_cast<int>(i) * rampStops;
    }
    return -1;
}

std::pair<RGB, float> SeasonRamps::at(std::string_view role, double year, double tint) const {
    const int row = rowOf(role);
    if (row < 0) return {{0, 0, 0}, 1};
    const double at = std::fmod(std::fmod(year, 1.0) + 1, 1.0) * rampSteps;
    const int i = static_cast<int>(std::floor(at)) % rampSteps;
    const int j = (i + 1) % rampSteps;
    const double t = at - std::floor(at);
    const double x = tint * (rampStops - 1);
    const int k = std::min(static_cast<int>(std::floor(x)), rampStops - 2);
    const double f = x - k;
    const auto texel = [&](int stop, int step, int c) {
        return static_cast<double>(texels[static_cast<std::size_t>(((row + stop) * rampSteps + step) * 4 + c)]);
    };
    const auto value = [&](int c) {
        const auto step = [&](int n) {
            return texel(k, n, c) + (texel(k + 1, n, c) - texel(k, n, c)) * f;
        };
        return step(i) + (step(j) - step(i)) * t;
    };
    return {{static_cast<float>(value(0)), static_cast<float>(value(1)), static_cast<float>(value(2))},
            static_cast<float>(value(3))};
}

const SeasonRamps& seasonRamps(ObjectFlavor flavor, bool seasonal) {
    static const std::array<SeasonRamps, 4> all{makeRamps(ObjectFlavor::Light, false),
                                                makeRamps(ObjectFlavor::Dark, false),
                                                makeRamps(ObjectFlavor::Light, true),
                                                makeRamps(ObjectFlavor::Dark, true)};
    return all[(seasonal ? 2 : 0) + (flavor == ObjectFlavor::Dark ? 1 : 0)];
}

double yearAt(int day, double latitude) {
    constexpr double evergreenLatitude = 27;
    if (std::abs(latitude) < evergreenLatitude) return midsummer;
    return std::fmod(day / 365.0 + (latitude < 0 ? 0.5 : 0), 1.0);
}

double phaseOf(double tint, double shade) {
    const double x = tint * 7.13 + shade * 13.7;
    return x - std::floor(x);
}

double plantYear(double year, double phase) {
    return year + (phase - 0.5) * 2 * phaseSpread;
}

const Deciduous* deciduousOf(std::string_view model) {
    static const auto table = [] {
        std::unordered_map<std::string, Deciduous> out;
        const auto add = [&](const std::string& tree, const std::string& role) {
            const Deciduous entry{tree + "-bare", role};
            out.emplace(tree, entry);
            out.emplace(tree + "-crown", entry);
        };
        for (const auto* tree : {"tree-broadleaf-a", "tree-broadleaf-b", "tree-broadleaf-c", "tree-broadleaf-d"}) {
            add(tree, "foliage");
        }
        for (const auto* tree : {"tree-blossom-a", "tree-blossom-b"}) add(tree, "blossom");
        return out;
    }();
    const auto it = table.find(std::string(model));
    return it == table.end() ? nullptr : &it->second;
}

} // namespace objects
} // namespace mln
