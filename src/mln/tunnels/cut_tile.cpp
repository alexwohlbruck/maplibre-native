#include <mln/tunnels/cut_tile.hpp>

#include <mln/tile/geometry_tile_data.hpp>

namespace mln {
namespace tunnels {

namespace {

std::vector<PropertyMap> propertiesOf(const GeometryTileLayer& layer) {
    std::vector<PropertyMap> out;
    out.reserve(layer.featureCount());
    for (std::size_t i = 0; i < layer.featureCount(); i++) out.push_back(layer.getFeature(i)->getProperties());
    return out;
}

} // namespace

std::vector<PropertyMap> layerProperties(const GeometryTileData& data, const std::string& name) {
    const auto layer = data.getLayer(name);
    return layer ? propertiesOf(*layer) : std::vector<PropertyMap>{};
}

std::vector<ServedCut> readCuts(const GeometryTileLayer& layer) {
    std::vector<ServedCut> cuts;
    for (const auto& props : propertiesOf(layer)) {
        if (auto cut = parseCut(props)) cuts.push_back(std::move(*cut));
    }
    return cuts;
}

} // namespace tunnels
} // namespace mln
