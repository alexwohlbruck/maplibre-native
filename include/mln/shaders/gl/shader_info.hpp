#pragma once

#include <mln/shaders/shader_source.hpp>

#include <vector>
#include <string>

namespace mln {
namespace shaders {

struct UniformBlockInfo {
    UniformBlockInfo(std::string_view name, std::size_t id);
    std::string_view name;
    std::size_t id;
    std::size_t binding;
};

struct AttributeInfo {
    AttributeInfo(std::string_view name, std::size_t id);
    std::string_view name;
    std::size_t id;
};

struct TextureInfo {
    TextureInfo(std::string_view name, std::size_t id);
    std::string_view name;
    std::size_t id;
};

template <BuiltIn T, gfx::Backend::Type>
struct ShaderInfo;

template <>
struct ShaderInfo<BuiltIn::BackgroundShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::BackgroundPatternShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::CircleShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::CollisionBoxShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::CollisionCircleShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::DebugShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::GlobeDepthShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::FillShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::FillOutlineShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::FillPatternShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::FillOutlinePatternShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::FillOutlineTriangulatedShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::FillExtrusionShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::FillExtrusionPatternShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::HeatmapShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::HeatmapTextureShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::HillshadePrepareShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::HillshadeShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::ColorReliefShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LineGradientShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LinePatternShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LineSDFShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LineGradientSDFShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LineShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LocationIndicatorShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LocationIndicatorTexturedShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::RasterShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::SymbolIconShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::SymbolSDFShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::SymbolTextAndIconShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::TerrainShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::TerrainDepthShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::TunnelShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::DeckShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::DeckCastShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::ShadingCastShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::ShadingBlurShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::ShadingGroundShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::SkyShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::GlobeSkyShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::ObjectCastShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<AttributeInfo> instanceAttributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LandmarkShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<AttributeInfo> instanceAttributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LandmarkCastShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<AttributeInfo> instanceAttributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LandmarkGlowShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<AttributeInfo> instanceAttributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::LightPoolShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<AttributeInfo> instanceAttributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::Mesh3DShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::VehiclePuckShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::ObjectShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    /// Attributes that advance once per instance rather than per vertex
    static const std::vector<AttributeInfo> instanceAttributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

template <>
struct ShaderInfo<BuiltIn::ObjectOpaqueShader, gfx::Backend::Type::OpenGL> {
    static const std::vector<AttributeInfo> attributes;
    static const std::vector<AttributeInfo> instanceAttributes;
    static const std::vector<UniformBlockInfo> uniformBlocks;
    static const std::vector<TextureInfo> textures;
};

} // namespace shaders
} // namespace mln
