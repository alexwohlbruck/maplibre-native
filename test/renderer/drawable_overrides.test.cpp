#if MLN_RENDER_BACKEND_OPENGL || MLN_RENDER_BACKEND_METAL
#include <mln/test/util.hpp>

#include <mln/actor/scheduler.hpp>
#include <mln/geometry/line_atlas.hpp>
#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/command_encoder.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/headless_backend.hpp>
#include <mln/gfx/index_vector.hpp>
#include <mln/gfx/render_pass.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/pattern_atlas.hpp>
#include <mln/renderer/render_orchestrator.hpp>
#include <mln/renderer/render_static_data.hpp>
#include <mln/shaders/program_parameters.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/style/layers/custom_layer_render_parameters.hpp>
#include <mln/util/run_loop.hpp>

#if MLN_RENDER_BACKEND_OPENGL
#include <mln/gl/context.hpp>
#include <mln/gl/drawable_gl.hpp>
#include <mln/shaders/gl/shader_program_gl.hpp>
#else
#include <mln/mtl/context.hpp>
#include <mln/mtl/drawable.hpp>
#include <mln/shaders/mtl/shader_program.hpp>
#endif

#include <string>

using namespace mln;

namespace {

constexpr mln::Size frameSize{64, 16};

struct Quad {
    float left;
    float right;
    // Clip z, inside both GL's [-1, 1] and Metal's [0, 1]
    float z;
    Color color;
};

std::string floatLiteral(float value) {
    return std::to_string(value);
}

// A shader drawing one quad across the whole height of the target, from vertex IDs alone
gfx::ShaderProgramBasePtr makeShader(gfx::Context& context, const Quad& quad) {
    const auto l = floatLiteral(quad.left), r = floatLiteral(quad.right), z = floatLiteral(quad.z);
    const auto rgb = floatLiteral(quad.color.r) + ", " + floatLiteral(quad.color.g) + ", " + floatLiteral(quad.color.b);
#if MLN_RENDER_BACKEND_OPENGL
    return gl::ShaderProgramGL::create(static_cast<gl::Context&>(context),
                                       ProgramParameters{1, false},
                                       "",
                                       {},
                                       {},
                                       {},
                                       "const vec2 corners[6] = vec2[6](vec2(" + l + ", -1), vec2(" + r +
                                           ", -1), vec2(" + l + ", 1), vec2(" + r + ", -1), vec2(" + r + ", 1), vec2(" +
                                           l +
                                           ", 1));\n"
                                           "void main() { gl_Position = vec4(corners[gl_VertexID], " +
                                           z + ", 1); }",
                                       "void main() { fragColor = vec4(" + rgb + ", 1); }");
#else
    const std::string source = R"(
#include <metal_stdlib>
using namespace metal;
struct Fragment { float4 position [[position]]; };
vertex Fragment vertexMain(uint id [[vertex_id]]) {
    const float2 corners[6] = {float2()" +
                               l + ", -1), float2(" + r + ", -1), float2(" + l + ", 1), float2(" + r +
                               ", -1), float2(" + r + ", 1), float2(" + l + R"(, 1)};
    return { float4(corners[id], )" +
                               z + R"(, 1) };
}
fragment half4 fragmentMain(Fragment in [[stage_in]]) { return half4()" +
                               rgb + R"(, 1); }
)";
    return static_cast<mtl::Context&>(context).createProgram(
        shaders::BuiltIn::None, "quad", source, "vertexMain", "fragmentMain", ProgramParameters{1, false}, {});
#endif
}

gfx::UniqueDrawable makeDrawable(gfx::Context& context, const Quad& quad, gfx::DrawPriority priority) {
#if MLN_RENDER_BACKEND_OPENGL
    auto drawable = std::make_unique<gl::DrawableGL>("quad");
#else
    auto drawable = std::make_unique<mtl::Drawable>("quad");
#endif
    auto indexes = std::make_shared<gfx::IndexVector<gfx::Triangles>>();
    indexes->emplace_back(0, 1, 2);
    indexes->emplace_back(3, 4, 5);
    const SegmentBase segment{0, 0, 6, 6};
    drawable->setShader(makeShader(context, quad));
    drawable->setColorMode(gfx::ColorMode::unblended());
    drawable->setEnableDepth(false);
    drawable->setDrawPriority(priority);
    drawable->updateVertexAttributes(context.createVertexAttributeArray(), 6, gfx::Triangles{}, indexes, &segment, 1);
    return drawable;
}

gfx::StencilMode markStencil(int32_t ref) {
    return {.test = gfx::StencilMode::Always(),
            .ref = ref,
            .mask = 0b11111111,
            .fail = gfx::StencilOpType::Keep,
            .depthFail = gfx::StencilOpType::Keep,
            .pass = gfx::StencilOpType::Replace};
}

gfx::StencilMode insideStencil(int32_t ref) {
    return {.test = gfx::StencilMode::Equal{0b11111111},
            .ref = ref,
            .mask = 0,
            .fail = gfx::StencilOpType::Keep,
            .depthFail = gfx::StencilOpType::Keep,
            .pass = gfx::StencilOpType::Keep};
}

class Frame {
public:
    Frame()
        : backend(gfx::HeadlessBackend::Create(frameSize)),
          scope(*backend->getRendererBackend()),
          context(backend->getRendererBackend()->getContext()),
          renderable(backend->getRendererBackend()->getDefaultRenderable()),
          transform([] {
              TransformState state;
              state.setSize(frameSize);
              return state;
          }()),
          parameters(context,
                     1,
                     *backend->getRendererBackend(),
                     light,
                     MapMode::Static,
                     MapDebugOptions::NoDebug,
                     Clock::now(),
                     transform,
                     staticData,
                     lineAtlas,
                     patternAtlas,
                     texturePool,
                     0,
                     0,
                     1,
                     0,
                     TileLodMode::Default,
                     frameSize,
                     {},
                     false) {
        backend->getRendererBackend()->initShaders(*staticData.shaders, ProgramParameters{1, false});
        parameters.currentLayer = 0;
    }

    LayerGroupBase& addGroup(std::vector<gfx::UniqueDrawable> drawables) {
        auto group = context.createLayerGroup(static_cast<int32_t>(groups.size()), drawables.size(), "group", false);
        for (auto& drawable : drawables) {
            static_cast<LayerGroup&>(*group).addDrawable(std::move(drawable));
        }
        groups.push_back(group);
        return *group;
    }

    // Draws the groups in order and returns the color of the middle row at each clip x
    std::vector<Color> draw(const std::vector<float>& xs) {
        {
            auto upload = parameters.encoder->createUploadPass("upload", renderable);
            for (const auto& group : groups) {
                group->upload(*upload);
            }
        }
        parameters.renderPass = parameters.encoder->createRenderPass(
            "draw", {.renderable = renderable, .clearColor = Color::black(), .clearDepth = 1.0f, .clearStencil = 0});
        for (const auto& group : groups) {
            group->render(orchestrator, parameters);
        }
        parameters.renderPass.reset();
        parameters.encoder->present(renderable);
        parameters.encoder.reset();

        const auto image = backend->readStillImage();
        std::vector<Color> colors;
        for (const float x : xs) {
            const auto column = static_cast<uint32_t>((x + 1) / 2 * frameSize.width);
            const auto* pixel = image.data.get() + ((frameSize.height / 2) * frameSize.width + column) * 4;
            colors.emplace_back(pixel[0] / 255.0f, pixel[1] / 255.0f, pixel[2] / 255.0f, pixel[3] / 255.0f);
        }
        return colors;
    }

    util::RunLoop loop;
    std::unique_ptr<gfx::HeadlessBackend> backend;
    gfx::BackendScope scope;
    gfx::Context& context;
    gfx::Renderable& renderable;
    TransformParameters transform;
    EvaluatedLight light;
    RenderStaticData staticData{std::make_unique<gfx::ShaderRegistry>()};
    LineAtlas lineAtlas;
    PatternAtlas patternAtlas;
    TexturePool texturePool{256, 128};
    TaggedScheduler scheduler{Scheduler::GetBackground(), {}};
    RenderOrchestrator orchestrator{false, scheduler, std::nullopt};
    PaintParameters parameters;
    std::vector<LayerGroupBasePtr> groups;
};

const Color black = Color::black();
const Color red = Color::red();
const Color green{0, 1, 0, 1};
const Color blue{0, 0, 1, 1};

} // namespace

TEST(PaintParameters, DepthRangeIsWholeUnderTerrain) {
    EXPECT_EQ(1.0f, PaintParameters::depthRangeSizeFor(0, true));
    EXPECT_EQ(1.0f, PaintParameters::depthRangeSizeFor(20, true));
}

TEST(PaintParameters, DepthRangeNarrowsWithLayerCountWithoutTerrain) {
    const float few = PaintParameters::depthRangeSizeFor(0, false);
    const float many = PaintParameters::depthRangeSizeFor(20, false);
    EXPECT_LT(few, 1.0f);
    EXPECT_LT(many, few);
    EXPECT_FLOAT_EQ(few - many, 20 * PaintParameters::numSublayers * PaintParameters::depthEpsilon);
}

TEST(DrawableOverrides, DepthOverrideRangeIsAFractionOfTheDrawablesOwn) {
    Frame frame;
    frame.parameters.depthRangeSize = 0.5f;
    auto drawable = makeDrawable(frame.context, {-1, 1, 0.5f, red}, 0);
    drawable->setIs3D(true);

    EXPECT_EQ(gfx::DepthFunctionType::Always, drawable->resolveDepthMode(frame.parameters).func);

    drawable->setEnableDepth(true);
    drawable->setDepthMaskFor3D(gfx::DepthMaskType::ReadOnly);
    auto own = drawable->resolveDepthMode(frame.parameters);
    EXPECT_EQ(gfx::DepthFunctionType::LessEqual, own.func);
    EXPECT_EQ(gfx::DepthMaskType::ReadOnly, own.mask);
    EXPECT_EQ((Range<float>{0.0f, 0.5f}), own.range);

    drawable->setEnableDepth(false);
    drawable->setDepthModeOverride(
        gfx::DepthMode{.func = gfx::DepthFunctionType::Always, .mask = gfx::DepthMaskType::ReadWrite, .range = {1, 1}});
    const auto far = drawable->resolveDepthMode(frame.parameters);
    EXPECT_EQ(gfx::DepthFunctionType::Always, far.func);
    EXPECT_EQ(gfx::DepthMaskType::ReadWrite, far.mask);
    EXPECT_EQ((Range<float>{0.5f, 0.5f}), far.range);

    drawable->setDepthModeOverride(std::nullopt);
    EXPECT_EQ(gfx::DepthMaskType::ReadOnly, drawable->resolveDepthMode(frame.parameters).mask);
}

TEST(DrawableOverrides, ColorOffWritesNoColor) {
    Frame frame;
    auto drawable = makeDrawable(frame.context, {-1, 1, 0.5f, red}, 0);
    EXPECT_TRUE(drawable->resolveColorMode().mask.r);
    drawable->setEnableColor(false);
    const auto mode = drawable->resolveColorMode();
    EXPECT_FALSE(mode.mask.r || mode.mask.g || mode.mask.b || mode.mask.a);

    std::vector<gfx::UniqueDrawable> drawables;
    drawables.push_back(std::move(drawable));
    frame.addGroup(std::move(drawables));
    EXPECT_EQ(std::vector<Color>({black, black}), frame.draw({-0.5f, 0.5f}));
}

// The tunnel layers' stencil sequence: a quad marks the stencil with color off, and the next is drawn only inside the
// mark. The group clears the stencil before and after, so neither a mark made before it nor its own mark outlives it.
TEST(DrawableOverrides, StencilMarkedQuadMasksTheNextOne) {
    Frame frame;

    std::vector<gfx::UniqueDrawable> before;
    before.push_back(makeDrawable(frame.context, {-1, 1, 0.5f, red}, 0));
    before.back()->setEnableColor(false);
    before.back()->setStencilModeOverride(markStencil(1));
    frame.addGroup(std::move(before));

    std::vector<gfx::UniqueDrawable> masked;
    masked.push_back(makeDrawable(frame.context, {-1, 0.5f, 0.5f, red}, 0));
    masked.back()->setEnableColor(false);
    masked.back()->setStencilModeOverride(markStencil(1));
    masked.push_back(makeDrawable(frame.context, {-0.5f, 1, 0.5f, green}, 1));
    masked.back()->setStencilModeOverride(insideStencil(1));
    frame.addGroup(std::move(masked)).setClearsStencil(true);

    std::vector<gfx::UniqueDrawable> after;
    after.push_back(makeDrawable(frame.context, {-1, 1, 0.5f, blue}, 0));
    after.back()->setStencilModeOverride(insideStencil(1));
    frame.addGroup(std::move(after));

    // Only the mark: nothing. Both: green. Only the masked quad, where the earlier mark was cleared: nothing.
    EXPECT_EQ(std::vector<Color>({black, green, black}), frame.draw({-0.75f, 0.0f, 0.75f}));
}

// The tunnel layers' depth reset: drawn with depth test ALWAYS at the far end of the range, a quad puts the far plane
// back into the depth buffer, and what comes after is drawn there whatever was nearer before.
TEST(DrawableOverrides, DepthOverrideTestsAndWritesInPlaceOfTheOwnMode) {
    Frame frame;
    frame.parameters.depthRangeSize = 1.0f;
    const auto make3D = [&](const Quad& quad, gfx::DrawPriority priority) {
        auto drawable = makeDrawable(frame.context, quad, priority);
        drawable->setIs3D(true);
        drawable->setEnableDepth(true);
        return drawable;
    };

    std::vector<gfx::UniqueDrawable> drawables;
    // Near, writing depth
    drawables.push_back(make3D({-1, 0.5f, 0.25f, blue}, 0));
    // Far, but drawn over it without writing depth
    drawables.push_back(make3D({-1, 1, 0.75f, green}, 1));
    drawables.back()->setDepthModeOverride(
        gfx::DepthMode{.func = gfx::DepthFunctionType::Always, .mask = gfx::DepthMaskType::ReadOnly, .range = {0, 1}});
    // Resets the left half to the far plane, color off
    drawables.push_back(make3D({-1, 0, 0.25f, red}, 2));
    drawables.back()->setEnableColor(false);
    drawables.back()->setDepthModeOverride(
        gfx::DepthMode{.func = gfx::DepthFunctionType::Always, .mask = gfx::DepthMaskType::ReadWrite, .range = {1, 1}});
    // Far, with the drawable's own depth test
    drawables.push_back(make3D({-1, 1, 0.75f, red}, 3));
    frame.addGroup(std::move(drawables));

    EXPECT_EQ(std::vector<Color>({red, green, red}), frame.draw({-0.5f, 0.25f, 0.75f}));
}

TEST(CustomLayerRenderParameters, DepthRangeFor3D) {
    Frame frame;
    frame.parameters.depthRangeSize = 0.75f;
    const style::CustomLayerRenderParameters parameters(frame.parameters);
    EXPECT_EQ((std::array<float, 2>{0.0f, 0.75f}), parameters.depthRangeFor3D);
}

#endif
