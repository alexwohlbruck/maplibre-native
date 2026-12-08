#if MLN_RENDER_BACKEND_OPENGL
#include <mln/test/util.hpp>

#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/headless_frontend.hpp>
#include <mln/gl/context.hpp>
#include <mln/style/layers/custom_layer.hpp>
#include <mln/gl/defines.hpp>
#include <mln/gl/renderable_resource.hpp>
#include <mln/map/map.hpp>
#include <mln/map/map_options.hpp>
#include <mln/platform/gl_functions.hpp>
#include <mln/renderer/renderer.hpp>
#include <mln/shaders/gl/fill.hpp>
#include <mln/shaders/gl/shader_program_gl.hpp>
#include <mln/shaders/program_parameters.hpp>
#include <mln/storage/resource_options.hpp>
#include <mln/style/layers/background_layer.hpp>
#include <mln/style/layers/fill_layer.hpp>
#include <mln/style/style.hpp>
#include <mln/util/io.hpp>
#include <mln/util/mat4.hpp>
#include <mln/util/run_loop.hpp>

using namespace mln;
using namespace mln::style;
using namespace mln::platform;

static const GLchar* vertexShaderSource = R"MBGL_SHADER(
#ifdef GL_ES
precision mediump float;
#endif
attribute vec2 a_pos;
void main() {
    gl_Position = vec4(a_pos, 0, 1);
}
)MBGL_SHADER";

static const GLchar* fragmentShaderSource = R"MBGL_SHADER(
#ifdef GL_ES
precision mediump float;
#endif
void main() {
    gl_FragColor = vec4(0, 1, 0, 1);
}
)MBGL_SHADER";

struct Shader {
    Shader(const GLchar* vertex, const GLchar* fragment) {
        program = MBGL_CHECK_ERROR(glCreateProgram());
        vertexShader = MBGL_CHECK_ERROR(glCreateShader(GL_VERTEX_SHADER));
        fragmentShader = MBGL_CHECK_ERROR(glCreateShader(GL_FRAGMENT_SHADER));
        MBGL_CHECK_ERROR(glShaderSource(vertexShader, 1, &vertex, nullptr));
        MBGL_CHECK_ERROR(glCompileShader(vertexShader));
        MBGL_CHECK_ERROR(glAttachShader(program, vertexShader));
        MBGL_CHECK_ERROR(glShaderSource(fragmentShader, 1, &fragment, nullptr));
        MBGL_CHECK_ERROR(glCompileShader(fragmentShader));
        MBGL_CHECK_ERROR(glAttachShader(program, fragmentShader));
        MBGL_CHECK_ERROR(glLinkProgram(program));
        a_pos = MBGL_CHECK_ERROR(glGetAttribLocation(program, "a_pos"));
    }

    ~Shader() {
        MBGL_CHECK_ERROR(glDetachShader(program, vertexShader));
        MBGL_CHECK_ERROR(glDetachShader(program, fragmentShader));
        MBGL_CHECK_ERROR(glDeleteShader(vertexShader));
        MBGL_CHECK_ERROR(glDeleteShader(fragmentShader));
        MBGL_CHECK_ERROR(glDeleteProgram(program));
    }

    GLuint program = 0;
    GLuint vertexShader = 0;
    GLuint fragmentShader = 0;
    GLuint a_pos = 0;
};

struct Buffer {
    Buffer(std::vector<GLfloat> data) {
        MBGL_CHECK_ERROR(glGenBuffers(1, &buffer));
        MBGL_CHECK_ERROR(glBindBuffer(GL_ARRAY_BUFFER, buffer));
        MBGL_CHECK_ERROR(glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(GLfloat), data.data(), GL_STATIC_DRAW));
    }

    ~Buffer() { MBGL_CHECK_ERROR(glDeleteBuffers(1, &buffer)); }

    GLuint buffer = 0;
};

TEST(GLContextMode, Shared) {
    if (gfx::Backend::GetType() != gfx::Backend::Type::OpenGL) {
        return;
    }

    util::RunLoop loop;

    HeadlessFrontend frontend{1, gfx::HeadlessBackend::SwapBehaviour::NoFlush, gfx::ContextMode::Shared};

    Map map(frontend,
            MapObserver::nullObserver(),
            MapOptions().withMapMode(MapMode::Static).withSize(frontend.getSize()),
            ResourceOptions().withCachePath(":memory:").withAssetPath("test/fixtures/api/assets"));
    map.getStyle().loadJSON(util::read_file("test/fixtures/api/water.json"));
    map.jumpTo(CameraOptions().withCenter(LatLng{37.8, -122.5}).withZoom(10.0));

    // Set transparent background layer.
    auto layer = map.getStyle().getLayer("background");
    ASSERT_STREQ("background", layer->getTypeInfo()->type);
    static_cast<BackgroundLayer*>(layer)->setBackgroundColor({{1.0f, 0.0f, 0.0f, 0.5f}});

    {
        // Custom rendering outside of GL Native render loop.
        gfx::BackendScope scope{*frontend.getBackend()};
        frontend.getBackend()->getDefaultRenderable().getResource<gl::RenderableResource>().bind();

        Shader paintShader(vertexShaderSource, fragmentShaderSource);
        Buffer triangleBuffer({0, 0.5, 0.5, -0.5, -0.5, -0.5});
        MBGL_CHECK_ERROR(glUseProgram(paintShader.program));
        MBGL_CHECK_ERROR(glBindBuffer(GL_ARRAY_BUFFER, triangleBuffer.buffer));
        MBGL_CHECK_ERROR(glEnableVertexAttribArray(paintShader.a_pos));
        MBGL_CHECK_ERROR(glVertexAttribPointer(paintShader.a_pos, 2, GL_FLOAT, GL_FALSE, 0, nullptr));
        MBGL_CHECK_ERROR(glDrawArrays(GL_TRIANGLE_STRIP, 0, 3));

        frontend.getRenderer()->reduceMemoryUse();
        ASSERT_TRUE(static_cast<gl::Context&>(frontend.getBackend()->getContext()).empty());
    }

    test::checkImage("test/fixtures/shared_context", frontend.render(map).image, 0.5, 0.1);
}

TEST(GLParallelShaderCompile, DefersScreenLayersAndFinalizesWhenComplete) {
    if (gfx::Backend::GetType() != gfx::Backend::Type::OpenGL) {
        return;
    }

    EXPECT_TRUE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::FillShader));
    EXPECT_TRUE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::LineShader));
    EXPECT_TRUE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::SymbolSDFShader));
    EXPECT_TRUE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::ObjectShader));
    EXPECT_TRUE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::LandmarkShader));
    EXPECT_TRUE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::DeckShader));

    EXPECT_FALSE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::ClippingMaskProgram));
    EXPECT_FALSE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::TerrainShader));
    EXPECT_FALSE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::TerrainDepthShader));
    EXPECT_FALSE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::ShadingCastShader));
    EXPECT_FALSE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::HillshadePrepareShader));
    EXPECT_FALSE(gl::ShaderProgramGL::isDeferrable(shaders::BuiltIn::ObjectCastShader));

    util::RunLoop loop;
    HeadlessFrontend frontend({64, 64}, 1.0f);
    gfx::BackendScope scope{*frontend.getBackend()};
    auto& glContext = static_cast<gl::Context&>(frontend.getBackend()->getContext());

    using FillSource = shaders::ShaderSource<shaders::BuiltIn::FillShader, gfx::Backend::Type::OpenGL>;
    using FillInfo = shaders::ShaderInfo<shaders::BuiltIn::FillShader, gfx::Backend::Type::OpenGL>;
    const auto fillParams = ProgramParameters(1.0f, false).withProgramType(shaders::BuiltIn::FillShader);

    // Static mode (parallel compile disallowed) always links synchronously.
    glContext.setParallelShaderCompileAllowed(false);
    auto syncShader = gl::ShaderProgramGL::create(glContext,
                                                  fillParams,
                                                  "a_pos",
                                                  FillInfo::uniformBlocks,
                                                  FillInfo::textures,
                                                  FillInfo::attributes,
                                                  FillSource::vertex,
                                                  FillSource::fragment);
    ASSERT_TRUE(syncShader);
    EXPECT_FALSE(syncShader->isPending());
    EXPECT_TRUE(syncShader->isReady(glContext));

    // Continuous mode defers when the driver advertises GL_KHR_parallel_shader_compile.
    glContext.setParallelShaderCompileAllowed(true);
    glContext.resetProgramsPending();
    auto maybeDeferred = gl::ShaderProgramGL::create(glContext,
                                                     fillParams,
                                                     "a_pos",
                                                     FillInfo::uniformBlocks,
                                                     FillInfo::textures,
                                                     FillInfo::attributes,
                                                     FillSource::vertex,
                                                     FillSource::fragment);
    ASSERT_TRUE(maybeDeferred);
    EXPECT_EQ(maybeDeferred->isPending(), glContext.supportsParallelShaderCompile());

    // Poll until link completes and verify attributes are reflected.
    for (int i = 0; i < 1000 && !maybeDeferred->isReady(glContext); ++i) {
        glContext.finish();
    }
    EXPECT_TRUE(maybeDeferred->isReady(glContext));
    EXPECT_FALSE(maybeDeferred->isPending());
    EXPECT_NE(maybeDeferred->getVertexAttributes().get(FillInfo::attributes[0].id), nullptr);
}

#endif
