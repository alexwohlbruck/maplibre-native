#pragma once

#include <mln/map/shading_options.hpp>

#include <optional>
#include <string>

namespace mln {
namespace shading {

/// ShadingOptions from a JSON object of the web fork's `ShadingOptions` fields, each optional; `facades` holds
/// FacadeOptions' fields and `visibilityPitchRamp` is [from, to]. Nullopt when the text is not a JSON object.
std::optional<ShadingOptions> shadingFromJSON(const std::string& json);

} // namespace shading
} // namespace mln
