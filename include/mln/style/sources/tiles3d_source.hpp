#pragma once

#include <mln/style/source.hpp>

namespace mln {
namespace style {

/// A `3d-tiles` source: a 3D Tiles tileset (Google's Photorealistic 3D Tiles through the app's proxy), drawn by a
/// `mesh-3d` layer. The layer loads and draws the tiles; the source carries the root tileset's URL.
// NOTE: Any derived class must invalidate `weakFactory` in the destructor
class Tiles3DSource final : public Source {
public:
    Tiles3DSource(std::string id, std::string url);
    ~Tiles3DSource() override;

    const std::string& getURL() const;

    class Impl;
    const Impl& impl() const;

    void loadDescription(FileSource&) final;
    bool supportsLayerType(const mln::style::LayerTypeInfo*) const override;

    mapbox::base::WeakPtr<Source> makeWeakPtr() override { return weakFactory.makeWeakPtr(); }

protected:
    Mutable<Source::Impl> createMutable() const noexcept final;

private:
    mapbox::base::WeakPtrFactory<Source> weakFactory{this};
    // Do not add members here, see `WeakPtrFactory`
};

template <>
inline bool Source::is<Tiles3DSource>() const {
    return getType() == SourceType::Tiles3D;
}

} // namespace style
} // namespace mln
