#pragma once

#include <mln/gl/context.hpp>
#include <mln/gl/vertex_attribute_gl.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/shaders/gl/shader_info.hpp>

#include <memory>
#include <unordered_map>

namespace mln {

class ProgramParameters;

namespace gl {

class ShaderProgramGL final : public gfx::ShaderProgramBase {
public:
    using SamplerLocationArray = std::array<std::optional<size_t>, shaders::maxTextureCountPerShader>;

    ShaderProgramGL(UniqueProgram&& glProgram_);
    ShaderProgramGL(UniqueProgram&&, VertexAttributeArrayGL&& attributes, SamplerLocationArray&& samplerLocations);
    ShaderProgramGL(ShaderProgramGL&& other);
    ~ShaderProgramGL() noexcept override;

    static constexpr std::string_view Name{"GenericGLShader"};
    const std::string_view typeName() const noexcept override { return Name; }

    static std::shared_ptr<ShaderProgramGL> create(Context&,
                                                   const ProgramParameters& programParameters,
                                                   const std::string_view firstAttribName,
                                                   const std::vector<shaders::UniformBlockInfo>& uniformBlocksInfo,
                                                   const std::vector<shaders::TextureInfo>& texturesInfo,
                                                   const std::vector<shaders::AttributeInfo>& attributesInfo,
                                                   const std::string& vertexSource,
                                                   const std::string& fragmentSource,
                                                   const std::string& additionalDefines = "",
                                                   const std::vector<shaders::AttributeInfo>& instanceAttributesInfo =
                                                       {}) noexcept(false);

    static bool isDeferrable(shaders::BuiltIn) noexcept;

    /// True once the program has finished linking and its bindings/attributes are reflected.
    /// While a deferred link is still in flight, marks `context.markProgramPending()` and returns false.
    bool isReady(Context& context) const;
    bool isPending() const noexcept { return pendingLink != nullptr; }

    std::optional<size_t> getSamplerLocation(const size_t id) const override;

    /// The uniform blocks the shader declares; every block's binding point must
    /// have a buffer bound when a draw call is issued.
    const std::vector<shaders::UniformBlockInfo>& getUniformBlocks() const { return uniformBlocks; }

    const gfx::VertexAttributeArray& getVertexAttributes() const override { return vertexAttributes; }

    const gfx::VertexAttributeArray& getInstanceAttributes() const override { return instanceAttributes; }

    ProgramID getGLProgramID() const { return glProgram; }

protected:
    struct PendingLink;
    void finalizeLink(Context& context) const;

    UniqueProgram glProgram;

    mutable VertexAttributeArrayGL vertexAttributes;
    mutable VertexAttributeArrayGL instanceAttributes;
    mutable SamplerLocationArray samplerLocations;
    std::vector<shaders::UniformBlockInfo> uniformBlocks;
    mutable std::unique_ptr<PendingLink> pendingLink;
    mutable bool linkFailed = false;
};

} // namespace gl
} // namespace mln
