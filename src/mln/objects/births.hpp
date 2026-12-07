#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <unordered_map>

namespace mln {
namespace objects {

/// Seconds a plant takes to grow in once it is placed, and to shrink away once it is gone (the web's `births.ts`).
inline constexpr double growSeconds = 0.45;
/// Seconds a plant still in view lingers before it leaves, in case a tile swap brings it straight back.
inline constexpr double graceSeconds = 1.5;
/// Seconds the growth ripples out over, from the middle of the view to its edge.
inline constexpr double growRippleSeconds = 0.25;
/// Cells per mercator unit a plant's place is keyed by.
inline constexpr double keyCells = 67108864; // 2^26

/// How far grown a plant is, 0-1, `t` seconds after its birth; mirrored by `growth` in the shader.
double grownAfter(double t);
/// How much of a plant is left, 0-1, `t` seconds after it started to leave; mirrored by `growth` in the shader.
double leftAfter(double t);

/// When each plant of one source first appeared, by where it stands, so one already standing keeps its entrance
/// from gather to gather and one that comes back after leaving the view grows in again.
class Births {
public:
    struct Birth {
        double born;
        bool isNew;
    };

    /// Start a gather at `now`, in seconds
    void begin(double now);
    /// When the plant at `key` was born: its own birth if it stood there lately, otherwise `fresh()`, and whether it
    /// is new. One caught leaving grows back from as much of it as is left.
    Birth of(int64_t key, const std::function<double()>& fresh);
    /// The plant at `key` started to leave at `now`
    void leave(int64_t key, double now);
    /// Forget every plant, as when the zoom leaves the source's range and takes them all away
    void clear();

private:
    struct Entry {
        double born;
        uint64_t gather;
        double seen;
        std::optional<double> died;
    };
    bool gone(const Entry&) const;

    std::unordered_map<int64_t, Entry> book;
    uint64_t gather = 0;
    double now = 0;
};

} // namespace objects
} // namespace mln
