#include <mln/layermanager/landmark_layer_factory.hpp>

#include <mln/renderer/layers/render_landmark_layer.hpp>
#include <mln/style/layers/landmark_layer.hpp>
#include <mln/style/layers/landmark_layer_impl.hpp>

namespace mln {

const style::LayerTypeInfo* LandmarkLayerFactory::getTypeInfo() const noexcept {
    return style::LandmarkLayer::Impl::staticTypeInfo();
}

std::unique_ptr<style::Layer> LandmarkLayerFactory::createLayer(const std::string& id,
                                                              const style::conversion::Convertible& value) noexcept {
    const auto source = getSource(value);
    return std::unique_ptr<style::Layer>(source ? new (std::nothrow) style::LandmarkLayer(id, *source) : nullptr);
}

std::unique_ptr<RenderLayer> LandmarkLayerFactory::createRenderLayer(Immutable<style::Layer::Impl> impl) noexcept {
    assert(impl->getTypeInfo() == getTypeInfo());
    return std::unique_ptr<RenderLayer>(new (std::nothrow)
                                            RenderLandmarkLayer(staticImmutableCast<style::LandmarkLayer::Impl>(impl)));
}

} // namespace mln
