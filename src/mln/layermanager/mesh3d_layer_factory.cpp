#include <mln/layermanager/mesh3d_layer_factory.hpp>

#include <mln/renderer/layers/render_mesh3d_layer.hpp>
#include <mln/style/layers/mesh3d_layer.hpp>
#include <mln/style/layers/mesh3d_layer_impl.hpp>

namespace mln {

const style::LayerTypeInfo* Mesh3DLayerFactory::getTypeInfo() const noexcept {
    return style::Mesh3DLayer::Impl::staticTypeInfo();
}

std::unique_ptr<style::Layer> Mesh3DLayerFactory::createLayer(const std::string& id,
                                                              const style::conversion::Convertible& value) noexcept {
    const auto source = getSource(value);
    return std::unique_ptr<style::Layer>(source ? new (std::nothrow) style::Mesh3DLayer(id, *source) : nullptr);
}

std::unique_ptr<RenderLayer> Mesh3DLayerFactory::createRenderLayer(Immutable<style::Layer::Impl> impl) noexcept {
    assert(impl->getTypeInfo() == getTypeInfo());
    return std::unique_ptr<RenderLayer>(new (std::nothrow)
                                            RenderMesh3DLayer(staticImmutableCast<style::Mesh3DLayer::Impl>(impl)));
}

} // namespace mln
