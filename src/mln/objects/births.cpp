#include <mln/objects/births.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace objects {

namespace {
/// Gathers a plant may be missing from, as while its tile is swapped for a finer one, and still be standing
constexpr uint64_t graceGathers = 2;
/// Gathers between sweeps of the plants long gone
constexpr uint64_t sweepEvery = 16;
} // namespace

double grownAfter(double t) {
    return 1 - std::pow(1 - std::clamp(t / growSeconds, 0.0, 1.0), 3);
}

double leftAfter(double t) {
    return 1 - std::pow(std::clamp(t / growSeconds, 0.0, 1.0), 2);
}

void Births::begin(double now_) {
    gather++;
    now = now_;
    if (gather % sweepEvery == 0) std::erase_if(book, [&](const auto& entry) { return gone(entry.second); });
}

Births::Birth Births::of(int64_t key, const std::function<double()>& fresh) {
    if (const auto it = book.find(key); it != book.end() && !gone(it->second)) {
        auto& known = it->second;
        known.gather = gather;
        known.seen = now;
        if (known.died) {
            const double left = leftAfter(now - *known.died);
            known.died.reset();
            known.born = left > 1e-3 ? now - (1 - std::cbrt(1 - left)) * growSeconds : fresh();
            return {known.born, true};
        }
        return {known.born, false};
    }
    const double born = fresh();
    book[key] = {.born = born, .gather = gather, .seen = now, .died = std::nullopt};
    return {born, true};
}

void Births::leave(int64_t key, double now_) {
    if (const auto it = book.find(key); it != book.end() && !it->second.died) it->second.died = now_;
}

void Births::clear() {
    book.clear();
}

bool Births::gone(const Entry& entry) const {
    return gather - entry.gather > graceGathers + 1 && now - entry.seen > graceSeconds;
}

} // namespace objects
} // namespace mln
