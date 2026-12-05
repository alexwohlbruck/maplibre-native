// clang-format off

// This file is generated. Do not edit.

#pragma once

#include <mln/style/layer.hpp>
#include <mln/style/filter.hpp>
#include <mln/style/property_value.hpp>
#include <mln/util/color.hpp>

namespace mln {
namespace style {

class TransitionOptions;

class FillExtrusionLayer final : public Layer {
public:
    FillExtrusionLayer(const std::string& layerID, const std::string& sourceID);
    ~FillExtrusionLayer() override;

    // Layout properties

    static PropertyValue<FillExtrusionGroundType> getDefaultFillExtrusionGround();
    const PropertyValue<FillExtrusionGroundType>& getFillExtrusionGround() const;
    void setFillExtrusionGround(const PropertyValue<FillExtrusionGroundType>&);

    static PropertyValue<float> getDefaultFillExtrusionRoundedCornerDistance();
    const PropertyValue<float>& getFillExtrusionRoundedCornerDistance() const;
    void setFillExtrusionRoundedCornerDistance(const PropertyValue<float>&);

    // Paint properties

    static PropertyValue<float> getDefaultFillExtrusionBase();
    const PropertyValue<float>& getFillExtrusionBase() const;
    void setFillExtrusionBase(const PropertyValue<float>&);
    void setFillExtrusionBaseTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionBaseTransition() const;

    static PropertyValue<bool> getDefaultFillExtrusionCastShadows();
    const PropertyValue<bool>& getFillExtrusionCastShadows() const;
    void setFillExtrusionCastShadows(const PropertyValue<bool>&);
    void setFillExtrusionCastShadowsTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionCastShadowsTransition() const;

    static PropertyValue<Color> getDefaultFillExtrusionColor();
    const PropertyValue<Color>& getFillExtrusionColor() const;
    void setFillExtrusionColor(const PropertyValue<Color>&);
    void setFillExtrusionColorTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionColorTransition() const;

    static PropertyValue<float> getDefaultFillExtrusionFacadeSeed();
    const PropertyValue<float>& getFillExtrusionFacadeSeed() const;
    void setFillExtrusionFacadeSeed(const PropertyValue<float>&);
    void setFillExtrusionFacadeSeedTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionFacadeSeedTransition() const;

    static PropertyValue<float> getDefaultFillExtrusionFacadeStyle();
    const PropertyValue<float>& getFillExtrusionFacadeStyle() const;
    void setFillExtrusionFacadeStyle(const PropertyValue<float>&);
    void setFillExtrusionFacadeStyleTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionFacadeStyleTransition() const;

    static PropertyValue<float> getDefaultFillExtrusionHeight();
    const PropertyValue<float>& getFillExtrusionHeight() const;
    void setFillExtrusionHeight(const PropertyValue<float>&);
    void setFillExtrusionHeightTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionHeightTransition() const;

    static PropertyValue<float> getDefaultFillExtrusionOpacity();
    const PropertyValue<float>& getFillExtrusionOpacity() const;
    void setFillExtrusionOpacity(const PropertyValue<float>&);
    void setFillExtrusionOpacityTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionOpacityTransition() const;

    static PropertyValue<expression::Image> getDefaultFillExtrusionPattern();
    const PropertyValue<expression::Image>& getFillExtrusionPattern() const;
    void setFillExtrusionPattern(const PropertyValue<expression::Image>&);
    void setFillExtrusionPatternTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionPatternTransition() const;

    static PropertyValue<Color> getDefaultFillExtrusionRoofColor();
    const PropertyValue<Color>& getFillExtrusionRoofColor() const;
    void setFillExtrusionRoofColor(const PropertyValue<Color>&);
    void setFillExtrusionRoofColorTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionRoofColorTransition() const;

    static PropertyValue<std::array<float, 2>> getDefaultFillExtrusionTranslate();
    const PropertyValue<std::array<float, 2>>& getFillExtrusionTranslate() const;
    void setFillExtrusionTranslate(const PropertyValue<std::array<float, 2>>&);
    void setFillExtrusionTranslateTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionTranslateTransition() const;

    static PropertyValue<TranslateAnchorType> getDefaultFillExtrusionTranslateAnchor();
    const PropertyValue<TranslateAnchorType>& getFillExtrusionTranslateAnchor() const;
    void setFillExtrusionTranslateAnchor(const PropertyValue<TranslateAnchorType>&);
    void setFillExtrusionTranslateAnchorTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionTranslateAnchorTransition() const;

    static PropertyValue<bool> getDefaultFillExtrusionVerticalGradient();
    const PropertyValue<bool>& getFillExtrusionVerticalGradient() const;
    void setFillExtrusionVerticalGradient(const PropertyValue<bool>&);
    void setFillExtrusionVerticalGradientTransition(const TransitionOptions&);
    TransitionOptions getFillExtrusionVerticalGradientTransition() const;

    // Private implementation

    class Impl;
    const Impl& impl() const;

    Mutable<Impl> mutableImpl() const;
    FillExtrusionLayer(Immutable<Impl>);
    std::unique_ptr<Layer> cloneRef(const std::string& id) const final;

protected:
    // Dynamic properties
    std::optional<conversion::Error> setPropertyInternal(const std::string& name, const conversion::Convertible& value) final;

    StyleProperty getProperty(const std::string& name) const final;
    Value serialize() const final;

    Mutable<Layer::Impl> mutableBaseImpl() const final;
};

} // namespace style
} // namespace mln

// clang-format on
