#pragma once

#include <mln/map/decks.hpp>
#include <mln/style/layer.hpp>

#include <map>
#include <memory>

namespace mln {
namespace style {

/// The `parchment-decks` layer: bridges drawn as the 3D decks Barrelman bakes into a detail source's tiles (field 20 of
/// tiles requested with `decks=1`). Its source-layer lists the decks. It draws only with terrain on; `Map::setDecks`
/// adds and removes it and mutes the flat bridges while it covers them.
class DeckLayer final : public Layer {
public:
    DeckLayer(const std::string& layerID, const std::string& sourceID);
    ~DeckLayer() override;

    /// Off, the layer still decides whether its decks cover the flat bridges, but draws nothing.
    bool isDrawn() const;
    void setDrawn(bool);

    /// Below 1 the decks draw see-through and write no depth.
    float getOpacity() const;
    void setOpacity(float);

    /// Whether the map draws lane-level roads, which the decks' street-zoom paint matches.
    bool getHDRoads() const;
    void setHDRoads(bool);

    const DeckPalette& getPalette() const;
    void setPalette(const DeckPalette&);

    using Routes = std::shared_ptr<const std::map<std::string, DeckRoute>>;
    /// The routes laid over the decks, by id.
    const Routes& getRoutes() const;
    void setRoutes(Routes);

    /// The basemap source whose road labels are raised onto the decks.
    const std::string& getLabelSourceID() const;
    void setLabelSourceID(const std::string&);

    /// Metres of the measured routes already travelled, drawn in the travelled colours; negative for none.
    double getTravelled() const;
    void setTravelled(double);

    StyleProperty getProperty(const std::string&) const final;

    class Impl;
    const Impl& impl() const;
    Mutable<Impl> mutableImpl() const;
    explicit DeckLayer(Immutable<Impl>);
    std::unique_ptr<Layer> cloneRef(const std::string& id) const final;

protected:
    std::optional<conversion::Error> setPropertyInternal(const std::string& name,
                                                         const conversion::Convertible& value) final;
    Mutable<Layer::Impl> mutableBaseImpl() const final;

private:
    void change(const std::function<void(Impl&)>&);
};

} // namespace style
} // namespace mln
