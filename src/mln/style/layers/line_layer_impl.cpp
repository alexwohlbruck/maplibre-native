#include <mln/style/layers/line_layer_impl.hpp>
#include <mln/style/expression/is_constant.hpp>

#include <array>
#include <string_view>

namespace mln {
namespace style {

bool LineLayer::Impl::hasLayoutDifference(const Layer::Impl& other) const {
    assert(other.getTypeInfo() == getTypeInfo());
    const auto& impl = static_cast<const style::LineLayer::Impl&>(other);
    const bool variableOffsetChanged = (variableOffset() || impl.variableOffset()) &&
                                       paint.get<LineOffset>().value != impl.paint.get<LineOffset>().value;
    // A line whose hidden parts are drawn is cut finer, with heights, so turning them on or off lays it out again
    const auto drawsOccluded = [](const LineLayer::Impl& layer) {
        const auto& value = layer.paint.get<LineOcclusionOpacity>().value;
        return !value.isUndefined() && !(value.isConstant() && value.asConstant() == 0);
    };
    return filter != impl.filter || visibility != impl.visibility || layout != impl.layout ||
           paint.hasDataDrivenPropertyDifference(impl.paint) || variableOffsetChanged ||
           drawsOccluded(*this) != drawsOccluded(impl);
}

const PropertyExpression<float>* LineLayer::Impl::variableOffset() const {
    const auto& offset = paint.get<LineOffset>().value;
    if (!offset.isExpression()) {
        return nullptr;
    }
    const auto& expression = offset.asExpression();
    static constexpr std::array<std::string_view, 1> lineProgress{"line-progress"};
    return expression::isGlobalPropertyConstant(expression.getExpression(), lineProgress) ? nullptr : &expression;
}

bool LineLayer::Impl::isElevated() const {
    const auto& profile = layout.get<LineElevationProfile>();
    return profile.isExpression() || (profile.isConstant() && !profile.asConstant().empty());
}

} // namespace style
} // namespace mln
