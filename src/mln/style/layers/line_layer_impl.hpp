#pragma once

#include <mln/style/layer_impl.hpp>
#include <mln/style/layers/line_layer.hpp>
#include <mln/style/layers/line_layer_properties.hpp>

namespace mln {
namespace style {

class LineLayer::Impl : public Layer::Impl {
public:
    using Layer::Impl::Impl;

    bool hasLayoutDifference(const Layer::Impl&) const override;
    void stringifyLayout(rapidjson::Writer<rapidjson::StringBuffer>&) const override;

    expression::Dependency getDependencies() const noexcept override {
        return layout.getDependencies() | paint.getDependencies();
    }

    expression::Dependency getLayoutDependencies() const noexcept override {
        return layout.getDependencies() | Layer::Impl::getLayoutDependencies();
    }

    void collectLayoutGlobalStateRefs(std::set<std::string>& refs) const override {
        layout.collectGlobalStateRefs(refs);
        Layer::Impl::collectLayoutGlobalStateRefs(refs);
    }

    /// The `line-offset` expression when it reads `line-progress`, so the offset has to be evaluated per vertex.
    const PropertyExpression<float>* variableOffset() const;

    /// Whether `line-elevation-profile` can raise the line off the terrain, which then draws it in 3D.
    bool isElevated() const;

    LineLayoutProperties::Unevaluated layout;
    LinePaintProperties::Transitionable paint;

    DECLARE_LAYER_TYPE_INFO;
};

} // namespace style
} // namespace mln
