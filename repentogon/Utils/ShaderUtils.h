#pragma once

#include <IsaacRepentance.h>
#include <glad/glad.h>
#include <vector>

namespace ShaderUtils
{
    constexpr bool IsGLtypeCompatible(GLenum glType, uint32_t format);
    constexpr uint32_t GLtypeToFormat(GLenum glType);
    // size is expressed in number of floats
    constexpr size_t GetFormatSize(uint32_t format);
    constexpr size_t GetFormatStride(uint32_t format);
    // This method expects a descriptor with a Terminator format.
    size_t GetNumVertexAttributes(const KAGE_Graphics_VertexAttributeDescriptor* descriptor);
    // size is expressed in number of floats
    uint32_t GetVertexSize(const KAGE_Graphics_VertexAttributeDescriptor* descriptor, size_t numAttributes);
    uint32_t GetVertexStride(const KAGE_Graphics_VertexAttributeDescriptor* descriptor, size_t numAttributes);
    void ToImageVertexDescriptor(uint8_t* result, KAGE_Graphics_VertexAttributeDescriptor* descriptor, size_t numAttributes);
    bool AreVerticesEqual(const KAGE_Graphics_VertexAttributeDescriptor* desc, const KAGE_Graphics_VertexAttributeDescriptor* other, size_t numAttributes);
    bool UsesVertexDescriptor(const KAGE_Graphics_ShaderBase& shader, const KAGE_Graphics_VertexAttributeDescriptor* vertexDescriptor, size_t numAttributes);

    // PORT 1.9.7.20: the vanilla shaders are an array of Shader objects in a new order (g_VanillaShaders, see
    // KAGE_Graphics_Shader.zhl). Maps a ShaderType (1.9.7.12 order, as exposed to Lua) to its 1.9.7.20 shader.
    KAGE_Graphics_Shader* GetVanillaShader(int shaderType);

    // PORT 1.9.7.20: the vanilla ColorOffset shaders take their parameters as uniforms. Sets them on the shader the same
    // way .20 0x689ec0 does before AnimationLayer::RenderFrame submits a layer (Colorize, ColorOffset, TextureSize,
    // PixelationAmount, ClipPlane).
    void SetColorOffsetUniforms(KAGE_Graphics_ShaderBase& shader, KAGE_Graphics_ImageBase& image, const ColorMod& colorMod);
}

inline constexpr uint32_t ShaderUtils::GLtypeToFormat(GLenum glType)
{
    switch (glType)
    {
    case GL_FLOAT:
        return (uint32_t)eVertexAttributeFormat::FLOAT;
    case GL_FLOAT_VEC2:
        return (uint32_t)eVertexAttributeFormat::VEC_2;
    case GL_FLOAT_VEC3:
        return (uint32_t)eVertexAttributeFormat::VEC_3;
    case GL_FLOAT_VEC4:
        return (uint32_t)eVertexAttributeFormat::VEC_4;
    default:
        return (uint32_t)eVertexAttributeFormat::TERMINATOR;
    }
}

inline constexpr bool ShaderUtils::IsGLtypeCompatible(GLenum glType, uint32_t format)
{
    switch (format)
    {
    case (uint32_t)eVertexAttributeFormat::FLOAT:
    case 8: // unknown
        return glType == GL_FLOAT;
    case (uint32_t)eVertexAttributeFormat::VEC_2:
    case (uint32_t)eVertexAttributeFormat::TEX_COORD:
        return glType == GL_FLOAT_VEC2;
    case (uint32_t)eVertexAttributeFormat::VEC_3:
    case (uint32_t)eVertexAttributeFormat::POSITION:
        return glType == GL_FLOAT_VEC3;
    case (uint32_t)eVertexAttributeFormat::VEC_4:
    case (uint32_t)eVertexAttributeFormat::COLOR:
        return glType == GL_FLOAT_VEC4;
    default:
        return false;
    }
}

inline constexpr size_t ShaderUtils::GetFormatSize(uint32_t format)
{
    switch (format)
    {
    case (uint32_t)eVertexAttributeFormat::FLOAT:
    case 8: // unknown
        return 1;
    case (uint32_t)eVertexAttributeFormat::VEC_2:
    case (uint32_t)eVertexAttributeFormat::TEX_COORD:
        return 2;
    case (uint32_t)eVertexAttributeFormat::VEC_3:
    case (uint32_t)eVertexAttributeFormat::POSITION:
        return 3;
    case (uint32_t)eVertexAttributeFormat::VEC_4:
    case (uint32_t)eVertexAttributeFormat::COLOR:
        return 4;
    default:
        return 0;
    }
}

inline constexpr size_t ShaderUtils::GetFormatStride(uint32_t format)
{
    return ShaderUtils::GetFormatSize(format) * sizeof(float);
}

namespace ShaderUtils
{
    namespace ColorOffset
    {
        constexpr size_t POSITION_OFFSET = 0;
        constexpr size_t COLOR_OFFSET = POSITION_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::POSITION);
        constexpr size_t TEX_COORD_OFFSET = COLOR_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::COLOR);
        constexpr size_t COLORIZE_OFFSET = TEX_COORD_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::TEX_COORD);
        constexpr size_t COLOR_OFFSET_OFFSET = COLORIZE_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::VEC_4);
        constexpr size_t TEXTURE_SIZE_OFFSET = COLOR_OFFSET_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::VEC_3);
        constexpr size_t PIXELATION_AMOUNT_OFFSET = TEXTURE_SIZE_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::VEC_2);
        constexpr size_t CLIP_PANE_OFFSET = PIXELATION_AMOUNT_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::FLOAT);
        constexpr size_t VERTEX_SIZE = CLIP_PANE_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::VEC_3);
        constexpr size_t VERTEX_STRIDE = VERTEX_SIZE * sizeof(float);
        constexpr size_t NUM_ATTRIBUTES = 8;

        // The 1.9.7.12 ColorOffset vertex descriptor (.12 0xb88760), used by custom ANM2 shaders. 1.9.7.20 has no
        // equivalent (its ColorOffset shaders use uniforms), so it is rebuilt here; terminated, NUM_ATTRIBUTES entries.
        const KAGE_Graphics_VertexAttributeDescriptor* GetVertexDescriptor();
        void FillVertices(float* vertexBuffer, KAGE_Graphics_ImageBase& image, const ColorMod& colorMod);
    }

    namespace ColorOffsetChampion
    {
        constexpr size_t POSITION_OFFSET = 0;
        constexpr size_t COLOR_OFFSET = POSITION_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::POSITION);
        constexpr size_t TEX_COORD_OFFSET = COLOR_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::COLOR);
        constexpr size_t COLORIZE_OFFSET = TEX_COORD_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::TEX_COORD);
        constexpr size_t COLOR_OFFSET_OFFSET = COLORIZE_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::VEC_4);
        constexpr size_t TEXTURE_SIZE_OFFSET = COLOR_OFFSET_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::VEC_3);
        constexpr size_t PIXELATION_AMOUNT_OFFSET = TEXTURE_SIZE_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::VEC_2);
        constexpr size_t CLIP_PANE_OFFSET = PIXELATION_AMOUNT_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::FLOAT);
        constexpr size_t CHAMPION_COLOR_OFFSET = CLIP_PANE_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::VEC_3);
        constexpr size_t VERTEX_SIZE = CHAMPION_COLOR_OFFSET + ShaderUtils::GetFormatSize((uint32_t)eVertexAttributeFormat::VEC_4);
        constexpr size_t VERTEX_STRIDE = VERTEX_SIZE * sizeof(float);
        constexpr size_t NUM_ATTRIBUTES = 9;

        // The 1.9.7.12 champion ColorOffset vertex descriptor (.12 0xb88620): ColorOffset's plus ChampionColorIn.
        const KAGE_Graphics_VertexAttributeDescriptor* GetVertexDescriptor();
        void FillVertices(float* vertexBuffer, KAGE_Graphics_ImageBase& image, const ColorMod& colorMod, const ColorMod& championColor);
    }
}

inline size_t ShaderUtils::GetNumVertexAttributes(const KAGE_Graphics_VertexAttributeDescriptor *descriptor)
{
    size_t i = 0;
    unsigned int format = descriptor[i].format;
    
    while (format != 0)
    {
        ++i;
        format = descriptor[i].format;
    }
    
    return i;
}

inline uint32_t ShaderUtils::GetVertexSize(const KAGE_Graphics_VertexAttributeDescriptor* descriptor, size_t numAttributes)
{
    uint32_t stride = 0;

    for (size_t i = 0; i < numAttributes; i++)
    {
        stride += GetFormatSize(descriptor[i].format);
    }

    return stride;
}

inline uint32_t ShaderUtils::GetVertexStride(const KAGE_Graphics_VertexAttributeDescriptor* descriptor, size_t numAttributes)
{
    return GetVertexSize(descriptor, numAttributes) * sizeof(float);
}

inline void ShaderUtils::ToImageVertexDescriptor(uint8_t *result, KAGE_Graphics_VertexAttributeDescriptor *descriptor, size_t numAttributes)
{
    for (size_t i = 0; i < numAttributes; i++)
    {
        result[i] = (uint8_t)descriptor[i].format;
    }
}

inline bool ShaderUtils::AreVerticesEqual(const KAGE_Graphics_VertexAttributeDescriptor* desc, const KAGE_Graphics_VertexAttributeDescriptor* other, size_t numAttributes)
{
    for (size_t i = 0; i < numAttributes; i++)
    {
        if (desc[i] != other[i])
        {
            return false;
        }
    }

    return true;
}

inline bool ShaderUtils::UsesVertexDescriptor(const KAGE_Graphics_ShaderBase& shader, const KAGE_Graphics_VertexAttributeDescriptor* vertexDescriptor, size_t numAttributes)
{
    if (shader._numVertexAttributes != numAttributes)
    {
        return false;
    }

    return ShaderUtils::AreVerticesEqual(shader._vertexAttributes, vertexDescriptor, numAttributes);
}

inline KAGE_Graphics_Shader* ShaderUtils::GetVanillaShader(int shaderType)
{
    // ShaderType -> .20 index: the order the shader set-up .20 0x686eb0 initializes them in.
    static constexpr int8_t s_index[ShaderType::SHADER_MAX] = {
        0,  // SHADER_COLOR_OFFSET           coloroffset
        5,  // SHADER_PIXELATION             pixelation
        6,  // SHADER_BLOOM                  bloom
        8,  // SHADER_COLOR_CORRECTION       colorcorrection
        9,  // SHADER_HQ4X                   hq4x
        11, // SHADER_SHOCKWAVE              shockwave
        10, // SHADER_OLDTV                  oldtv
        18, // SHADER_WATER                  water
        12, // SHADER_HALLUCINATION          hallucination
        7,  // SHADER_COLOR_MOD              colormod
        4,  // SHADER_COLOR_OFFSET_CHAMPION  coloroffset_champion
        19, // SHADER_WATER_V2               water_v2
        13, // SHADER_BACKGROUND             background
        14, // SHADER_WATER_OVERLAY          water_overlay
        1,  // SHADER_UNK                    coloroffset_attr (new in Repentance+, takes Colorize/ColorOffset as attributes)
        2,  // SHADER_COLOR_OFFSET_DOGMA     coloroffset_dogma
        3,  // SHADER_COLOR_OFFSET_GOLD      coloroffset_gold
        15, // SHADER_DIZZY                  dizzy
        16, // SHADER_HEAT_WAVE              heat_wave
        17, // SHADER_MIRROR                 mirror
    };
    if (shaderType < 0 || shaderType >= ShaderType::SHADER_MAX)
    {
        return nullptr;
    }
    return &__ptr_g_VanillaShaders[s_index[shaderType]];
}

inline void ShaderUtils::SetColorOffsetUniforms(KAGE_Graphics_ShaderBase& shader, KAGE_Graphics_ImageBase& image, const ColorMod& colorMod)
{
    // uniform types of KAGE_Graphics_ShaderBase::SetUniform
    constexpr int FLOAT = 8, VEC_2 = 9, VEC_3 = 10, VEC_4 = 11;
    const float textureSize[2] = { (float)image.GetWidth(), (float)image.GetHeight() };
    const float pixelationAmount = g_ANM2_PixelationAmount;
    const float clipPlane[3] = { g_ANM2_ClipPaneNormal.x, g_ANM2_ClipPaneNormal.y, g_ANM2_ClipPaneThreshold };

    shader.SetUniform("Colorize", VEC_4, colorMod._colorize, 0);
    shader.SetUniform("ColorOffset", VEC_3, colorMod._offset, 0);
    shader.SetUniform("TextureSize", VEC_2, textureSize, 0);
    shader.SetUniform("PixelationAmount", FLOAT, &pixelationAmount, 0);
    shader.SetUniform("ClipPlane", VEC_3, clipPlane, 0);
}

namespace ShaderUtils
{
    namespace _detail
    {
        inline std::vector<KAGE_Graphics_VertexAttributeDescriptor> make_color_offset_descriptor(bool champion)
        {
            std::vector<KAGE_Graphics_VertexAttributeDescriptor> desc;
            desc.reserve(10);
            desc.emplace_back("Position", (uint32_t)eVertexAttributeFormat::POSITION);
            desc.emplace_back("Color", (uint32_t)eVertexAttributeFormat::COLOR);
            desc.emplace_back("TexCoord", (uint32_t)eVertexAttributeFormat::TEX_COORD);
            desc.emplace_back("ColorizeIn", (uint32_t)eVertexAttributeFormat::VEC_4);
            desc.emplace_back("ColorOffsetIn", (uint32_t)eVertexAttributeFormat::VEC_3);
            desc.emplace_back("TextureSize", (uint32_t)eVertexAttributeFormat::VEC_2);
            desc.emplace_back("PixelationAmount", (uint32_t)eVertexAttributeFormat::FLOAT);
            desc.emplace_back("ClipPlane", (uint32_t)eVertexAttributeFormat::VEC_3);
            if (champion)
            {
                desc.emplace_back("ChampionColorIn", (uint32_t)eVertexAttributeFormat::VEC_4);
            }
            desc.emplace_back(); // terminator
            return desc;
        }
    }
}

inline const KAGE_Graphics_VertexAttributeDescriptor* ShaderUtils::ColorOffset::GetVertexDescriptor()
{
    static const std::vector<KAGE_Graphics_VertexAttributeDescriptor> s_descriptor = _detail::make_color_offset_descriptor(false);
    return s_descriptor.data();
}

inline const KAGE_Graphics_VertexAttributeDescriptor* ShaderUtils::ColorOffsetChampion::GetVertexDescriptor()
{
    static const std::vector<KAGE_Graphics_VertexAttributeDescriptor> s_descriptor = _detail::make_color_offset_descriptor(true);
    return s_descriptor.data();
}

inline void ShaderUtils::ColorOffset::FillVertices(float* vertexBuffer, KAGE_Graphics_ImageBase& image, const ColorMod& colorMod)
{
    assert(vertexBuffer != nullptr);

    float width = (float)image.GetPaddedWidth();
    float height = (float)image.GetPaddedHeight();
    float pixelationAmount = g_ANM2_PixelationAmount;
    Vector clipPaneNormal = g_ANM2_ClipPaneNormal;
    float clipPaneThreshold = g_ANM2_ClipPaneThreshold;

    // for each vertex of the quad
    for (int i = 0; i < 4; i++)
    {
        // vec4 ColorizeIn
        vertexBuffer[COLORIZE_OFFSET + 0] = colorMod._colorize[0];
        vertexBuffer[COLORIZE_OFFSET + 1] = colorMod._colorize[1];
        vertexBuffer[COLORIZE_OFFSET + 2] = colorMod._colorize[2];
        vertexBuffer[COLORIZE_OFFSET + 3] = colorMod._colorize[3];

        // vec3 ColorOffsetIn
        vertexBuffer[COLOR_OFFSET_OFFSET + 0] = colorMod._offset[0];
        vertexBuffer[COLOR_OFFSET_OFFSET + 1] = colorMod._offset[1];
        vertexBuffer[COLOR_OFFSET_OFFSET + 2] = colorMod._offset[2];

        // vec2 TextureSize
        vertexBuffer[TEXTURE_SIZE_OFFSET + 0] = width;
        vertexBuffer[TEXTURE_SIZE_OFFSET + 1] = height;

        // float PixelationAmount
        vertexBuffer[PIXELATION_AMOUNT_OFFSET + 0] = pixelationAmount;

        // vec3 ClipPane
        vertexBuffer[CLIP_PANE_OFFSET + 0] = clipPaneNormal.x;
        vertexBuffer[CLIP_PANE_OFFSET + 1] = clipPaneNormal.y;
        vertexBuffer[CLIP_PANE_OFFSET + 2] = clipPaneThreshold;

        vertexBuffer += VERTEX_SIZE;
    }
}

inline void ShaderUtils::ColorOffsetChampion::FillVertices(float* vertexBuffer, KAGE_Graphics_ImageBase& image, const ColorMod& colorMod, const ColorMod& championColor)
{
    assert(vertexBuffer != nullptr);

    float width = (float)image.GetPaddedWidth();
    float height = (float)image.GetPaddedHeight();
    float pixelationAmount = g_ANM2_PixelationAmount;
    Vector clipPaneNormal = g_ANM2_ClipPaneNormal;
    float clipPaneThreshold = g_ANM2_ClipPaneThreshold;

    // for each vertex of the quad
    for (int i = 0; i < 4; i++)
    {
        // vec4 ColorizeIn
        vertexBuffer[COLORIZE_OFFSET + 0] = colorMod._colorize[0];
        vertexBuffer[COLORIZE_OFFSET + 1] = colorMod._colorize[1];
        vertexBuffer[COLORIZE_OFFSET + 2] = colorMod._colorize[2];
        vertexBuffer[COLORIZE_OFFSET + 3] = colorMod._colorize[3];

        // vec3 ColorOffsetIn
        vertexBuffer[COLOR_OFFSET_OFFSET + 0] = colorMod._offset[0];
        vertexBuffer[COLOR_OFFSET_OFFSET + 1] = colorMod._offset[1];
        vertexBuffer[COLOR_OFFSET_OFFSET + 2] = colorMod._offset[2];

        // vec2 TextureSize
        vertexBuffer[TEXTURE_SIZE_OFFSET + 0] = width;
        vertexBuffer[TEXTURE_SIZE_OFFSET + 1] = height;

        // float PixelationAmount
        vertexBuffer[PIXELATION_AMOUNT_OFFSET + 0] = pixelationAmount;

        // vec3 ClipPane
        vertexBuffer[CLIP_PANE_OFFSET + 0] = clipPaneNormal.x;
        vertexBuffer[CLIP_PANE_OFFSET + 1] = clipPaneNormal.y;
        vertexBuffer[CLIP_PANE_OFFSET + 2] = clipPaneThreshold;

        // vec4 ChampionColorIn
        vertexBuffer[CHAMPION_COLOR_OFFSET + 0] = championColor._tint[0];
        vertexBuffer[CHAMPION_COLOR_OFFSET + 1] = championColor._tint[1];
        vertexBuffer[CHAMPION_COLOR_OFFSET + 2] = championColor._tint[2];
        vertexBuffer[CHAMPION_COLOR_OFFSET + 3] = championColor._tint[3];

        vertexBuffer += VERTEX_SIZE;
    }
}