#include "engine_layer.hpp"

namespace mln {
namespace android {

EngineLayer::EngineLayer(mln::style::Layer& coreLayer)
    : Layer(coreLayer) {}

EngineLayer::EngineLayer(std::unique_ptr<mln::style::Layer> coreLayer)
    : Layer(std::move(coreLayer)) {}

namespace {
jni::Local<jni::Object<Layer>> newPeer(jni::JNIEnv& env, EngineLayer* layer) {
    static auto& javaClass = jni::Class<EngineLayer>::Singleton(env);
    static auto constructor = javaClass.GetConstructor<jni::jlong>(env);
    return javaClass.New(env, constructor, reinterpret_cast<jni::jlong>(layer));
}
} // namespace

jni::Local<jni::Object<Layer>> EngineLayer::createJavaPeer(jni::JNIEnv& env, mln::style::Layer& layer) {
    return newPeer(env, new EngineLayer(layer));
}

jni::Local<jni::Object<Layer>> EngineLayer::createJavaPeer(jni::JNIEnv& env, std::unique_ptr<mln::style::Layer> layer) {
    return newPeer(env, new EngineLayer(std::move(layer)));
}

void EngineLayer::registerNative(jni::JNIEnv& env) {
    static auto& javaClass = jni::Class<EngineLayer>::Singleton(env);
    static jni::Field<EngineLayer, jni::jlong> field{env, javaClass, "nativePtr"};
    // Created only from native code, so the peer has a finalizer and no initializer
    jni::NativePeerHelper<EngineLayer, EngineLayer, std::unique_ptr<EngineLayer>(jni::JNIEnv&)> helper;
    jni::RegisterNatives(env, *javaClass, helper.MakeFinalizer(field, "finalize"));
}

} // namespace android
} // namespace mln
