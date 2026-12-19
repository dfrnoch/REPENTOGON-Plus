#include "IsaacRepentance.h"
#include "HookSystem.h"

// PORT 1.9.7.20: this hook swapped the 1.9.7.12 gold shader for resources/shaders/coloroffset_gold_mesafix when the
// game loaded it through Manager_GL::LoadShader. That function is gone: 1.9.7.20 loads its shaders with
// ShaderBase::LoadFromFiles (.20 0xa2e3d0) from basic_colored_textured.vs + coloroffset_gold.fs, and its gold shader
// takes Colorize/ColorOffset/TextureSize/PixelationAmount/ClipPlane as uniforms (.20 0x689ec0), while the mesafix
// replacement still reads them as .12 vertex attributes. Loading it would break the gold shader everywhere, so the
// replacement is not applied on 1.9.7.20.
#if 0
HOOK_STATIC(KAGE_Graphics_Manager_GL, LoadShader, (KAGE_Graphics_Shader* shader, const KAGE_Graphics_VertexAttributeDescriptor* descriptor, const char* shaderPath) -> void, __cdecl) {
	const char* targetShader = "shaders/coloroffset_gold";
	if (strcmp(shaderPath, targetShader) == 0) {
	    shaderPath = "shaders/coloroffset_gold_mesafix";
    }
	super(shader, descriptor, shaderPath);
}
#endif
