#include "IsaacRepentance.h"
#include "LuaCore.h"
#include "LuaRender.h";
#include "../Utils/ImageUtils.h"
#include "../Utils/ShaderUtils.h"
#include "PortCompat.h"

//TODO: We might be able to move a lot of this Lua side at some point.
extern "C" {
	__declspec(dllexport) void L_Image_DecrRef(KAGE_SmartPointer_ImageBase* imageBase) {
		imageBase->DecrRef();
	}

	__declspec(dllexport) void L_Image_CopyConstruct(KAGE_SmartPointer_ImageBase* dest, const KAGE_SmartPointer_ImageBase* src) {
		new (dest) KAGE_SmartPointer_ImageBase(*src);
	}

	__declspec(dllexport) int L_Image_GetHeight(KAGE_SmartPointer_ImageBase* imageBase) {
		return imageBase->image->GetHeight();
	}

	__declspec(dllexport) const char* L_Image_GetName(KAGE_SmartPointer_ImageBase* imageBase) {
		return imageBase->image->GetName();
	}

	__declspec(dllexport) int L_Image_GetPaddedHeight(KAGE_SmartPointer_ImageBase* imageBase) {
		return imageBase->image->GetPaddedHeight();
	}

	__declspec(dllexport) int L_Image_GetPaddedWidth(KAGE_SmartPointer_ImageBase* imageBase) {
		return imageBase->image->GetPaddedWidth();
	}

	__declspec(dllexport) int L_Image_GetWidth(KAGE_SmartPointer_ImageBase* imageBase) {
		return imageBase->image->GetWidth();
	}

	__declspec(dllexport) void L_Image_GetTexelRegion(KAGE_SmartPointer_ImageBase* imageBase, int x, int y, uint32_t width, uint32_t height, void* buf) {
		if (!ZHL_RESOLVED("KAGE_Graphics_ImageBase::GetTexelRegion", "Image:GetTexelRegion")) {
			memset(buf, 0, (size_t)width * height * 4); // return transparent texels when the signature is missing
			return;
		}
		imageBase->image->GetTexelRegion(x, y, width, height, buf);
	}

	__declspec(dllexport) void L_Image_Render(KAGE_SmartPointer_ImageBase* imageBase, SourceQuad* sourceQuad, DestinationQuad* destinationQuad, KColor* color, ColorMod* colorMod) {
		auto& image = *imageBase->image;

		// PORT 1.9.7.20: the vanilla ColorOffset shader takes the color modifier as uniforms; set them as the game does
		// for sprites (.20 0x689ec0) and submit the quad with that shader. The batch keeps the uniform values.
		KAGE_Graphics_Shader* shader = ShaderUtils::GetVanillaShader(ShaderType::SHADER_COLOR_OFFSET);
		if (!shader || !shader->_initialized) {
			image.Render(*sourceQuad, *destinationQuad, *color);
			return;
		}
		ShaderUtils::SetColorOffsetUniforms(*shader, image, *colorMod);
		ImageUtils::SubmitQuadForShader(image, *shader, *sourceQuad, *destinationQuad, ImageUtils::QuadColor(*color));
	}

	__declspec(dllexport) float* L_Image_SubmitQuadForShader(KAGE_SmartPointer_ImageBase* imageBase, SourceQuad* sourceQuad, DestinationQuad* destinationQuad, KColor* color, KAGE_Graphics_Shader* shader) {
		return ImageUtils::SubmitQuadForShader(*imageBase->image, *shader, *sourceQuad, *destinationQuad, ImageUtils::QuadColor(*color));
	}
}