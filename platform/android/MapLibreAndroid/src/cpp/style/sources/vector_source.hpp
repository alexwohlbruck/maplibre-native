#pragma once

#include "source.hpp"
#include <mln/style/sources/vector_source.hpp>
#include "../../geojson/feature.hpp"
#include <jni/jni.hpp>

namespace mln {
namespace android {

class VectorSource : public Source {
public:
    using SuperTag = Source;
    static constexpr auto Name() { return "org/maplibre/android/style/sources/VectorSource"; };

    static void registerNative(jni::JNIEnv&);

    VectorSource(jni::JNIEnv&, const jni::String&, const jni::Object<>&);
    VectorSource(jni::JNIEnv&, mln::style::Source&, AndroidRendererFrontend*);
    ~VectorSource();

private:
    jni::Local<jni::Array<jni::Object<geojson::Feature>>> querySourceFeatures(jni::JNIEnv&,
                                                                              const jni::Array<jni::String>&,
                                                                              const jni::Array<jni::Object<>>& jfilter);

    jni::Local<jni::Array<jni::Object<geojson::Feature>>> querySourceFeaturesInBounds(
        jni::JNIEnv&,
        const jni::Array<jni::String>&,
        const jni::Array<jni::Object<>>& jfilter,
        jni::jdouble south,
        jni::jdouble west,
        jni::jdouble north,
        jni::jdouble east);

    class OnFeaturesQueried {
    public:
        static constexpr auto Name() { return "org/maplibre/android/style/sources/VectorSource$OnFeaturesQueried"; };
    };

    void querySourceFeaturesInBoundsAsync(jni::JNIEnv&,
                                          const jni::Array<jni::String>&,
                                          const jni::Array<jni::Object<>>& jfilter,
                                          jni::jdouble south,
                                          jni::jdouble west,
                                          jni::jdouble north,
                                          jni::jdouble east,
                                          const jni::Object<OnFeaturesQueried>& callback);

    jni::Local<jni::String> getURL(jni::JNIEnv&);

    jni::Local<jni::Object<Source>> createJavaPeer(jni::JNIEnv&);

}; // class VectorSource

} // namespace android
} // namespace mln
