#include <mln/shaders/gl/shader_program_gl.hpp>

#include <mln/gl/defines.hpp>
#include <mln/gl/types.hpp>
#include <mln/gl/vertex_attribute_gl.hpp>
#include <mln/platform/gl_functions.hpp>
#include <mln/shaders/program_parameters.hpp>
#include <mln/shaders/shader_manifest.hpp>

#include <algorithm>
#include <cstring>
#include <utility>

namespace mln {
namespace gl {

namespace {

gfx::AttributeDataType mapType(platform::GLenum attrType) {
    using T = gfx::AttributeDataType;
    switch (attrType) {
        case GL_FLOAT:
            return T::Float;
        case GL_FLOAT_VEC2:
            return T::Float2;
        case GL_FLOAT_VEC3:
            return T::Float3;
        case GL_FLOAT_VEC4:
            return T::Float4;
        case GL_FLOAT_MAT2:
            return T::Float4; // does that work ?
        case GL_FLOAT_MAT3:
        case GL_FLOAT_MAT4:
            return T::Float4;
        case GL_INT:
            return T::Int;
        case GL_INT_VEC2:
            return T::Int2;
        case GL_INT_VEC3:
            return T::Int3;
        case GL_INT_VEC4:
            return T::Int4;
        case GL_UNSIGNED_INT:
            return T::UInt;
        // ES3 stuff that isn't defined yet:
        // case GL_FLOAT_MAT2x3:
        // case GL_FLOAT_MAT2x4:
        // case GL_FLOAT_MAT3x2:
        // case GL_FLOAT_MAT3x4:
        // case GL_FLOAT_MAT4x2:
        // case GL_FLOAT_MAT4x3:       return T::Invalid;
        // case GL_UNSIGNED_INT_VEC2:  return T::UInt2;
        // case GL_UNSIGNED_INT_VEC3:  return T::UInt3;
        // case GL_UNSIGNED_INT_VEC4:  return T::UInt4;
        // case GL_DOUBLE:             return T::Float;
        // case GL_DOUBLE_VEC2:        return T::Float2;
        // case GL_DOUBLE_VEC3:        return T::Float3;
        // case GL_DOUBLE_VEC4:        return T::Float4;
        // case GL_DOUBLE_MAT2:        return T::Float4;
        // case GL_DOUBLE_MAT3:
        // case GL_DOUBLE_MAT4:
        // case GL_DOUBLE_MAT2x3:
        // case GL_DOUBLE_MAT2x4:
        // case GL_DOUBLE_MAT3x2:
        // case GL_DOUBLE_MAT3x4:
        // case GL_DOUBLE_MAT4x2:
        // case GL_DOUBLE_MAT4x3:
        default:
            return T::Invalid;
    }
}

using namespace platform;

void addAttr(VertexAttributeArrayGL& attrs, const size_t id, GLint index, GLsizei length, GLint count, GLenum glType) {
    const auto elementType = mapType(glType);
    if (elementType != gfx::AttributeDataType::Invalid && length > 0) {
        if (const auto& newAttr = attrs.set(id, index, elementType, count)) {
            const auto& glAttr = static_cast<VertexAttributeGL*>(newAttr.get());
            glAttr->setGLType(glType);
        }
    }
}

} // namespace

struct ShaderProgramGL::PendingLink {
    UniqueShader vertShader;
    UniqueShader fragShader;
    shaders::BuiltIn programType;
    std::string additionalDefines;
    std::vector<shaders::TextureInfo> texturesInfo;
    std::vector<shaders::AttributeInfo> attributesInfo;
    std::vector<shaders::AttributeInfo> instanceAttributesInfo;
};

ShaderProgramGL::ShaderProgramGL(UniqueProgram&& glProgram_)
    : ShaderProgramBase(),
      glProgram(std::move(glProgram_)) {}

ShaderProgramGL::ShaderProgramGL(UniqueProgram&& program,
                                 VertexAttributeArrayGL&& attributes_,
                                 SamplerLocationArray&& samplerLocations_)
    : ShaderProgramBase(),
      glProgram(std::move(program)),
      vertexAttributes(std::move(attributes_)),
      samplerLocations(std::move(samplerLocations_)) {}

// Only the base subobject of `other` is moved before its members are.
// NOLINTBEGIN(bugprone-use-after-move)
ShaderProgramGL::ShaderProgramGL(ShaderProgramGL&& other)
    : ShaderProgramBase(std::forward<ShaderProgramBase&&>(other)),
      glProgram(std::move(other.glProgram)),
      vertexAttributes(std::move(other.vertexAttributes)),
      instanceAttributes(std::move(other.instanceAttributes)),
      samplerLocations(std::move(other.samplerLocations)),
      uniformBlocks(std::move(other.uniformBlocks)),
      pendingLink(std::move(other.pendingLink)),
      linkFailed(other.linkFailed) {}
// NOLINTEND(bugprone-use-after-move)

ShaderProgramGL::~ShaderProgramGL() noexcept = default;

bool ShaderProgramGL::isDeferrable(const shaders::BuiltIn programType) noexcept {
    using B = shaders::BuiltIn;
    switch (programType) {
        case B::BackgroundShader:
        case B::BackgroundPatternShader:
        case B::CircleShader:
        case B::FillShader:
        case B::FillOutlineShader:
        case B::FillPatternShader:
        case B::FillOutlinePatternShader:
        case B::FillOutlineTriangulatedShader:
        case B::FillExtrusionShader:
        case B::FillExtrusionInstancedShader:
        case B::FillExtrusionPatternShader:
        case B::FillExtrusionPatternInstancedShader:
        case B::LineShader:
        case B::LineGradientShader:
        case B::LinePatternShader:
        case B::LineSDFShader:
        case B::LineGradientSDFShader:
        case B::RasterShader:
        case B::HillshadeShader:
        case B::ColorReliefShader:
        case B::SymbolIconShader:
        case B::SymbolSDFShader:
        case B::SymbolTextAndIconShader:
        case B::GlobeSkyShader:
        case B::SkyShader:
        case B::ObjectShader:
        case B::ObjectOpaqueShader:
        case B::LandmarkShader:
        case B::LandmarkGlowShader:
        case B::DeckShader:
        case B::TunnelShader:
        case B::VehiclePuckShader:
        case B::LocationIndicatorShader:
        case B::LocationIndicatorTexturedShader:
            return true;
        default:
            return false;
    }
}

namespace {

void reflectProgram(Context& context,
                    ProgramID program,
                    const std::vector<shaders::UniformBlockInfo>& uniformBlocksInfo,
                    const std::vector<shaders::TextureInfo>& texturesInfo,
                    const std::vector<shaders::AttributeInfo>& attributesInfo,
                    const std::vector<shaders::AttributeInfo>& instanceAttributesInfo,
                    VertexAttributeArrayGL& attrs,
                    VertexAttributeArrayGL& instanceAttrs,
                    ShaderProgramGL::SamplerLocationArray& samplerLocations) {
    for (const auto& blockInfo : uniformBlocksInfo) {
        // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
        const GLuint index = MBGL_CHECK_ERROR(glGetUniformBlockIndex(program, blockInfo.name.data()));
        if (index == GL_INVALID_INDEX) {
            // Declared for the program but not referenced by this variant of it.
            continue;
        }
        GLint size = 0;
        MBGL_CHECK_ERROR(glGetActiveUniformBlockiv(program, index, GL_UNIFORM_BLOCK_DATA_SIZE, &size));
        assert(size > 0);
        GLint binding = static_cast<GLint>(blockInfo.binding);
        MBGL_CHECK_ERROR(glUniformBlockBinding(program, index, binding));
    }

    samplerLocations = {};
    for (const auto& textureInfo : texturesInfo) {
        // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
        GLint location = MBGL_CHECK_ERROR(glGetUniformLocation(program, textureInfo.name.data()));
        // A sampler the compiler found unused has no location; its texture is left unbound
        if (location != -1) {
            samplerLocations[textureInfo.id] = location;
            // Each sampler on a unit of its own, the one DrawableGL binds its texture to
            context.program = program;
            MBGL_CHECK_ERROR(glUniform1i(location, static_cast<GLint>(textureInfo.id)));
        }
    }

    attrs = {};
    instanceAttrs = {};
    GLint count = 0;
    GLint maxLength = 0;
    MBGL_CHECK_ERROR(glGetProgramiv(program, GL_ACTIVE_ATTRIBUTES, &count));
    MBGL_CHECK_ERROR(glGetProgramiv(program, GL_ACTIVE_ATTRIBUTE_MAX_LENGTH, &maxLength));
    auto name = std::vector<GLchar>(maxLength);
    for (GLint index = 0; index < count; ++index) {
        GLsizei length = 0; // "number of characters actually written in name (excluding the null terminator)"
        GLint size = 0;     // "size of the attribute variable, in units of the type returned in type"
        GLenum glType = 0;
        MBGL_CHECK_ERROR(glGetActiveAttrib(program, index, maxLength, &length, &size, &glType, name.data()));
        if (!strncmp(name.data(), "gl_", 3)) { // Is there a better way to detect built-in attributes?
            continue;
        }
        const GLint location = MBGL_CHECK_ERROR(glGetAttribLocation(program, name.data()));
        assert(attributesInfo[location].name == std::string_view(name.data()));
        const bool perInstance = std::ranges::any_of(instanceAttributesInfo, [&](const auto& info) {
            return info.name == std::string_view(name.data());
        });
        addAttr(perInstance ? instanceAttrs : attrs, attributesInfo[location].id, location, length, size, glType);
    }
}

} // namespace

bool ShaderProgramGL::isReady(Context& context) const {
    if (!pendingLink) {
        return !linkFailed;
    }
    if (!context.isProgramLinkComplete(glProgram)) {
        context.markProgramPending();
        return false;
    }
    finalizeLink(context);
    return !linkFailed;
}

void ShaderProgramGL::finalizeLink(Context& context) const {
    auto pending = std::move(pendingLink);
    try {
        context.verifyShaderCompilation(pending->vertShader);
        context.verifyShaderCompilation(pending->fragShader);
        context.verifyProgramLinkage(glProgram);
        context.getObserver().onPostCompileShader(
            pending->programType, gfx::Backend::Type::OpenGL, pending->additionalDefines);
        reflectProgram(context,
                       glProgram,
                       uniformBlocks,
                       pending->texturesInfo,
                       pending->attributesInfo,
                       pending->instanceAttributesInfo,
                       vertexAttributes,
                       instanceAttributes,
                       samplerLocations);
    } catch (const std::exception&) {
        linkFailed = true;
        context.getObserver().onShaderCompileFailed(
            pending->programType, gfx::Backend::Type::OpenGL, pending->additionalDefines);
        throw;
    }
}

std::optional<size_t> ShaderProgramGL::getSamplerLocation(const size_t id) const {
    return (id < samplerLocations.size()) ? samplerLocations[id] : std::nullopt;
}

std::shared_ptr<ShaderProgramGL> ShaderProgramGL::create(
    Context& context,
    const ProgramParameters& programParameters,
    const std::string_view firstAttribName,
    const std::vector<shaders::UniformBlockInfo>& uniformBlocksInfo,
    const std::vector<shaders::TextureInfo>& texturesInfo,
    const std::vector<shaders::AttributeInfo>& attributesInfo,
    const std::string& vertexSource,
    const std::string& fragmentSource,
    const std::string& additionalDefines,
    const std::vector<shaders::AttributeInfo>& instanceAttributesInfo) noexcept(false) {
    try {
        context.getObserver().onPreCompileShader(
            programParameters.getProgramType(), gfx::Backend::Type::OpenGL, additionalDefines);

        const std::initializer_list<const char*> vertSources = {
            "#version 300 es\n",
            programParameters.getDefinesString().c_str(),
            additionalDefines.c_str(),
            shaders::ShaderSource<shaders::BuiltIn::Prelude, gfx::Backend::Type::OpenGL>::vertex,
            vertexSource.c_str()};
        const std::initializer_list<const char*> fragSources = {
            "#version 300 es\n",
            programParameters.getDefinesString().c_str(),
            additionalDefines.c_str(),
            shaders::ShaderSource<shaders::BuiltIn::Prelude, gfx::Backend::Type::OpenGL>::fragment,
            fragmentSource.c_str()};

        const bool defer = context.supportsParallelShaderCompile() && context.isParallelShaderCompileAllowed() &&
                           isDeferrable(programParameters.getProgramType());

        if (defer) {
            auto vertProg = context.createShaderDeferred(ShaderType::Vertex, vertSources);
            auto fragProg = context.createShaderDeferred(ShaderType::Fragment, fragSources);
            // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
            auto program = context.createProgramDeferred(vertProg, fragProg, firstAttribName.data());

            auto shader = std::make_shared<ShaderProgramGL>(std::move(program));
            shader->uniformBlocks = uniformBlocksInfo;
            // Mark declared texture slots so tweakers route atlases before link reflection runs.
            for (const auto& textureInfo : texturesInfo) {
                shader->samplerLocations[textureInfo.id] = 0;
            }
            shader->pendingLink = std::make_unique<PendingLink>(PendingLink{
                .vertShader = std::move(vertProg),
                .fragShader = std::move(fragProg),
                .programType = programParameters.getProgramType(),
                .additionalDefines = additionalDefines,
                .texturesInfo = texturesInfo,
                .attributesInfo = attributesInfo,
                .instanceAttributesInfo = instanceAttributesInfo,
            });
            return shader;
        }

        auto vertProg = context.createShader(ShaderType::Vertex, vertSources);
        auto fragProg = context.createShader(ShaderType::Fragment, fragSources);
        // The shader info names view string literals or std::strings, so data() is null-terminated.
        // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
        auto program = context.createProgram(vertProg, fragProg, firstAttribName.data());

        context.getObserver().onPostCompileShader(
            programParameters.getProgramType(), gfx::Backend::Type::OpenGL, additionalDefines);

        VertexAttributeArrayGL attrs;
        VertexAttributeArrayGL instanceAttrs;
        SamplerLocationArray samplerLocations;
        reflectProgram(context,
                       program,
                       uniformBlocksInfo,
                       texturesInfo,
                       attributesInfo,
                       instanceAttributesInfo,
                       attrs,
                       instanceAttrs,
                       samplerLocations);

        auto shader = std::make_shared<ShaderProgramGL>(
            std::move(program), std::move(attrs), std::move(samplerLocations));
        shader->instanceAttributes = std::move(instanceAttrs);
        shader->uniformBlocks = uniformBlocksInfo;
        return shader;
    } catch (const std::exception&) {
        context.getObserver().onShaderCompileFailed(
            programParameters.getProgramType(), gfx::Backend::Type::OpenGL, additionalDefines);
        std::rethrow_exception(std::current_exception());
    }
}

} // namespace gl
} // namespace mln
