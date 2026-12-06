#include <mln/decks/deck_palette.hpp>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <cmath>
#include <vector>

namespace mln {

DeckPalette DeckPalette::light() {
    return {{{{0.47f, 0.492f, 0.53f},
              {0.88f, 0.88f, 0.9f},
              {0.96f, 0.96f, 0.97f},
              {0.78f, 0.77f, 0.75f},
              {0.924f, 0.911333f, 0.886f},
              {0.994f, 0.991333f, 0.986f},
              {0.994f, 0.991333f, 0.986f},
              {0.9244f, 0.877173f, 0.7956f},
              {0.924f, 0.911333f, 0.886f},
              {0.924f, 0.911333f, 0.886f},
              {0.5f, 0.5f, 0.5f},
              {0.98f, 0.97f, 0.96f},
              {0.95f, 0.84f, 0.17f},
              {0.45f, 0.71f, 0.58f},
              {0.8f, 0.49f, 0.44f},
              {0.486275f, 0.627451f, 0.415686f},
              {0.258824f, 0.388235f, 0.188235f},
              {0.611765f, 0.639216f, 0.686275f},
              {0.419608f, 0.447059f, 0.501961f}}}};
}

std::array<float, 3>* DeckPalette::find(std::string_view material) {
    const auto it = std::ranges::find(deckMaterials, material);
    return it == deckMaterials.end() ? nullptr : &colors[it - deckMaterials.begin()];
}

namespace decks {

std::array<float, 3> hsl(std::string_view text) {
    std::vector<double> numbers;
    const std::string copy(text);
    for (const char* at = copy.c_str(); *at;) {
        if ((*at >= '0' && *at <= '9') || *at == '-' || *at == '.') {
            char* end = nullptr;
            const double value = std::strtod(at, &end);
            if (end != at) {
                numbers.push_back(value);
                at = end;
                continue;
            }
        }
        at++;
    }
    numbers.resize(3, 0);
    const double h = numbers[0], sat = numbers[1] / 100, light = numbers[2] / 100;
    const auto k = [&](double n) {
        return std::fmod(n + h / 30, 12);
    };
    const double a = sat * std::min(light, 1 - light);
    std::array<float, 3> rgb{};
    std::ranges::transform(std::array{0.0, 8.0, 4.0}, rgb.begin(), [&](double n) {
        return static_cast<float>(light - a * std::max(-1.0, std::min({k(n) - 3, 9 - k(n), 1.0})));
    });
    return rgb;
}

std::optional<DeckPalette> parsePalette(const JSValue& value) {
    if (!value.IsObject()) return std::nullopt;
    auto palette = DeckPalette::light();
    for (const auto& member : value.GetObject()) {
        auto* color = palette.find({member.name.GetString(), member.name.GetStringLength()});
        if (!color) continue;
        const auto& v = member.value;
        if (v.IsString()) {
            *color = hsl({v.GetString(), v.GetStringLength()});
        } else if (v.IsArray() && v.Size() == 3 && v[0].IsNumber() && v[1].IsNumber() && v[2].IsNumber()) {
            *color = {v[0].GetFloat(), v[1].GetFloat(), v[2].GetFloat()};
        }
    }
    return palette;
}

} // namespace decks
} // namespace mln
