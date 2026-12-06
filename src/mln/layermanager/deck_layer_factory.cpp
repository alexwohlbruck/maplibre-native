#include <mln/layermanager/deck_layer_factory.hpp>

#include <mln/renderer/layers/render_deck_layer.hpp>
#include <mln/style/layers/deck_layer.hpp>
#include <mln/style/layers/deck_layer_impl.hpp>

namespace mln {

const style::LayerTypeInfo* DeckLayerFactory::getTypeInfo() const noexcept {
    return style::DeckLayer::Impl::staticTypeInfo();
}

std::unique_ptr<style::Layer> DeckLayerFactory::createLayer(const std::string& id,
                                                            const style::conversion::Convertible& value) noexcept {
    const auto source = getSource(value);
    return std::unique_ptr<style::Layer>(source ? new (std::nothrow) style::DeckLayer(id, *source) : nullptr);
}

std::unique_ptr<RenderLayer> DeckLayerFactory::createRenderLayer(Immutable<style::Layer::Impl> impl) noexcept {
    assert(impl->getTypeInfo() == getTypeInfo());
    return std::unique_ptr<RenderLayer>(new (std::nothrow)
                                            RenderDeckLayer(staticImmutableCast<style::DeckLayer::Impl>(impl)));
}

} // namespace mln
