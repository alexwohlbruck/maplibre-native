#import "MLNDisplayUtils.h"
#import "MLNFoundation_Private.h"
#import "MLNLoggingConfiguration_Private.h"
#import "MLNMapView+Metal.h"

#import <mln/mtl/renderable_resource.hpp>

#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#import <QuartzCore/CAMetalLayer.h>

#import <Metal/Metal.hpp>

namespace {
NSUInteger supportedSampleCount(id<MTLDevice> device, NSUInteger asked) {
  for (NSUInteger count = asked; count > 1; count /= 2) {
    if ([device supportsTextureSampleCount:count]) {
      return count;
    }
  }
  return 1;
}
} // namespace

@interface MLNMapViewImplDelegate : NSObject <MTKViewDelegate>
@end

@implementation MLNMapViewImplDelegate {
  MLNMapViewMetalImpl* _impl;
}

- (instancetype)initWithImpl:(MLNMapViewMetalImpl*)impl {
  if (self = [super init]) {
    _impl = impl;
  }
  return self;
}

- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size {
}

- (void)drawInMTKView:(MTKView*)view {
  _impl->render();
}

@end

class MLNMapViewMetalRenderableResource final : public mln::mtl::RenderableResource {
public:
  MLNMapViewMetalRenderableResource(MLNMapViewMetalImpl& backend_)
      : backend(backend_), delegate([[MLNMapViewImplDelegate alloc] initWithImpl:&backend]) {}

  void bind() override {
    if (!commandQueue) {
      commandQueue = (__bridge id<MTLCommandQueue>)backend.getCommandQueue().get();
    }

    if (!commandBuffer) {
      commandBuffer = [commandQueue commandBuffer];
      commandBufferPtr = NS::RetainPtr((__bridge MTL::CommandBuffer*)commandBuffer);
    }
  }

  const mln::mtl::RendererBackend& getBackend() const override { return backend; }

  const mln::mtl::MTLCommandBufferPtr& getCommandBuffer() const override {
    return commandBufferPtr;
  }

  virtual mln::mtl::MTLBlitPassDescriptorPtr getUploadPassDescriptor() const override {
    // Create from render pass descriptor?
    return NS::TransferPtr(MTL::BlitPassDescriptor::alloc()->init());
  }

  const mln::mtl::MTLRenderPassDescriptorPtr& getRenderPassDescriptor() const override {
    if (!cachedRenderPassDescriptor) {
      auto* mtlDesc = drawnSampleCount > 1 ? multisampledPassDescriptor() : mtlView.currentRenderPassDescriptor;
      cachedRenderPassDescriptor = NS::RetainPtr((__bridge MTL::RenderPassDescriptor*)mtlDesc);
    }
    return cachedRenderPassDescriptor;
  }

  // The screen is drawn in one pass, so its multisampled targets live in tile memory and resolve into the drawable.
  MTLRenderPassDescriptor* multisampledPassDescriptor() const {
    id<CAMetalDrawable> drawable = mtlView.currentDrawable;
    if (!drawable) {
      return nil;
    }
    id<MTLTexture> target = drawable.texture;
    if (!multisampleColor || multisampleColor.width != target.width || multisampleColor.height != target.height ||
        multisampleColor.sampleCount != drawnSampleCount) {
      multisampleColor = multisampleTarget(target.device, mtlView.colorPixelFormat, target.width, target.height);
      multisampleDepth = multisampleTarget(target.device, MTLPixelFormatDepth32Float_Stencil8, target.width,
                                           target.height);
    }
    MTLRenderPassDescriptor* desc = [MTLRenderPassDescriptor renderPassDescriptor];
    desc.colorAttachments[0].texture = multisampleColor;
    desc.colorAttachments[0].resolveTexture = target;
    desc.colorAttachments[0].loadAction = MTLLoadActionClear;
    desc.colorAttachments[0].clearColor = mtlView.clearColor;
    desc.colorAttachments[0].storeAction = MTLStoreActionMultisampleResolve;
    desc.depthAttachment.texture = multisampleDepth;
    desc.depthAttachment.loadAction = MTLLoadActionClear;
    desc.depthAttachment.clearDepth = mtlView.clearDepth;
    desc.depthAttachment.storeAction = MTLStoreActionDontCare;
    desc.stencilAttachment.texture = multisampleDepth;
    desc.stencilAttachment.loadAction = MTLLoadActionClear;
    desc.stencilAttachment.clearStencil = mtlView.clearStencil;
    desc.stencilAttachment.storeAction = MTLStoreActionDontCare;
    return desc;
  }

  id<MTLTexture> multisampleTarget(id<MTLDevice> device, MTLPixelFormat format, NSUInteger width,
                                   NSUInteger height) const {
    MTLTextureDescriptor* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
                                                                                    width:width
                                                                                   height:height
                                                                                mipmapped:NO];
    desc.textureType = MTLTextureType2DMultisample;
    desc.sampleCount = drawnSampleCount;
    desc.usage = MTLTextureUsageRenderTarget;
    if ([device supportsFamily:MTLGPUFamilyApple1]) {
      desc.storageMode = MTLStorageModeMemoryless;
      if (id<MTLTexture> texture = [device newTextureWithDescriptor:desc]) {
        return texture;
      }
    }
    desc.storageMode = MTLStorageModePrivate;
    return [device newTextureWithDescriptor:desc];
  }

  // Applies the asked-for count to the view; returns whether the drawn count changed.
  bool applySampleCount() {
    const NSUInteger supported = supportedSampleCount(mtlView.device, sampleCount);
    if (supported == drawnSampleCount) {
      return false;
    }
    drawnSampleCount = supported;
    multisampleColor = nil;
    multisampleDepth = nil;
    // MTKView's own depth target only serves the single-sampled pass.
    mtlView.depthStencilPixelFormat = supported > 1 ? MTLPixelFormatInvalid : MTLPixelFormatDepth32Float_Stencil8;
    return true;
  }

  void swap() override {
    id<CAMetalDrawable> currentDrawable = [mtlView currentDrawable];
    if (currentDrawable) {
      if (presentsWithTransaction) {
        [commandBuffer commit];
        [commandBuffer waitUntilScheduled];
        [currentDrawable present];
      } else {
        [commandBuffer presentDrawable:currentDrawable];
        [commandBuffer commit];
      }
    }

    commandBuffer = nil;
    commandBufferPtr.reset();

    cachedRenderPassDescriptor.reset();
  }

  mln::Size framebufferSize() {
    assert(mtlView);
    return {static_cast<uint32_t>(mtlView.drawableSize.width),
            static_cast<uint32_t>(mtlView.drawableSize.height)};
  }

private:
  MLNMapViewMetalImpl& backend;
  mln::mtl::MTLCommandBufferPtr commandBufferPtr;
  mutable mln::mtl::MTLRenderPassDescriptorPtr cachedRenderPassDescriptor;

public:
  MLNMapViewImplDelegate* delegate = nil;
  MTKView* mtlView = nil;
  id<MTLCommandBuffer> commandBuffer;
  id<MTLCommandQueue> commandQueue;
  bool presentsWithTransaction = false;

  // Cached last-applied values comparing against MTKView's reflected state round-trips
  // through UIKit and can defeat the no-op guard under non-integer scale factors.
  CGFloat lastAppliedScaleFactor = 0;
  CGSize lastAppliedDrawableSize = CGSizeZero;

  // Asked for with setSampleCount; drawn as the nearest count the device supports.
  NSUInteger sampleCount = 1;
  NSUInteger drawnSampleCount = 1;
  mutable id<MTLTexture> multisampleColor = nil;
  mutable id<MTLTexture> multisampleDepth = nil;

  // We count how often the context was activated/deactivated so that we can truly deactivate it
  // after the activation count drops to 0.
  NSUInteger activationCount = 0;
};

MLNMapViewMetalImpl::MLNMapViewMetalImpl(MLNMapView* nativeView_)
    : MLNMapViewImpl(nativeView_),
      mln::mtl::RendererBackend(mln::gfx::ContextMode::Unique),
      mln::gfx::Renderable({0, 0}, std::make_unique<MLNMapViewMetalRenderableResource>(*this)) {}

MLNMapViewMetalImpl::~MLNMapViewMetalImpl() = default;

void MLNMapViewMetalImpl::setOpaque(const bool opaque) {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  resource.mtlView.opaque = opaque;
  resource.mtlView.layer.opaque = opaque;
}

void MLNMapViewMetalImpl::setPresentsWithTransaction(const bool value) {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  resource.presentsWithTransaction = value;

  if (CAMetalLayer* metalLayer = MLN_OBJC_DYNAMIC_CAST(resource.mtlView.layer, CAMetalLayer)) {
    metalLayer.presentsWithTransaction = value;
  }
}

void MLNMapViewMetalImpl::display() {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();

  // Calling `display` here directly causes the stuttering bug (if
  // `presentsWithTransaction` is `YES` - see above)
  // as reported in https://github.com/mapbox/mapbox-gl-native-ios/issues/350
  //
  // Since we use `presentsWithTransaction` to synchronize with UIView
  // annotations, we now let the system handle when the view is rendered. This
  // has the potential to increase latency
  [resource.mtlView setNeedsDisplay];
}

void MLNMapViewMetalImpl::createView() {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  if (resource.mtlView) {
    return;
  }

  id<MTLDevice> device = (__bridge id<MTLDevice>)resource.getBackend().getDevice().get();
  const auto scaleFactor = MLNEffectiveScaleFactorForView(mapView);

  resource.mtlView = [[MTKView alloc] initWithFrame:mapView.bounds device:device];
  resource.mtlView.delegate = resource.delegate;
  resource.mtlView.autoresizingMask =
      UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
  // We own drawable sizing in layoutChanged(); disable MTKView's automatic recompute so
  // setting contentScaleFactor cannot race with explicit drawableSize assignment.
  resource.mtlView.autoResizeDrawable = NO;
  resource.mtlView.contentScaleFactor = scaleFactor;
  resource.mtlView.contentMode = UIViewContentModeCenter;
  resource.mtlView.colorPixelFormat = MTLPixelFormatBGRA8Unorm;
  resource.mtlView.depthStencilPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
  resource.applySampleCount();
  resource.mtlView.opaque = mapView.opaque;
  resource.mtlView.layer.opaque = mapView.opaque;
  resource.mtlView.enableSetNeedsDisplay = YES;
  CAMetalLayer* metalLayer = MLN_OBJC_DYNAMIC_CAST(resource.mtlView.layer, CAMetalLayer);
  metalLayer.presentsWithTransaction = resource.presentsWithTransaction;

  [mapView insertSubview:resource.mtlView atIndex:0];
}

bool MLNMapViewMetalImpl::setSampleCount(NSUInteger count) {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  resource.sampleCount = std::max<NSUInteger>(count, 1);
  return resource.mtlView && resource.applySampleCount();
}

NSUInteger MLNMapViewMetalImpl::getSampleCount() const {
  const auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  return resource.mtlView ? resource.drawnSampleCount : resource.sampleCount;
}

UIView* MLNMapViewMetalImpl::getView() {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  return resource.mtlView;
}

void MLNMapViewMetalImpl::deleteView() {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  [resource.mtlView releaseDrawables];
}

void MLNMapViewMetalImpl::activate() {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  if (resource.activationCount++) {
    return;
  }
}

void MLNMapViewMetalImpl::deactivate() {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  if (--resource.activationCount) {
    return;
  }
}

UIImage* MLNMapViewMetalImpl::snapshot() {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  return nil;  // TODO: resource.mtlView.snapshot;
}

void MLNMapViewMetalImpl::layoutChanged() {
  // Fix: unconditionally rewriting contentScaleFactor/drawableSize every
  // layout pass caused a feedback loop under iOS 26 Smart Display Zoom (non-integer scale).
  // Also skip pre-layout/detached passes — MLNEffectiveScaleFactorForView falls back to
  // mainScreen without a window, wrong for CarPlay.
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  const auto viewSize = mapView.bounds.size;
  if (!resource.mtlView || viewSize.width <= 0 || viewSize.height <= 0 || !mapView.window) {
    return;
  }

  const auto scaleFactor = MLNEffectiveScaleFactorForView(mapView);
  const CGSize target = CGSizeMake(std::round(viewSize.width * scaleFactor),
                                   std::round(viewSize.height * scaleFactor));

  if (scaleFactor != resource.lastAppliedScaleFactor) {
    resource.mtlView.contentScaleFactor = resource.lastAppliedScaleFactor = scaleFactor;
  }
  if (!CGSizeEqualToSize(target, resource.lastAppliedDrawableSize)) {
    resource.mtlView.drawableSize = resource.lastAppliedDrawableSize = target;
  }

  setRenderableSize({static_cast<uint32_t>(target.width), static_cast<uint32_t>(target.height)});
}

MLNBackendResource* MLNMapViewMetalImpl::getObject() {
  auto& resource = getResource<MLNMapViewMetalRenderableResource>();
  auto renderPassDescriptor = resource.getRenderPassDescriptor().get();

  return [[MLNBackendResource alloc] initWithMTKView:resource.mtlView
                                              device:resource.mtlView.device
                                renderPassDescriptor:[MTLRenderPassDescriptor renderPassDescriptor]
                                       commandBuffer:resource.commandBuffer];
}
