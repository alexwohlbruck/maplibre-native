#include <mln/shading/shading_json.hpp>
#include <mln/util/rapidjson.hpp>

#include <type_traits>

namespace mln {
namespace shading {

namespace {

template <typename Field>
void read(const JSValue& spec, const char* name, Field& field) {
    if (!spec.HasMember(name)) return;
    const auto& value = spec[name];
    if constexpr (std::is_same_v<Field, bool>) {
        if (value.IsBool()) field = value.GetBool();
    } else if constexpr (std::is_arithmetic_v<Field>) {
        if (value.IsNumber()) field = static_cast<Field>(value.GetDouble());
    } else {
        if (!value.IsArray()) return;
        for (rapidjson::SizeType i = 0; i < value.Size() && i < field.size(); i++) {
            if (value[i].IsNumber()) field[i] = static_cast<std::decay_t<decltype(field[i])>>(value[i].GetDouble());
        }
    }
}

} // namespace

std::optional<ShadingOptions> shadingFromJSON(const std::string& json) {
    JSDocument spec;
    spec.Parse<0>(json.c_str());
    if (spec.HasParseError() || !spec.IsObject()) return std::nullopt;
    ShadingOptions o;
    read(spec, "enabled", o.enabled);
    read(spec, "minZoom", o.minZoom);
    read(spec, "maxZoom", o.maxZoom);
    read(spec, "strength", o.strength);
    read(spec, "band", o.band);
    read(spec, "edge", o.edge);
    read(spec, "edgeWidth", o.edgeWidth);
    read(spec, "sunShadows", o.sunShadows);
    read(spec, "groundOcclusion", o.groundOcclusion);
    read(spec, "visibility", o.visibility);
    if (spec.HasMember("visibilityPitchRamp")) read(spec, "visibilityPitchRamp", o.visibilityPitchRamp.emplace());
    read(spec, "opacity", o.opacity);
    read(spec, "sunCeiling", o.sunCeiling);
    read(spec, "heightScale", o.heightScale);
    read(spec, "shadowAlpha", o.shadowAlpha);
    read(spec, "shadowOffset", o.shadowOffset);
    read(spec, "shadowColor", o.shadowColor);
    read(spec, "sunTint", o.sunTint);
    read(spec, "skyTint", o.skyTint);
    read(spec, "wallRise", o.wallRise);
    read(spec, "roofLift", o.roofLift);
    read(spec, "fadeZoom", o.fadeZoom);
    read(spec, "topDownOpacity", o.topDownOpacity);
    read(spec, "topDownPitch", o.topDownPitch);
    read(spec, "aoRadiusMin", o.aoRadiusMin);
    read(spec, "aoRadiusMax", o.aoRadiusMax);
    read(spec, "aoIntensity", o.aoIntensity);
    read(spec, "shadowMapSize", o.shadowMapSize);
    read(spec, "lightIntensity", o.lightIntensity);
    read(spec, "spillColor", o.spillColor);
    read(spec, "lightBlur", o.lightBlur);
    read(spec, "lightHeight", o.lightHeight);
    if (spec.HasMember("facades") && spec["facades"].IsObject()) {
        const auto& f = spec["facades"];
        auto& facades = o.facades.emplace();
        read(f, "glass", facades.glass);
        read(f, "glassMix", facades.glassMix);
        read(f, "night", facades.night);
        read(f, "windowLight", facades.windowLight);
        read(f, "windowGlow", facades.windowGlow);
        read(f, "litScale", facades.litScale);
    }
    return o;
}

} // namespace shading
} // namespace mln
