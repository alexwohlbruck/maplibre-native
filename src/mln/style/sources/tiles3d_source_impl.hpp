#pragma once

#include <mln/style/source_impl.hpp>
#include <mln/style/sources/tiles3d_source.hpp>

namespace mln {
namespace style {

class Tiles3DSource::Impl final : public Source::Impl {
public:
    Impl(std::string id, std::string url);
    Impl(const Impl&) = default;

    std::optional<std::string> getAttribution() const final { return std::nullopt; }

    const std::string url;
};

} // namespace style
} // namespace mln
