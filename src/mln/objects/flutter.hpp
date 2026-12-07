#pragma once

#include <optional>

namespace mln {
namespace objects {

/// The web's flag flutter (`object-layer.ts`): once the map settles after a move, a fluttering object in view waves
/// for a few seconds and then holds still, so the map goes idle again.
class Flutter {
public:
    static constexpr double seconds = 3.0;
    static constexpr double fadeInSeconds = 0.6;
    static constexpr double fadeOutSeconds = 1.0;
    /// The pitch, in degrees, below which nothing flutters (the web's `GOLF_FLAG_MIN_PITCH`).
    static constexpr double minPitch = 30;
    /// A whole number of the shader's `sin(6t)` periods, so wrapping the clock never jumps.
    static constexpr double clockWrap = 1200 * 3.14159265358979323846;

    /// The camera moved: stop, and flutter again at the next settle.
    void moved() {
        armed = true;
        until.reset();
    }
    /// Reduced Motion or a still image: stop, without arming.
    void stop() { until.reset(); }
    /// Whether a still frame now would start a flutter.
    bool armedToStart() const { return armed; }
    /// The map is still with a fluttering object in view: flutter once per settle.
    void settle(double now) {
        if (!armed) return;
        armed = false;
        until = now + seconds;
    }
    /// Whether frames are still needed at `now`.
    bool running(double now) const { return until && now < *until; }
    /// The wave's strength at `now`: eased in as it starts and out before it stops, 0 when not running.
    float gain(double now) const;

private:
    bool armed = true;
    std::optional<double> until;
};

} // namespace objects
} // namespace mln
