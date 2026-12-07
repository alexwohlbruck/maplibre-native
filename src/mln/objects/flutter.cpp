#include <mln/objects/flutter.hpp>

#include <algorithm>

namespace mln {
namespace objects {

float Flutter::gain(double now) const {
    if (!running(now)) return 0;
    const double rise = (now - (*until - seconds)) / fadeInSeconds;
    const double fall = (*until - now) / fadeOutSeconds;
    const double t = std::clamp(std::min(rise, fall), 0.0, 1.0);
    return static_cast<float>(t * t * (3 - 2 * t));
}

} // namespace objects
} // namespace mln
