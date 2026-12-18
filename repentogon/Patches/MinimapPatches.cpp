#include "MinimapPatches.h"

#include "IsaacRepentance.h"
#include "ASMDefinition.h"
#include "ASMPatcher.hpp"
#include "Log.h"

/**
 * This patch properly sets the shader to ColorOffset right before the minimap image is rendered.
 * Currently we patch right after the border is rendered, but any place before the image render is valid.
 * 
 * The issue stems from the fact that the question mark render does not set the shader prior to the
 * image render. This ends up not being a problem in vanilla because AnimationLayer::RenderFrame ends up leaving
 * the last used shader as the currently set shader as a side effect.
 * 
 * However due to the changes made to RenderFrame, which aims to make the function side effect free,
 * besides queuing render operations, this causes issues if the shader does not end up being ColorOffset.
 */

// 1.9.7.20: DISABLED, unported: KAGE's graphics state/batching was rewritten after 1.9.7.12. The "current shader"
// global this patch writes (g_KAGE_Graphics_Manager._shader, .12 0xbae1a8) is no longer used that way in .20
// (e.g. EntityList::Render's `mov [shader], 0; call apply_frame_images` became `push 1; mov ecx, 0xc9f950; call 0xa32c60`,
// and shader/blend state now lives in the new RenderBatch objects). The .20 call site would be 0x9a5ddb
// (`e8????????807c24??0074??8bbf`, border render right before the minimap image `call esi`), but writing the old
// field could corrupt the new layout. Re-evaluate together with the AnimationLayer::RenderFrame changes.
#if 0
static void patch_set_shader_pre_render_image()
{
    ASMPatch patch;

    intptr_t addr = (intptr_t)sASMDefinitionHolder->GetDefinition(&AsmDefinitions::Minimap_Render_SetShaderPreImageRender);
    ZHL::Log("[REPENTOGON] Patching Minimap::Render for SetShaderPreImageRender at %p\n", addr);

    intptr_t resumeAddr = addr + 5;
    intptr_t managerShaderAddr = (intptr_t)&(g_KAGE_Graphics_Manager._shader);
    KAGE_Graphics_Shader* colorOffsetPtr = __ptr_g_AllShaders[ShaderType::SHADER_COLOR_OFFSET];
    int32_t restoreCall_rel32 = *(int32_t*)(addr + 1);
    intptr_t restoreCallAddr = addr + 5 + restoreCall_rel32;

    patch.AddInternalCall((void*)restoreCallAddr)
        .AddBytes("\xC7\x05") // MOV [imm32], imm32
        .AddBytes(ByteBuffer().AddAny((void*)&managerShaderAddr, sizeof(managerShaderAddr)))
        .AddBytes(ByteBuffer().AddAny((void*)&colorOffsetPtr, sizeof(colorOffsetPtr)))
        .AddRelativeJump((void*)resumeAddr);

    sASMPatcher.PatchAt((void*)addr, &patch);
}
#endif // 1.9.7.20: DISABLED

void MinimapPatches::ApplyPatches()
{
    // patch_set_shader_pre_render_image(); // 1.9.7.20: DISABLED, see above
}