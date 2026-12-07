#include <mln/style/image.hpp>
#include <mln/style/image_impl.hpp>
#include <mln/style/layer.hpp>
#include <mln/style/light.hpp>
#include <mln/style/terrain.hpp>
#include <mln/style/projection.hpp>
#include <mln/style/source.hpp>
#include <mln/style/style.hpp>
#include <mln/style/style_impl.hpp>
#include <mln/style/conversion/json.hpp>
#include <mln/style/conversion/layer.hpp>
#include <mln/style/conversion/source.hpp>
#include <mln/style/rapidjson_conversion.hpp>
#include <mln/util/exception.hpp>
#include <mln/util/instrumentation.hpp>

#include <limits>

namespace mln {
namespace style {

namespace {

unexpected<std::string> failure(std::string message) {
    return unexpected<std::string>(std::move(message));
}

std::string toString(const JSValue& value) {
    return value.IsString() ? std::string{value.GetString(), value.GetStringLength()} : std::string{};
}

std::optional<std::string> parseObject(JSDocument& document, const std::string& json, const char* what) {
    document.Parse<0>(json.c_str());
    if (document.HasParseError()) return formatJSONParseError(document);
    if (!document.IsObject()) return std::string(what) + " must be an object";
    return std::nullopt;
}

constexpr const char* layerPropertyKeys[] = {"minzoom", "maxzoom", "filter", "metadata", "layout", "paint"};
constexpr const char* fixedLayerKeys[] = {"id", "type", "source", "source-layer"};

std::string fixedLayerKey(const Layer& layer, const char* key) {
    const std::string name = key;
    if (name == "id") return layer.getID();
    if (name == "type") return layer.getTypeInfo()->type;
    if (name == "source") return layer.getSourceID();
    return layer.getSourceLayer();
}

std::optional<conversion::Error> applyLayerProperty(Layer& layer, const std::string& key, const JSValue& value) {
    using namespace conversion;
    if (value.IsNull() && (key == "minzoom" || key == "maxzoom")) {
        const float unbounded = std::numeric_limits<float>::infinity();
        key == "minzoom" ? layer.setMinZoom(-unbounded) : layer.setMaxZoom(unbounded);
        return std::nullopt;
    }
    if (key != "layout" && key != "paint") return layer.setProperty(key, Convertible(&value));
    if (!value.IsObject()) return Error{"layer '" + layer.getID() + "': " + key + " must be an object"};
    const auto scope = key == "layout" ? Layer::PropertyScope::Layout : Layer::PropertyScope::Paint;
    return eachMember(Convertible(&value),
                      [&](const std::string& k, const Convertible& v) { return layer.setProperty(k, v, scope); });
}

// The converter's messages name the value, not the property; find the property by setting each on a bare layer.
std::string describeLayerError(const JSValue& layerJSON, const std::string& message) {
    JSDocument bare;
    auto& allocator = bare.GetAllocator();
    bare.SetObject();
    for (const char* key : fixedLayerKeys) {
        const auto member = layerJSON.FindMember(key);
        if (member != layerJSON.MemberEnd() && member->value.IsString()) {
            bare.AddMember(JSValue(key, allocator), JSValue(member->value, allocator), allocator);
        }
    }
    conversion::Error error;
    auto layer = conversion::convert<std::unique_ptr<Layer>>(bare, error);
    if (!layer) return message;

    const std::string prefix = "layer '" + (*layer)->getID() + "': ";
    for (const char* key : layerPropertyKeys) {
        const auto member = layerJSON.FindMember(key);
        if (member == layerJSON.MemberEnd()) continue;
        const std::string name = key;
        if ((name == "layout" || name == "paint") && member->value.IsObject()) {
            const auto scope = name == "layout" ? Layer::PropertyScope::Layout : Layer::PropertyScope::Paint;
            for (const auto& property : member->value.GetObject()) {
                if ((*layer)->setProperty(toString(property.name), conversion::Convertible(&property.value), scope)) {
                    return prefix + toString(property.name) + ": " + message;
                }
            }
        } else if (applyLayerProperty(**layer, name, member->value)) {
            return prefix + name + ": " + message;
        }
    }
    return message;
}

} // namespace

Style::Style(std::shared_ptr<FileSource> fileSource, float pixelRatio, const TaggedScheduler& threadPool_)
    : impl(std::make_unique<Impl>(std::move(fileSource), pixelRatio, threadPool_)) {}

Style::~Style() = default;

void Style::loadJSON(const std::string& json) {
    MLN_TRACE_FUNC();

    impl->loadJSON(json);
}

void Style::loadURL(const std::string& url) {
    MLN_TRACE_FUNC();

    impl->loadURL(url);
}

std::string Style::getJSON() const {
    MLN_TRACE_FUNC();

    return impl->getJSON();
}

std::string Style::getURL() const {
    MLN_TRACE_FUNC();

    return impl->getURL();
}

bool Style::isLoaded() const {
    return impl->loaded;
}

std::string Style::getName() const {
    return impl->getName();
}

CameraOptions Style::getDefaultCamera() const {
    MLN_TRACE_FUNC();

    return impl->getDefaultCamera();
}

TransitionOptions Style::getTransitionOptions() const {
    MLN_TRACE_FUNC();

    return impl->getTransitionOptions();
}

void Style::setTransitionOptions(const TransitionOptions& options) {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    impl->setTransitionOptions(options);
}

void Style::setLight(std::unique_ptr<Light> light) {
    impl->setLight(std::move(light));
}

Light* Style::getLight() {
    impl->mutated = true;
    return impl->getLight();
}

GlobalStateMap Style::getGlobalState() const {
    return impl->getGlobalState();
}

void Style::setGlobalStateProperty(const std::string& name, const Value& value) {
    if (!impl->loaded) {
        throw util::MisuseException("Style is not done loading.");
    }

    impl->mutated = true;
    impl->setGlobalStateProperty(name, value);
}

const Light* Style::getLight() const {
    return impl->getLight();
}

void Style::setTerrain(std::unique_ptr<Terrain> terrain) {
    impl->setTerrain(std::move(terrain));
}

Terrain* Style::getTerrain() {
    impl->mutated = true;
    return impl->getTerrain();
}

const Terrain* Style::getTerrain() const {
    return impl->getTerrain();
}

void Style::setProjection(std::unique_ptr<Projection> projection) {
    impl->mutated = true;
    impl->setProjection(std::move(projection));
}

Projection* Style::getProjection() {
    impl->mutated = true;
    return impl->getProjection();
}

const Projection* Style::getProjection() const {
    return impl->getProjection();
}

std::optional<Image> Style::getImage(const std::string& name) const {
    MLN_TRACE_FUNC();

    auto image = impl->getImage(name);
    if (!image) return std::nullopt;
    return style::Image(std::move(*image));
}

void Style::addImage(std::unique_ptr<Image> image) {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    impl->addImage(std::move(image));
}

void Style::removeImage(const std::string& name) {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    impl->removeImage(name);
}

std::vector<Source*> Style::getSources() {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    return impl->getSources();
}

std::vector<const Source*> Style::getSources() const {
    MLN_TRACE_FUNC();

    return const_cast<const Impl&>(*impl).getSources();
}

Source* Style::getSource(const std::string& id) {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    return impl->getSource(id);
}

const Source* Style::getSource(const std::string& id) const {
    MLN_TRACE_FUNC();

    return impl->getSource(id);
}

void Style::addSource(std::unique_ptr<Source> source) {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    impl->addSource(std::move(source));
}

std::unique_ptr<Source> Style::removeSource(const std::string& sourceID) {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    return impl->removeSource(sourceID);
}

expected<Source*, std::string> Style::addSourceFromJSON(const std::string& sourceID, const std::string& json) {
    MLN_TRACE_FUNC();

    conversion::Error error;
    auto source = conversion::convertJSON<std::unique_ptr<Source>>(json, error, sourceID);
    if (!source) return failure(error.message);
    if (impl->getSource(sourceID)) return failure("Source " + sourceID + " already exists");

    impl->mutated = true;
    Source* added = source->get();
    try {
        impl->addSource(std::move(*source));
    } catch (const std::exception& e) {
        return failure(e.what());
    }
    return added;
}

std::vector<Layer*> Style::getLayers() {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    return impl->getLayers();
}

std::vector<const Layer*> Style::getLayers() const {
    MLN_TRACE_FUNC();

    return const_cast<const Impl&>(*impl).getLayers();
}

Layer* Style::getLayer(const std::string& layerID) {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    return impl->getLayer(layerID);
}

const Layer* Style::getLayer(const std::string& layerID) const {
    MLN_TRACE_FUNC();

    return impl->getLayer(layerID);
}

void Style::addLayer(std::unique_ptr<Layer> layer, const std::optional<std::string>& before) {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    impl->addLayer(std::move(layer), before);
}

std::unique_ptr<Layer> Style::removeLayer(const std::string& id) {
    MLN_TRACE_FUNC();

    impl->mutated = true;
    return impl->removeLayer(id);
}

expected<Layer*, std::string> Style::addLayerFromJSON(const std::string& json,
                                                      const std::optional<std::string>& before) {
    MLN_TRACE_FUNC();

    JSDocument document;
    if (auto error = parseObject(document, json, "layer")) return failure(*error);

    conversion::Error error;
    std::unique_ptr<Source> inlineSource;
    if (auto source = document.FindMember("source"); source != document.MemberEnd() && source->value.IsObject()) {
        const auto id = document.FindMember("id");
        if (id == document.MemberEnd() || !id->value.IsString()) return failure("layer must have an id");
        const std::string sourceID = toString(id->value);
        auto converted = conversion::convert<std::unique_ptr<Source>>(source->value, error, sourceID);
        if (!converted) return failure(error.message);
        if (impl->getSource(sourceID)) return failure("Source " + sourceID + " already exists");
        inlineSource = std::move(*converted);
        source->value.SetString(
            sourceID.c_str(), static_cast<rapidjson::SizeType>(sourceID.size()), document.GetAllocator());
    }

    auto layer = conversion::convert<std::unique_ptr<Layer>>(document, error);
    if (!layer) return failure(describeLayerError(document, error.message));
    const std::string id = (*layer)->getID();
    if (impl->getLayer(id)) return failure("Layer " + id + " already exists");
    if (before && !impl->getLayer(*before)) {
        return failure("Layer " + id + " can't be added below " + *before + ", which does not exist");
    }

    const Source* source = inlineSource ? inlineSource.get() : impl->getSource((*layer)->getSourceID());
    if (source && !source->supportsLayerType((*layer)->getTypeInfo())) {
        return failure("Layer '" + id + "' is not compatible with source '" + source->getID() + "'");
    }

    impl->mutated = true;
    try {
        if (inlineSource) impl->addSource(std::move(inlineSource));
        return impl->addLayer(std::move(*layer), before);
    } catch (const std::exception& e) {
        return failure(e.what());
    }
}

std::optional<std::string> Style::setLayerPropertiesFromJSON(const std::string& layerID, const std::string& json) {
    MLN_TRACE_FUNC();

    Layer* layer = impl->getLayer(layerID);
    if (!layer) return "Layer " + layerID + " does not exist";

    JSDocument document;
    if (auto error = parseObject(document, json, "layer properties")) return error;

    for (const char* key : fixedLayerKeys) {
        const auto member = document.FindMember(key);
        if (member != document.MemberEnd() && toString(member->value) != fixedLayerKey(*layer, key)) {
            return "layer '" + layerID + "': " + key + " can't be changed; remove the layer and add it again";
        }
    }

    // Converted onto a new layer of the same kind first, so a bad value sets nothing.
    JSDocument scratch;
    auto& allocator = scratch.GetAllocator();
    scratch.SetObject();
    scratch.AddMember("id", JSValue(layerID.c_str(), allocator), allocator);
    scratch.AddMember("type", JSValue(layer->getTypeInfo()->type, allocator), allocator);
    if (!layer->getSourceID().empty()) {
        scratch.AddMember("source", JSValue(layer->getSourceID().c_str(), allocator), allocator);
    }
    for (const char* key : layerPropertyKeys) {
        if (const auto member = document.FindMember(key); member != document.MemberEnd() && !member->value.IsNull()) {
            scratch.AddMember(JSValue(key, allocator), JSValue(member->value, allocator), allocator);
        }
    }
    conversion::Error error;
    if (!conversion::convert<std::unique_ptr<Layer>>(scratch, error)) return describeLayerError(scratch, error.message);

    impl->mutated = true;
    for (const char* key : layerPropertyKeys) {
        if (const auto member = document.FindMember(key); member != document.MemberEnd()) {
            if (auto failed = applyLayerProperty(*layer, key, member->value)) return failed->message;
        }
    }
    return std::nullopt;
}

} // namespace style
} // namespace mln
