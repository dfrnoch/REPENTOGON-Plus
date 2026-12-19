#pragma once

#include <IsaacRepentance.h>
#include "ShaderUtils.h"

namespace ANM2Utils
{
    BlendMode GetFrameBlendMode(const LayerState& layer);
    ColorMod GetFrameColor(const ANM2& anm2, const LayerState& layer, const AnimationFrame& frame, uint32_t flags);
    SourceQuad GetFrameSourceQuad(const AnimationFrame &frame, LayerState &layerState, const Vector &topLeftClamp, const Vector &bottomRightClamp, const ANM2 &anm2);
    DestinationQuad GetFrameDestinationQuad(const AnimationFrame& frame, const Vector& position, LayerState& layerState, const Vector& topLeftClamp, const Vector& bottomRightClamp, const ANM2& anm2);
}

namespace ANM2Utils
{
    /** @internal */
    namespace _detail
    {
        ColorMod get_frame_color(const ANM2& anm2, const LayerState& layer, const AnimationFrame& frame, uint32_t flags);
    }
}

inline ColorMod ANM2Utils::_detail::get_frame_color(const ANM2& anm2, const LayerState& layer, const AnimationFrame& frame, uint32_t flags)
{
    if ((flags & (uint32_t)eAnimationFlag::IGNORE_COLOR_MODIFIERS))
    {
        // does not apply anm2 color
        ColorMod color = layer._color;
        color *= frame.color;
        return color;
    }

    if (g_ColorOverrideStack.size() > 0)
    {
        return g_ColorOverrideStack.back();
    }

    ColorMod color = anm2._color;
    color *= layer._color;
    color *= frame.color;
    return color;
}

inline BlendMode ANM2Utils::GetFrameBlendMode(const LayerState& layer)
{
    return layer._blendMode;
}

inline ColorMod ANM2Utils::GetFrameColor(const ANM2& anm2, const LayerState& layer, const AnimationFrame& frame, uint32_t flags)
{
    ColorMod color = ANM2Utils::_detail::get_frame_color(anm2, layer, frame, flags);
    
    if (g_ANM2_ReflectionRendering)
    {
        color._tint[3] *= 0.5f * g_Game->_room->_waterAmount; // alpha
    }

    return color;
}

inline SourceQuad ANM2Utils::GetFrameSourceQuad(const AnimationFrame& frame, LayerState& layerState, const Vector& topLeftClamp, const Vector& bottomRightClamp, const ANM2& anm2)
{
    SourceQuad sourceQuad;
    AnimationLayer::GetSourceQuad(&sourceQuad, nullptr, frame, layerState, topLeftClamp, bottomRightClamp, anm2);
    // PORT 1.9.7.20: the game's source quad has a byte flag at +0x20 that is 1 for pixel coordinates
    // (.20 0x40ab70: mov byte ptr [esi+0x20],1; .12 0x404f60 wrote the int 0 = PIXEL). Convert it to SourceQuad's
    // REPENTOGON coordinate space, which ImageBase::Render converts back.
    sourceQuad._coordinateSpace = (*(uint8_t*)&sourceQuad._coordinateSpace != 0) ? SourceQuad::PIXEL : SourceQuad::NORMALIZED_UV;

    if (g_ANM2_GlitchRendering)
    {
        Vector pivot = Vector(
            frame.width / 2 + frame.crop.x + layerState._cropOffset.x,
            frame.height / 2 + frame.crop.y + layerState._cropOffset.y
        );

        RNG rng = RNG();
        rng.SetSeed((uint32_t)&anm2, 35);

        float randomAngle = rng.RandomInt(2) == 0 ? 90.0f : -90.0f;
        bool shouldFlipX = rng.RandomInt(2) != 0;

        sourceQuad.RotateDegrees(pivot, randomAngle);
        if (shouldFlipX)
        {
            sourceQuad.FlipX();
        }
    }

    return sourceQuad;
}

inline DestinationQuad ANM2Utils::GetFrameDestinationQuad(const AnimationFrame& frame, const Vector& position, LayerState& layerState, const Vector& topLeftClamp, const Vector& bottomRightClamp, const ANM2& anm2)
{
    // PORT 1.9.7.20: GetDestQuad (.20 0x40af70) builds a 0x70-byte quad (the 4 corners followed by one KColor per corner,
    // .20 0xa2a660; RenderFrame passes a 112-byte local). Only the corners are a DestinationQuad.
    alignas(16) uint8_t buffer[0x70];
    AnimationLayer::GetDestQuad(reinterpret_cast<DestinationQuad*>(buffer), position, frame, layerState, topLeftClamp, bottomRightClamp, anm2);
    DestinationQuad destinationQuad;
    std::memcpy(&destinationQuad, buffer, sizeof(DestinationQuad));
    return destinationQuad;
}