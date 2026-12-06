#include <mln/renderer/buckets/deck_bucket.hpp>

#include <mln/decks/mesh_file.hpp>
#include <mln/style/expression/expression.hpp>
#include <mln/style/filter.hpp>
#include <mln/util/string.hpp>

#include <unordered_map>

namespace mln {

namespace {

std::string idOf(const Value& value) {
    return value.match([](const std::string& s) { return s; },
                       [](uint64_t n) { return util::toString(n); },
                       [](int64_t n) { return util::toString(n); },
                       [](double n) { return util::toString(n); },
                       [](const auto&) { return std::string(); });
}

/// Ids of the listed decks whose `mesh` is not a baked mesh file. A deck listed twice takes its last listing.
std::vector<std::string> missingDecks(const GeometryTileLayer& layer,
                                      const style::Filter& filter,
                                      const BucketParameters& parameters) {
    std::vector<std::string> order;
    std::unordered_map<std::string, bool> baked;
    const auto zoom = static_cast<float>(parameters.tileID.overscaledZ);
    for (std::size_t i = 0; i < layer.featureCount(); i++) {
        const auto feature = layer.getFeature(i);
        if (!filter(style::expression::EvaluationContext(zoom, feature.get())
                        .withCanonicalTileID(&parameters.tileID.canonical)
                        .withGlobalState(parameters.globalState.get()))) {
            continue;
        }
        const auto id = feature->getValue("id");
        const std::string deck = id ? idOf(*id) : std::string();
        if (deck.empty()) continue;
        const auto mesh = feature->getValue("mesh");
        const bool hasMesh = mesh && mesh->is<std::string>() && decks::isMeshFile(mesh->get<std::string>());
        if (baked.insert_or_assign(deck, hasMesh).second) order.push_back(deck);
    }
    std::erase_if(order, [&](const std::string& deck) { return baked.at(deck); });
    return order;
}

} // namespace

std::shared_ptr<DeckBucket> DeckBucket::create(const GeometryTileData& data,
                                               const GeometryTileLayer* decksLayer,
                                               const style::Filter& filter,
                                               const BucketParameters& parameters) {
    std::shared_ptr<DeckBucket> bucket(new DeckBucket());
    bucket->pieces = decks::readTilePieces(data.getRawData());
    if (decksLayer) bucket->missing = missingDecks(*decksLayer, filter, parameters);
    return bucket->hasData() ? bucket : nullptr;
}

} // namespace mln
