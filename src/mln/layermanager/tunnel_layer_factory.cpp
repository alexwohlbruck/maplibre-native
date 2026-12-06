#include <mln/layermanager/tunnel_layer_factory.hpp>

#include <mln/renderer/layers/render_tunnel_layer.hpp>
#include <mln/style/layers/tunnel_layer_impl.hpp>

namespace mln {

const style::LayerTypeInfo* TunnelLayerFactory::getTypeInfo() const noexcept {
    return style::TunnelLayerImpl::staticTypeInfo();
}

std::unique_ptr<style::Layer> TunnelLayerFactory::createLayer(const std::string& id,
                                                              const style::conversion::Convertible& value) noexcept {
    const auto source = getSource(value);
    if (!source) {
        return nullptr;
    }
    return std::make_unique<style::TunnelLayer>(id, *source);
}

std::unique_ptr<RenderLayer> TunnelLayerFactory::createRenderLayer(Immutable<style::Layer::Impl> impl) noexcept {
    assert(impl->getTypeInfo() == getTypeInfo());
    return std::make_unique<RenderTunnelLayer>(staticImmutableCast<style::TunnelLayerImpl>(impl));
}

} // namespace mln
