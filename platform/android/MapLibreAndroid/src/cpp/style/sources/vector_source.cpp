#include "vector_source.hpp"

#include <mln/renderer/query.hpp>

// Java -> C++ conversion
#include "../android_conversion.hpp"
#include "../conversion/filter.hpp"

// C++ -> Java conversion
#include "../../conversion/conversion.hpp"
#include "../../conversion/collection.hpp"
#include "../../geojson/feature.hpp"
#include "attach_env.hpp"
#include "../../android_renderer_frontend.hpp"
#include "../conversion/url_or_tileset.hpp"

#include <mln/util/variant.hpp>

#include <string>
#include <vector>

namespace mln {
namespace android {

VectorSource::VectorSource(jni::JNIEnv& env, const jni::String& sourceId, const jni::Object<>& urlOrTileSet)
    : Source(env,
             std::make_unique<mln::style::VectorSource>(jni::Make<std::string>(env, sourceId),
                                                        convertURLOrTileset(Value(env, urlOrTileSet)))) {}

VectorSource::VectorSource(jni::JNIEnv& env, mln::style::Source& coreSource, AndroidRendererFrontend* frontend)
    : Source(env, coreSource, createJavaPeer(env), frontend) {}

VectorSource::~VectorSource() = default;

jni::Local<jni::String> VectorSource::getURL(jni::JNIEnv& env) {
    std::optional<std::string> url = source.as<mln::style::VectorSource>()->VectorSource::getURL();
    return url ? jni::Make<jni::String>(env, *url) : jni::Local<jni::String>();
}

jni::Local<jni::Array<jni::Object<geojson::Feature>>> VectorSource::querySourceFeatures(
    jni::JNIEnv& env, const jni::Array<jni::String>& jSourceLayerIds, const jni::Array<jni::Object<>>& jfilter) {
    using namespace mln::android::conversion;
    using namespace mln::android::geojson;

    std::vector<mln::Feature> features;
    if (rendererFrontend) {
        features = rendererFrontend->querySourceFeatures(source.getID(),
                                                         {toVector(env, jSourceLayerIds), toFilter(env, jfilter)});
    }
    return Feature::convert(env, features);
}

jni::Local<jni::Array<jni::Object<geojson::Feature>>> VectorSource::querySourceFeaturesInBounds(
    jni::JNIEnv& env,
    const jni::Array<jni::String>& jSourceLayerIds,
    const jni::Array<jni::Object<>>& jfilter,
    jni::jdouble south,
    jni::jdouble west,
    jni::jdouble north,
    jni::jdouble east) {
    using namespace mln::android::conversion;
    using namespace mln::android::geojson;

    std::vector<mln::Feature> features;
    if (rendererFrontend) {
        features = rendererFrontend->querySourceFeatures(
            source.getID(),
            {toVector(env, jSourceLayerIds),
             toFilter(env, jfilter),
             mln::LatLngBounds::hull(mln::LatLng{south, west}, mln::LatLng{north, east})});
    }
    return Feature::convert(env, features);
}

void VectorSource::querySourceFeaturesInBoundsAsync(jni::JNIEnv& env,
                                                    const jni::Array<jni::String>& jSourceLayerIds,
                                                    const jni::Array<jni::Object<>>& jfilter,
                                                    jni::jdouble south,
                                                    jni::jdouble west,
                                                    jni::jdouble north,
                                                    jni::jdouble east,
                                                    const jni::Object<OnFeaturesQueried>& jcallback) {
    using namespace mln::android::conversion;
    using namespace mln::android::geojson;

    // Looked up here, on a thread Java called into: the answer runs on the native run loop, where FindClass only sees
    // the boot class loader (the class itself is found at load, VectorSource::registerNative).
    static auto onFeatures = jni::Class<OnFeaturesQueried>::Singleton(env)
                                 .GetMethod<void(jni::Array<jni::Object<geojson::Feature>>)>(env, "onFeatures");
    auto callback = std::make_shared<jni::Global<jni::Object<OnFeaturesQueried>, jni::EnvAttachingDeleter>>(
        jni::NewGlobal<jni::EnvAttachingDeleter>(env, jcallback));
    const auto answer = [callback](std::vector<mln::Feature> features) {
        android::UniqueEnv attached = android::AttachEnv();
        callback->Call(*attached, onFeatures, Feature::convert(*attached, features));
    };
    if (!rendererFrontend) {
        answer({});
        return;
    }
    rendererFrontend->querySourceFeatures(source.getID(),
                                          {toVector(env, jSourceLayerIds),
                                           toFilter(env, jfilter),
                                           mln::LatLngBounds::hull(mln::LatLng{south, west}, mln::LatLng{north, east})},
                                          answer);
}

jni::Local<jni::Object<Source>> VectorSource::createJavaPeer(jni::JNIEnv& env) {
    static auto& javaClass = jni::Class<VectorSource>::Singleton(env);
    static auto constructor = javaClass.GetConstructor<jni::jlong>(env);
    return javaClass.New(env, constructor, reinterpret_cast<jni::jlong>(this));
}

void VectorSource::registerNative(jni::JNIEnv& env) {
    jni::Class<OnFeaturesQueried>::Singleton(env);

    // Lookup the class
    static auto& javaClass = jni::Class<VectorSource>::Singleton(env);

#define METHOD(MethodPtr, name) jni::MakeNativePeerMethod<decltype(MethodPtr), (MethodPtr)>(name)

    // Register the peer
    jni::RegisterNativePeer<VectorSource>(
        env,
        javaClass,
        "nativePtr",
        jni::MakePeer<VectorSource, const jni::String&, const jni::Object<>&>,
        "initialize",
        "finalize",
        METHOD(&VectorSource::querySourceFeatures, "querySourceFeatures"),
        METHOD(&VectorSource::querySourceFeaturesInBounds, "nativeQuerySourceFeaturesInBounds"),
        METHOD(&VectorSource::querySourceFeaturesInBoundsAsync, "nativeQuerySourceFeaturesInBoundsAsync"),
        METHOD(&VectorSource::getURL, "nativeGetUrl"));
}

} // namespace android
} // namespace mln
