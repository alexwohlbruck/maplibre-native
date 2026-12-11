#include <mln/style/sky.hpp>

#include <mln/renderer/property_evaluator.hpp>

namespace mln {
namespace style {

Sky::Evaluated Sky::evaluate(float zoom) const {
    const PropertyEvaluationParameters parameters(zoom);
    return {.skyColor = skyColor.evaluate(PropertyEvaluator<Color>(parameters, *Color::parse("#88C6FC"))),
            .horizonColor = horizonColor.evaluate(PropertyEvaluator<Color>(parameters, Color::white())),
            .fogColor = fogColor.evaluate(PropertyEvaluator<Color>(parameters, Color::white())),
            .skyHorizonBlend = skyHorizonBlend.evaluate(PropertyEvaluator<float>(parameters, 0.8f))};
}

} // namespace style
} // namespace mln
