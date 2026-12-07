#include <mln/layermanager/object_layer_factory.hpp>

#include <mln/renderer/layers/render_object_layer.hpp>
#include <mln/style/layers/object_layer.hpp>
#include <mln/style/layers/object_layer_impl.hpp>

namespace mln {

const style::LayerTypeInfo* ObjectLayerFactory::getTypeInfo() const noexcept {
    return style::ObjectLayer::Impl::staticTypeInfo();
}

std::unique_ptr<style::Layer> ObjectLayerFactory::createLayer(const std::string& id,
                                                              const style::conversion::Convertible& value) noexcept {
    const auto source = getSource(value);
    return std::unique_ptr<style::Layer>(source ? new (std::nothrow) style::ObjectLayer(id, *source) : nullptr);
}

std::unique_ptr<RenderLayer> ObjectLayerFactory::createRenderLayer(Immutable<style::Layer::Impl> impl) noexcept {
    assert(impl->getTypeInfo() == getTypeInfo());
    return std::unique_ptr<RenderLayer>(new (std::nothrow)
                                            RenderObjectLayer(staticImmutableCast<style::ObjectLayer::Impl>(impl)));
}

} // namespace mln
