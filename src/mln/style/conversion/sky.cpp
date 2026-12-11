#include <mln/style/conversion/sky.hpp>
#include <mln/style/conversion/constant.hpp>
#include <mln/style/conversion/property_value.hpp>
#include <mln/style/conversion_impl.hpp>

namespace mln {
namespace style {
namespace conversion {

std::optional<Sky> Converter<Sky>::operator()(const Convertible& value, Error& error) const {
    if (!isObject(value)) {
        error.message = "sky must be an object";
        return std::nullopt;
    }
    Sky sky;
    const auto read = [&](const char* name, auto& property) {
        using Value = std::remove_reference_t<decltype(property)>;
        if (const auto member = objectMember(value, name)) {
            if (auto converted = convert<Value>(*member, error, false, false)) {
                property = std::move(*converted);
                return true;
            }
            return false;
        }
        return true;
    };
    if (!read("sky-color", sky.skyColor) || !read("horizon-color", sky.horizonColor) ||
        !read("fog-color", sky.fogColor) ||
        !read("sky-horizon-blend", sky.skyHorizonBlend)) {
        return std::nullopt;
    }
    return sky;
}

} // namespace conversion
} // namespace style
} // namespace mln
