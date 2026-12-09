#include <mln/gl/layer_group_gl.hpp>

#include <mln/gfx/drawable_tweaker.hpp>
#include <mln/gfx/render_pass.hpp>
#include <mln/gfx/renderable.hpp>
#include <mln/gfx/renderer_backend.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/gl/drawable_gl.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/shaders/gl/shader_program_gl.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/instrumentation.hpp>

#include <optional>
#include <unordered_map>
namespace mln {
namespace gl {

using namespace platform;

TileLayerGroupGL::TileLayerGroupGL(int32_t layerIndex_,
                                   std::size_t initialCapacity,
                                   std::string name_,
                                   bool renderToTerrain_)
    : TileLayerGroup(layerIndex_, initialCapacity, std::move(name_), renderToTerrain_) {}

void TileLayerGroupGL::upload(gfx::UploadPass& uploadPass) {
    MLN_TRACE_FUNC();
    MLN_ZONE_STR(name);

    if (!enabled) {
        return;
    }

    visitDrawables([&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled()) {
            return;
        }

        auto& drawableGL = static_cast<gl::DrawableGL&>(drawable);

#if !defined(NDEBUG)
        std::string label;
        if (const auto& tileID = drawable.getTileID()) {
            label = drawable.getName() + "/" + util::toString(*tileID);
        }
        const auto labelPtr = (label.empty() ? drawable.getName() : label).c_str();
        const auto debugGroup = uploadPass.createDebugGroup(labelPtr);
#endif

        drawableGL.upload(uploadPass);
    });
}

void TileLayerGroupGL::render(RenderOrchestrator&, PaintParameters& parameters) {
    if (!enabled) {
        return;
    }

    MLN_TRACE_FUNC();

    auto& context = static_cast<gl::Context&>(parameters.context);

    // `stencilModeFor3D` uses a different stencil mask value each time its called, so if the
    // drawables in this layer use 3D stencil mode with stencil tiles, we need to set it up here
    // so that all the drawables end up using the same mode value; without stencil tiles each
    // drawable gets its own.
    // 2D and 3D features in the same layer group is not supported.
    bool features3d = false;
    bool stencil3d = false;
    gfx::StencilMode stencilMode3d;
    const bool hasStencilTiles = stencilTiles && !stencilTiles->empty();
    std::optional<std::unordered_map<const gfx::Drawable*, gfx::StencilMode>> ownStencilModes;
    bool ownStencilModesTaken = true;

    parameters.stencilClippingAvailable = parameters.renderTargetHasStencilBuffer;
    clearStencilIfAsked(parameters);

    if (getDrawableCount() && parameters.stencilClippingAvailable) {
        MLN_TRACE_ZONE(clip masks);
#if !defined(NDEBUG)
        const auto label_clip = getName() + (getName().empty() ? "" : "-") + "tile-clip-masks";
        const auto debugGroupClip = parameters.encoder->createDebugGroup(label_clip.c_str());
#endif

        if (has3DDrawables()) {
            visitDrawables([&](const gfx::Drawable& drawable) {
                if (drawable.getEnabled() && drawable.getIs3D() && drawable.hasRenderPass(parameters.pass)) {
                    features3d = true;
                    if (drawable.getEnableStencil()) {
                        stencil3d = true;
                        if (!hasStencilTiles) {
                            if (!ownStencilModes) {
                                ownStencilModes.emplace();
                            }
                            ownStencilModes->emplace(&drawable, gfx::StencilMode{});
                        }
                    }
                }
            });
            if (ownStencilModes) {
                ownStencilModesTaken = parameters.stencilModesFor3D(*ownStencilModes);
            }
        }

        if (features3d) {
            stencilMode3d = stencil3d && hasStencilTiles ? parameters.stencilModeFor3D() : gfx::StencilMode::disabled();
        } else if (hasStencilTiles) {
            bool needsStencil = false;
            visitDrawables([&](const gfx::Drawable& drawable) {
                if (drawable.getEnabled() && drawable.getEnableStencil() && drawable.hasRenderPass(parameters.pass)) {
                    needsStencil = true;
                }
            });
            if (needsStencil && !parameters.renderTileClippingMasks(stencilTiles)) {
                parameters.stencilClippingAvailable = false;
            }
        }
    }

    if (!parameters.stencilClippingAvailable) {
        context.setStencilMode(gfx::StencilMode::disabled());
    }

#if !defined(NDEBUG)
    const auto label_render = getName() + (getName().empty() ? "" : "-") + "render";
    const auto debugGroupRender = parameters.encoder->createDebugGroup(label_render.c_str());
#endif

    bool bindUBOs = false;
    visitDrawables([&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled() || !drawable.hasRenderPass(parameters.pass)) {
            return;
        }

#if !defined(NDEBUG)
        std::string label_tile;
        if (const auto& tileID = drawable.getTileID()) {
            label_tile = util::toString(drawable.getID().id()) + "/" + drawable.getName() + "/" +
                         util::toString(*tileID);
        }
        const auto labelPtr = (label_tile.empty() ? drawable.getName() : label_tile).c_str();
        const auto debugGroupTile = parameters.encoder->createDebugGroup(labelPtr);
#endif

        if (!bindUBOs) {
            uniformBuffers.bind();
            bindUBOs = true;
        }

        for (const auto& tweaker : drawable.getTweakers()) {
            tweaker->execute(drawable, parameters);
        }

        if (features3d) {
            if (!drawable.getEnableStencil()) {
                context.setStencilMode(gfx::StencilMode::disabled());
            } else if (ownStencilModes) {
                const auto own = ownStencilModes->find(&drawable);
                if (own != ownStencilModes->end()) {
                    if (!ownStencilModesTaken) {
                        own->second = parameters.stencilModeFor3D();
                    }
                    context.setStencilMode(own->second);
                } else {
                    context.setStencilMode(stencilMode3d);
                }
            } else {
                context.setStencilMode(stencilMode3d);
            }
        }

        drawable.draw(parameters);
    });

    if (bindUBOs) {
        context.bindVertexArray = value::BindVertexArray::Default;
        uniformBuffers.unbind();
    }
    clearStencilIfAsked(parameters);
}

LayerGroupGL::LayerGroupGL(int32_t layerIndex_, std::size_t initialCapacity, std::string name_, bool renderToTerrain_)
    : LayerGroup(layerIndex_, initialCapacity, std::move(name_), renderToTerrain_) {}

void LayerGroupGL::upload(gfx::UploadPass& uploadPass) {
    if (!enabled) {
        return;
    }

    visitDrawables([&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled()) {
            return;
        }

        auto& drawableGL = static_cast<gl::DrawableGL&>(drawable);

#if !defined(NDEBUG)
        const auto debugGroup = uploadPass.createDebugGroup(drawable.getName().c_str());
#endif

        drawableGL.upload(uploadPass);
    });
}

void LayerGroupGL::render(RenderOrchestrator&, PaintParameters& parameters) {
    if (!enabled) {
        return;
    }

    auto& context = static_cast<gl::Context&>(parameters.context);
    parameters.stencilClippingAvailable = parameters.renderTargetHasStencilBuffer;
    if (!parameters.stencilClippingAvailable) {
        context.setStencilMode(gfx::StencilMode::disabled());
    }
    clearStencilIfAsked(parameters);

    bool bindUBOs = false;
    visitDrawables([&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled() || !drawable.hasRenderPass(parameters.pass)) {
            return;
        }

#if !defined(NDEBUG)
        const auto debugGroup = parameters.encoder->createDebugGroup(drawable.getName().c_str());
#endif
        if (!bindUBOs) {
            uniformBuffers.bind();
            bindUBOs = true;
        }

        for (const auto& tweaker : drawable.getTweakers()) {
            tweaker->execute(drawable, parameters);
        }

        // A 3D drawable leaves the stencil to its layer group, and a plain group has no
        // tile clipping, so without this the terrain surface tests against the stencil
        // mode of whatever was drawn last.
        if (drawable.getIs3D()) {
            context.setStencilMode(gfx::StencilMode::disabled());
        }

        drawable.draw(parameters);
    });

    if (bindUBOs) {
        context.bindVertexArray = value::BindVertexArray::Default;
        uniformBuffers.unbind();
    }
    clearStencilIfAsked(parameters);
}

} // namespace gl
} // namespace mln
