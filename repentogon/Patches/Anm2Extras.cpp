#include "PortCompat.h"
#include <filesystem>
#include <regex>

#include "HookSystem.h"
#include "IsaacRepentance.h"
#include "ASMPatcher.hpp"
#include "SigScan.h"
#include "Anm2Extras.h"

#include "../repentogon/Utils/ANM2Utils.h"
#include "../repentogon/Utils/ShaderUtils.h"
#include "../repentogon/Utils/ImageUtils.h"
#include "../MiscFunctions.h"
#include "ExtraRenderSteps.h"
#include "../ShaderLoader.h"

namespace {
	struct CustomShader {
		std::string path;  // Relative path starting from `.../resources/`, without the file extensions, ie `shaders/myshader`
		KAGE_Graphics_Shader* shader;
	};
}

//shitass workaround for crashing pause menu anm2
HOOK_METHOD(PauseScreen, Show, ()-> void) {
		if (!this->mainsprite.GetLayer("Invite")) {
			g_Game->GetConsole()->PrintError("A custom Pause menu ANM2 is not compatible with Repentance+ and has not been loaded, check your Pause Menu related mods!.");
			this->mainsprite.Load(REPENTOGON::GetRGONGfxAbsolutePath("gfx/ui/pausescreen.anm2"), true);
		}
	super();
	return;
}

// Normalizes input shader paths for use as keys and for identification.
// Converts to lowercase and strips excess slashes, ie `shaders\\MyShader` -> `shaders/myshader`
std::string NormalizeShaderPath(const std::string& input_path) {
	std::string path = std::regex_replace(input_path.c_str(), std::regex(R"([\/\\]+)"), "/");
	std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) { return std::tolower(c); });
	return path;
}

// Layer-specific extra data.
struct Anm2LayerExtras {
	std::optional<CustomShader> custom_shader;
	std::optional<CustomShader> custom_champion_shader;

	void SetCustomShader(KAGE_Graphics_Shader* shader, const std::string& input_path, const bool champion) {
		CustomShader customShader = { NormalizeShaderPath(input_path), shader };
		if (champion) {
			custom_champion_shader = customShader;
		}
		else {
			custom_shader = customShader;
		}
	}
	const std::optional<CustomShader>& GetCustomShader(const bool champion) {
		return champion ? custom_champion_shader : custom_shader;
	}
	bool HasCustomShader(const bool champion) {
		return GetCustomShader(champion) != std::nullopt;
	}
	bool HasCustomShader(const std::string& path, const bool champion) {
		const std::optional<CustomShader>& shader = GetCustomShader(champion);
		return shader.has_value() && shader->path == NormalizeShaderPath(path);
	}
	void ClearCustomShader(const bool champion) {
		if (champion) {
			custom_champion_shader = std::nullopt;
		}
		else {
			custom_shader = std::nullopt;
		}
	}
};

// Extra data for an ANM2.
struct Anm2Extras {
	Anm2LayerExtras default_layer_extras;
	std::unordered_map<int, Anm2LayerExtras> layer_extras;
};

std::unordered_map<ANM2*, Anm2Extras> anm2_extras;

// Clear an ANM2's data whenever it is destroyed or reset.
HOOK_METHOD(ANM2, destructor, ()->void) {
	anm2_extras.erase(this);
	super();
}
HOOK_METHOD(ANM2, Reset, ()->void) {
	anm2_extras.erase(this);
	super();
}

Anm2Extras* GetAnm2Extras(ANM2* anm2) {
	if (anm2 && anm2_extras.count(anm2) != 0) {
		return &anm2_extras[anm2];
	}
	return nullptr;
}

Anm2LayerExtras* GetDefaultLayerExtras(ANM2* anm2) {
	Anm2Extras* extras = GetAnm2Extras(anm2);

	if (extras) {
		return &extras->default_layer_extras;
	}
	return nullptr;
}

Anm2LayerExtras* GetDefaultLayerExtras(LayerState* layer) {
	if (layer) {
		return GetDefaultLayerExtras(layer->_animation);
	}
	return nullptr;
}

Anm2LayerExtras* GetLayerExtras(ANM2* anm2, const int layerID) {
	Anm2Extras* extras = GetAnm2Extras(anm2);

	if (extras && extras->layer_extras.count(layerID) != 0) {
		return &extras->layer_extras[layerID];
	}
	return nullptr;
}

Anm2LayerExtras* GetLayerExtras(LayerState* layer) {
	if (layer) {
		return GetLayerExtras(layer->_animation, layer->GetLayerID());
	}
	return nullptr;
}

// Returns the custom shader that this layer should use, if any.
// Prefer layer-specific shader, if none check the ANM2 instead.
KAGE_Graphics_Shader* GetCustomShaderForLayer(LayerState* layer, const bool champion) {
	Anm2LayerExtras* layer_extras = GetLayerExtras(layer);
	if (layer_extras) {
		const std::optional<CustomShader>& customShader = layer_extras->GetCustomShader(champion);
		if (customShader && customShader->shader->_initialized) {
			return customShader->shader;
		}
	}

	Anm2LayerExtras* default_extras = GetDefaultLayerExtras(layer);
	if (default_extras) {
		const std::optional<CustomShader>& customShader = default_extras->GetCustomShader(champion);
		if (customShader && customShader->shader->_initialized) {
			return customShader->shader;
		}
	}

	return nullptr;
}

// Returns the custom shader corresponding to the relative path.
// Initializes the shader if necessary.
KAGE_Graphics_Shader* GetCustomShader(const std::string& input_path, const bool champion) {
	// PORT 1.9.7.20: the game no longer has the .12 ColorOffset vertex descriptors (its sprite shaders use uniforms);
	// custom sprite shaders keep the .12 attribute layout, so REPENTOGON supplies the descriptors itself.
	const KAGE_Graphics_VertexAttributeDescriptor* desc = champion ? ShaderUtils::ColorOffsetChampion::GetVertexDescriptor() : ShaderUtils::ColorOffset::GetVertexDescriptor();
	auto shader = ShaderLoader::LoadShader(input_path, desc);

	if (shader.is_err())
	{
		return nullptr;
	}

	return shader.unwrap();
}

bool SetCustomShader(ANM2* anm2, const std::string& path, const bool champion) {
	KAGE_Graphics_Shader* shader = GetCustomShader(path, champion);
	if (shader) {
		anm2_extras[anm2].default_layer_extras.SetCustomShader(shader, path, champion);
		return true;
	}
	return false;
}

bool SetCustomShader(LayerState* layer, const std::string& path, const bool champion) {
	ANM2* anm2 = layer->_animation;
	if (!anm2) return false;

	KAGE_Graphics_Shader* shader = GetCustomShader(path, champion);
	if (shader) {
		anm2_extras[anm2].layer_extras[layer->GetLayerID()].SetCustomShader(shader, path, champion);
		return true;
	}
	return false;
}

void ClearCustomShader(ANM2* anm2, const bool champion) {
	Anm2LayerExtras* extras = GetDefaultLayerExtras(anm2);
	if (extras) {
		extras->ClearCustomShader(champion);
	}
}

void ClearCustomShader(LayerState* layer, const bool champion) {
	Anm2LayerExtras* extras = GetLayerExtras(layer);
	if (extras) {
		extras->ClearCustomShader(champion);
	}
}

bool HasCustomShader(ANM2* anm2, const bool champion) {
	Anm2LayerExtras* extras = GetDefaultLayerExtras(anm2);
	if (extras) {
		return extras->HasCustomShader(champion);
	}
	return false;
}

bool HasCustomShader(ANM2* anm2, const std::string& path, const bool champion) {
	Anm2LayerExtras* extras = GetDefaultLayerExtras(anm2);
	if (extras) {
		return extras->HasCustomShader(path, champion);
	}
	return false;
}

bool HasCustomShader(LayerState* layer, const bool champion) {
	Anm2LayerExtras* extras = GetLayerExtras(layer);
	if (extras) {
		return extras->HasCustomShader(champion);
	}
	return false;
}

bool HasCustomShader(LayerState* layer, const std::string& path, const bool champion) {
	Anm2LayerExtras* extras = GetLayerExtras(layer);
	if (extras) {
		return extras->HasCustomShader(path, champion);
	}
	return false;
}

// PORT 1.9.7.20: the vanilla AnimationLayer::RenderFrame (.20 0x40a3f0) draws every layer without a custom shader: it
// sets the 1.9.7.20 shader uniforms itself (.20 0x689ec0) and handles the new Repentance+ cases. The reimplementation
// below only runs for layers that use a custom shader (Sprite:SetCustomShader & co.). The quads are submitted with the
// custom shader made current and its extra per-vertex attributes are filled in the .12 ColorOffset layout.
// Returns false when the layer has no custom shader (the vanilla function must draw it).
static bool RenderFrameCustomShader(AnimationLayer& layer, const Vector& position, int frameIndex, const Vector& topLeftClamp, const Vector& bottomRightClamp, ANM2& anm2)
{
	LayerState& state = anm2._layerState[layer._layerID];
	uint32_t flags = anm2._bitflags | state._bitflags;
	if ((flags & ((uint32_t)eAnimationFlag::USE_DOGMA_SHADER | (uint32_t)eAnimationFlag::USE_GOLD_SHADER | (uint32_t)eAnimationFlag::PROCEDURAL)) != 0)
	{
		return false; // these never used the custom shader
	}

	const bool champion = (flags & (uint32_t)eAnimationFlag::USE_CHAMPION_SHADER) != 0;
	KAGE_Graphics_Shader* shader = GetCustomShaderForLayer(&state, champion);
	if (!shader)
	{
		return false;
	}

	if (!layer._visible)
	{
		return true;
	}

	int frameCount = layer._numFrames; // dont change the order of these checks, it prevents being Nicalis'd - Guantol
	if (!(0 <= frameIndex && frameIndex < frameCount))
	{
		return true;
	}

	if (!state._visible)
	{
		return true;
	}

	AnimationFrame& frame = layer._animFrames[frameIndex];
	if (!frame.visible)
	{
		return true;
	}

	if ((flags & (uint32_t)eAnimationFlag::IS_LIGHT) && !g_ANM2_LightRendering)
	{
		return true;
	}

	KAGE_SmartPointer_ImageBase spriteSheet = state.GetSpriteSheet();
	KAGE_Graphics_ImageBase* image = spriteSheet.image;
	if (!image)
	{
		return true;
	}

	BlendMode blendMode = ANM2Utils::GetFrameBlendMode(state);
	ColorMod color = ANM2Utils::GetFrameColor(anm2, state, frame, flags);
	SourceQuad sourceQuad = ANM2Utils::GetFrameSourceQuad(frame, state, topLeftClamp, bottomRightClamp, anm2);
	DestinationQuad destQuad = ANM2Utils::GetFrameDestinationQuad(frame, position, state, topLeftClamp, bottomRightClamp, anm2);

	KAGE_Graphics_Manager& manager = g_KAGE_Graphics_Manager;
	BlendMode previousBlendMode = manager._blendMode;
	manager._blendMode = blendMode;
	KAGE_Graphics_Color kColor = KAGE_Graphics_Color(color._tint[0], color._tint[1], color._tint[2], color._tint[3]);

	float* vertexBuffer = ImageUtils::SubmitQuadForShader(*image, *shader, sourceQuad, destQuad, ImageUtils::QuadColor(kColor));
	if (vertexBuffer)
	{
		if (champion)
		{
			ShaderUtils::ColorOffsetChampion::FillVertices(vertexBuffer, *image, color, anm2._championColor);
		}
		else
		{
			ShaderUtils::ColorOffset::FillVertices(vertexBuffer, *image, color);
		}
	}

	manager._blendMode = previousBlendMode;
	return true;
}

// Low priority since this is a Reimplementation
HOOK_METHOD_PRIORITY(AnimationLayer, RenderFrame, 9999, (Vector const& pos, int frameIndex, Vector const& top_left_clamp, Vector const& bottom_right_clamp, ANM2* anm2) -> void)
{
	if (anm2 && !anm2_extras.empty() && anm2_extras.find(anm2) != anm2_extras.end() &&
		RenderFrameCustomShader(*this, pos, frameIndex, top_left_clamp, bottom_right_clamp, *anm2))
	{
		return;
	}
	super(pos, frameIndex, top_left_clamp, bottom_right_clamp, anm2);
}
