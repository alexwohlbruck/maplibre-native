#include <mln/style/layer.hpp>
#include <mln/style/sources/tiles3d_source.hpp>
#include <mln/style/sources/tiles3d_source_impl.hpp>

namespace mln {
namespace style {

Tiles3DSource::Impl::Impl(std::string id_, std::string url_)
    : Source::Impl(SourceType::Tiles3D, std::move(id_)),
      url(std::move(url_)) {}

Tiles3DSource::Tiles3DSource(std::string id, std::string url)
    : Source(makeMutable<Impl>(std::move(id), std::move(url))) {}

Tiles3DSource::~Tiles3DSource() {
    weakFactory.invalidateWeakPtrs();
}

const Tiles3DSource::Impl& Tiles3DSource::impl() const {
    return static_cast<const Impl&>(*baseImpl);
}

const std::string& Tiles3DSource::getURL() const {
    return impl().url;
}

void Tiles3DSource::loadDescription(FileSource&) {
    loaded = true;
}

bool Tiles3DSource::supportsLayerType(const mln::style::LayerTypeInfo* info) const {
    return std::string_view(info->type) == "mesh-3d";
}

Mutable<Source::Impl> Tiles3DSource::createMutable() const noexcept {
    return staticMutableCast<Source::Impl>(makeMutable<Impl>(impl()));
}

} // namespace style
} // namespace mln
