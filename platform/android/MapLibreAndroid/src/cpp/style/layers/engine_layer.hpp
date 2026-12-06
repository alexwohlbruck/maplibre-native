#pragma once

#include "layer.hpp"

#include <jni/jni.hpp>

namespace mln {
namespace android {

/// The Java peer of a layer the engine adds itself (the 3D decks and tunnel cuts), which has no class of its own
class EngineLayer : public Layer {
public:
    using SuperTag = Layer;
    static constexpr auto Name() { return "org/maplibre/android/style/layers/EngineLayer"; };

    static void registerNative(jni::JNIEnv&);
    static jni::Local<jni::Object<Layer>> createJavaPeer(jni::JNIEnv&, mln::style::Layer&);
    static jni::Local<jni::Object<Layer>> createJavaPeer(jni::JNIEnv&, std::unique_ptr<mln::style::Layer>);

    explicit EngineLayer(mln::style::Layer&);
    explicit EngineLayer(std::unique_ptr<mln::style::Layer>);
};

} // namespace android
} // namespace mln
