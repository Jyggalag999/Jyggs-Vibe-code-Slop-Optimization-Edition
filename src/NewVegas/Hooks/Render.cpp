#pragma once
#include "../../core/GpuProfiler.h"
#include "../../core/HiddenObjectCulling.h"
#include "../../core/ConstantFilter.h"
#include "../../core/BoneUploadBatch.h"
#ifdef NVR_DEV
#include "../../core/BenchFrame.h"
#include "../../core/TestRunner.h"	// dev build only
#endif
#include "../../core/MaterialRules.h"
#include <fstream>
#include <sstream>

void (__thiscall* Render)(Main*, BSRenderedTexture*, int, int) = (void (__thiscall*)(Main*, BSRenderedTexture*, int, int))Hooks::Render;
void __fastcall RenderHook(Main* This, UInt32 edx, BSRenderedTexture* RenderedTexture, int Arg2, int Arg3) {
	
	SettingsMainStruct* SettingsMain = &TheSettingManager->SettingsMain;

	GpuProfiler::FrameStart(TheRenderManager->device);
	ConstantFilter::BeginFrame(TheRenderManager->device);
	BoneUploadBatch::FlushCounters();
	HiddenObjectCulling::BeginFrame(TheRenderManager->device);	// Vegas Shaders port, off unless installed
#ifdef NVR_DEV
	Bench::OnFrame();
#endif
	TheFrameRateManager->UpdatePerformance();
	TheCameraManager->SetSceneGraph();
	TheRenderManager->UpdateSceneCameraData();
	TheRenderManager->SetupSceneCamera();

	TheShaderManager->UpdateConstants();
	//if (SettingsMain->Develop.TraceShaders && InterfaceManager->IsActive(Menu::MenuType::kMenuType_None) && Global->OnKeyDown(SettingsMain->Develop.TraceShaders) && DWNode::Get() == NULL) DWNode::Create();
	// Another mod's SKYTEX without TESR_CloudsHide wins: hide the game's flat clouds by culling their layers instead
	VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds;
	if (clouds) clouds->CullGameClouds();
	(*Render)(This, RenderedTexture, Arg2, Arg3);
	if (clouds) clouds->RestoreGameClouds();

}

// World breakdown (GpuProfiler WorldBreakdown): pixel shader -> category, cached per shader. Reuses SetShaders, no new hook.
static int ClassifyWorldPass(NiD3DPixelShaderEx* Shader) {
	using namespace GpuProfiler;
	if (!Shader || !Shader->Name) return WC_Other;
	if (HiddenObjectCulling::BoundLamp) return WC_Lamp;
	static std::unordered_map<const void*, int> sCache;
	auto it = sCache.find(Shader);
	if (it != sCache.end()) return it->second;
	int cat = WC_Other;
	const char* n = Shader->Name;
	if (!strncmp(n, "SKIN", 4)) cat = WC_Skin;
	else if (ShaderCollection* c = TheShaderManager->GetShaderCollection(n)) {
		const auto& S = TheShaderManager->Shaders;
		if (c == S.Terrain) cat = WC_Terrain;
		else if (c == S.PBR) cat = WC_Objects;
		else if (c == S.POM) cat = WC_POM;
		else if (c == S.Grass) cat = WC_Grass;
		else if (c == S.Water) cat = WC_Water;
		else if (c == S.Sky) cat = WC_Sky;
	}
	sCache[Shader] = cat;
	return cat;
}

static int PreShaderId(NiD3DPixelShaderEx* Pixel, NiD3DVertexShaderEx* Vertex) {
	static std::unordered_map<const void*, int> sCache;
	const void* key = Pixel ? (const void*)Pixel : (const void*)Vertex;
	if (!key) return -1;
	auto it = sCache.find(key);
	if (it != sCache.end()) return it->second;
	const char* name = Pixel && Pixel->Name ? Pixel->Name : (Vertex ? Vertex->Name : nullptr);
	const int id = GpuProfiler::PreId(name);
	sCache[key] = id;
	return id;
}

// Material rules (core/MaterialRules.h, from NVR Unofficial Optimized p84, GPL): per object, the diffuse texture's path picks a class from
// NewVegasReloaded.dll.materials.txt; its values go to pixel shader constants c197-c199 for the object shaders. Called per object from the
// RenderPassImmediately_Standard/_Skinned detours (BeginPass, so SetShadersHook, runs only when the shader or pass changes: later objects of a
// batch would keep the first one's values and blink), and from SetShadersHook as a fallback for draws that skip those entries.
// Does nothing unless [Shaders.PBR.MaterialRules] Enabled and PBR on.
namespace MaterialRulesDraw {
	static MaterialRules::Table Table;
	static bool Loaded = false;
	struct Entry { std::string Path; int Rule; };
	static std::unordered_map<const NiSourceTexture*, Entry> ByTexture;
	static float Current[12] = {};
	static bool Active = false;
	static bool PerObject = false;	// the RenderPassImmediately detours call ForObject for every object

	static void Load() {
		Loaded = true;
		char path[MAX_PATH] = {};
		HMODULE module = nullptr;
		GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&Load, &module);
		GetModuleFileNameA(module, path, MAX_PATH);
		char* ext = strrchr(path, '.');
		if (ext) strcpy_s(ext, path + MAX_PATH - ext, ".dll.materials.txt");
		std::ifstream file(path, std::ios::binary);
		if (!file) { Logger::Log("MaterialRules: %s not found, no rules.", path); return; }
		std::stringstream text;
		text << file.rdbuf();
		std::string errors;
		if (!Table.Load(text.str(), errors)) Logger::Log("MaterialRules: lines skipped in %s: %s", path, errors.c_str());
		Logger::Log("MaterialRules: %d classes read from %s.", Table.Count() - 1, path);
	}

	static int RuleFor(NiGeometry* geometry, bool log) {
		BSShaderProperty* property = (BSShaderProperty*)geometry->GetProperty(NiProperty::PropertyType::kType_Shade);
		if (!property) return 0;
		const UInt32 vtable = *(UInt32*)property;
		if (vtable != 0x10AE0D0 && vtable != 0x10B9910) return 0;	// BSShaderPPLightingProperty and its subclass
		if (property->ulFlags[0] & BSShaderProperty::Landscape) return 0;
		BSShaderPPLightingProperty* lighting = (BSShaderPPLightingProperty*)property;
		const NiSourceTexture* diffuse = lighting->ppTextures[0] ? lighting->ppTextures[0][0] : nullptr;
		if (!diffuse || !diffuse->ddsPath1 || !diffuse->ddsPath1[0]) return 0;
		auto known = ByTexture.find(diffuse);
		if (known != ByTexture.end() && known->second.Path == diffuse->ddsPath1) return known->second.Rule;
		const int rule = Table.Match(MaterialRules::Normalize(diffuse->ddsPath1));
		ByTexture[diffuse] = { std::string(diffuse->ddsPath1), rule };
		if (log && rule) Logger::Log("[MaterialRules] %s -> %s", diffuse->ddsPath1, Table.Get(rule).Name.c_str());
		return rule;
	}

	static void ForObject(NiGeometry* geometry) {
		PBRShaders* pbr = TheShaderManager->Shaders.PBR;
		if (!pbr || !pbr->Enabled || !pbr->MaterialRulesSettings.Enabled) {
			if (Active && pbr) {
				TheRenderManager->device->SetPixelShaderConstantF(197, (const float*)&pbr->MaterialRule, 1);
				TheRenderManager->device->SetPixelShaderConstantF(198, (const float*)&pbr->MaterialRough, 1);
			}
			Active = false;
			return;
		}
		if (!Loaded) Load();
		const int index = geometry ? RuleFor(geometry, pbr->MaterialRulesSettings.LogMatches) : 0;
		float values[12] = {
			0.0f, 0.0f, 0.0f, 1.0f,
			-1.0f, -1.0f, pbr->MaterialRough.z, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f };
		if (index) {
			const MaterialRules::Rule& rule = Table.Get(index);
			const bool metal = pbr->MaterialRulesSettings.MetalOn && rule.Metal != MaterialRules::MetalOff;
			values[0] = 1.0f;
			values[1] = metal ? rule.Strength : 0.0f;
			values[2] = rule.Metal == MaterialRules::MetalFull ? 2.0f : 0.0f;
			values[3] = rule.Reflections;
			values[4] = rule.RoughMin;
			values[5] = rule.RoughMax;
			values[8] = rule.Tint[0];
			values[9] = rule.Tint[1];
			values[10] = rule.Tint[2];
		}
		if (Active && !memcmp(values, Current, sizeof(values))) return;
		memcpy(Current, values, sizeof(values));
		Active = true;
		TheRenderManager->device->SetPixelShaderConstantF(197, Current, 3);
	}
}

void (__thiscall* SetShaders)(BSShader*, UInt32) = (void (__thiscall*)(BSShader*, UInt32))Hooks::SetShaders;
void __fastcall SetShadersHook(BSShader* This, UInt32 edx, UInt32 PassIndex) {
	
	NiGeometry* Geometry = *(NiGeometry**)(*(void**)0x011F91E0);
	NiD3DPass* Pass = *(NiD3DPass**)0x0126F74C;
	NiD3DVertexShaderEx* VertexShader = (NiD3DVertexShaderEx*)Pass->VertexShader;
	NiD3DPixelShaderEx* PixelShader = (NiD3DPixelShaderEx*)Pass->PixelShader;
	IDirect3DVertexShader9* VertexShader2 = TheRenderManager->renderState->GetVertexShader();
	IDirect3DPixelShader9* PixelShader2 = TheRenderManager->renderState->GetPixelShader();

	// Volumetric clouds: the game's cloud layers (SKYTEX.pso TESR_CloudsHide) are hidden in the main view while the clouds
	// draw; set before the shader's constants are uploaded below. Reflections and other plugins' cubemaps keep them.
	if (VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds) {
		clouds->Constants.Hide.x = clouds->HideForCurrentDraw(PixelShader);
		if (VolumetricCloudsEffect::InReflections > 0) clouds->CaptureReflection(TheRenderManager->device);	// first bind of the reflection pass
	}

	if (VertexShader) {
		VertexShader->SetupShader(VertexShader2);
	}
	else {
		Logger::Log("Error getting vertex shader for pass %s", Pointers::Functions::GetPassDescription(PassIndex));
	}
	if (PixelShader) {
		PixelShader->SetupShader(PixelShader2);
	}
	else {
		Logger::Log("Error getting pixel shader for pass %s", Pointers::Functions::GetPassDescription(PassIndex));
	}

	// trace pipeline active shaders
	if (TheSettingManager->SettingsMain.Develop.DebugMode && !InterfaceManager->IsActive(Menu::MenuType::kMenuType_Console) && Global->OnKeyDown(TheSettingManager->SettingsMain.Develop.TraceShaders)) {
		char Name[256];
		sprintf(Name, "Pass %i %s, %s (%s %s)", PassIndex, Pointers::Functions::GetPassDescription(PassIndex), Geometry->m_pcName, VertexShader->Name, PixelShader->Name);
		if (VertexShader->ShaderHandle == VertexShader->ShaderHandleBackup) strcat(Name, " - Vertex: vanilla");
		if (PixelShader->ShaderHandle == PixelShader->ShaderHandleBackup) strcat(Name, " - Pixel: vanilla");
		Logger::Log("%s", Name);
		InterfaceManager->ShowMessage("Shaders Traced");
		//DWNode::AddNode(Name, Geometry->m_parent, Geometry);
	}
	(*SetShaders)(This, PassIndex);
	HiddenObjectCulling::OnBind(PixelShader);	// Vegas Shaders port: only lamp-only passes may be skipped
	if (GpuProfiler::PreOn) GpuProfiler::PreStack(PixelShader ? PixelShader->Name : (VertexShader ? VertexShader->Name : NULL));
	if (GpuProfiler::PreOn) GpuProfiler::PreBind(TheRenderManager->device, PreShaderId(PixelShader, VertexShader));
	MaterialRulesDraw::Current[0] = -1.0f;	// new pass: NVR's SetupShader or another plugin may have written c197-c199, upload again
	MaterialRulesDraw::ForObject(Geometry);
	if (GpuProfiler::WorldOn) GpuProfiler::WorldBind(TheRenderManager->device, ClassifyWorldPass(PixelShader));

}

HRESULT (__thiscall* SetSamplerState)(NiDX9RenderState*, UInt32, D3DSAMPLERSTATETYPE, UInt32, UInt8) = (HRESULT (__thiscall*)(NiDX9RenderState*, UInt32, D3DSAMPLERSTATETYPE, UInt32, UInt8))Hooks::SetSamplerState;
HRESULT __fastcall SetSamplerStateHook(NiDX9RenderState* This, UInt32 edx, UInt32 Sampler, D3DSAMPLERSTATETYPE Type, UInt32 Value, UInt8 Save) {

	UInt16* TypeMap = (UInt16*)0x126F92C;
	HRESULT r = D3D_OK;

	if (TypeMap[Type] < 5)
		r = (*SetSamplerState)(This, Sampler, Type, Value, Save);
	else
		r = TheRenderManager->device->SetSamplerState(Sampler, Type, Value);
	return r;

}

void (__thiscall* RenderWorldSceneGraph)(Main*, Sun*, UInt8, UInt8, UInt8) = (void (__thiscall*)(Main*, Sun*, UInt8, UInt8, UInt8))Hooks::RenderWorldSceneGraph;
void __fastcall RenderWorldSceneGraphHook(Main* This, UInt32 edx, Sun* SkySun, UInt8 IsFirstPerson, UInt8 WireFrame, UInt8 Arg4) {
	TAAEffect* TAA = TheShaderManager->Effects.TAA;
	if (TAA) TAA->BeginJitter(true);
	HiddenObjectCulling::BeginWorld();
	GpuProfiler::WorldBegin(TheRenderManager->device, IsFirstPerson != 0);
	TerrainShaders::BeginWorldScene();
	(*RenderWorldSceneGraph)(This, SkySun, IsFirstPerson, WireFrame, Arg4);
	TerrainShaders::EndWorldScene();
	GpuProfiler::WorldEnd(TheRenderManager->device);
	HiddenObjectCulling::EndWorld();
	if (TAA) TAA->EndJitter();

	const bool bPipBoyOpen = InterfaceManager->IsPipBoyOpen();
	const bool bPipBoyLive = (TheGameMenuManager->IsLiveMenu && TheGameMenuManager->IsLiveMenu(Menu::kMenuType_BigFour, false, false) == GameMenuManager::MenuPauseState::MENU_LIVE);

	if (!bPipBoyOpen || bPipBoyLive)
		TheRenderManager->ResolveDepthBuffer(TheTextureManager->DepthTexture); // disable updating the world buffer when pipboy is out

	if (!IsFirstPerson) {
		// clear the viewmodel depth buffer
		TheRenderManager->Clear(NULL, NiRenderer::kClear_ZBUFFER);
		TheRenderManager->ResolveDepthBuffer(TheTextureManager->DepthTextureViewModel);
	}
}

void (__thiscall* RenderFirstPerson)(Main*, NiDX9Renderer*, NiGeometry*, Sun*, BSRenderedTexture*) = (void (__thiscall*)(Main*, NiDX9Renderer*, NiGeometry*, Sun*, BSRenderedTexture*))Hooks::RenderFirstPerson;
void __fastcall RenderFirstPersonHook(Main* This, UInt32 edx, NiDX9Renderer* Renderer, NiGeometry* Geo, Sun* SkySun, BSRenderedTexture* RenderedTexture) {
	// Clear the depth buffer before rendering first person model to prevent clipping with world objects & other artefacts
	TheRenderManager->Clear(NULL, NiRenderer::kClear_ZBUFFER);
	//ThisCall(0x00874C10, Global);
	{
		HiddenObjectCulling::Suspend notWorld;	// the weapon is not the world view
		(*RenderFirstPerson)(This, Renderer, Geo, SkySun, RenderedTexture);
	}
	TheRenderManager->ResolveDepthBuffer(TheTextureManager->DepthTextureViewModel);
}

// HiddenObjectCulling (Vegas Shaders port, core/HiddenObjectCulling.h): detours on the entries of BSBatchRenderer::RenderPassImmediately_Standard
// (0xB98E80) and _Skinned (0xB99110). Before() may skip a later lamp-only pass of an object judged hidden; otherwise the original runs and After()
// ends the occlusion query. The same detours upload the material rules per object (MaterialRulesDraw). Installed at deferred init, only when
// culling or material rules/metal is on at start.
static void(__cdecl* RenderPassStandard)(void*, UInt32, UInt32, UInt32) = (void(__cdecl*)(void*, UInt32, UInt32, UInt32))0x00B98E80;
static void(__cdecl* RenderPassSkinned)(void*, UInt32, UInt32, UInt32) = (void(__cdecl*)(void*, UInt32, UInt32, UInt32))0x00B99110;

static void __cdecl RenderPassStandardHook(void* Pass, UInt32 Arg2, UInt32 Arg3, UInt32 Arg4) {
	if (HiddenObjectCulling::Before(Pass, true)) return;
	if (MaterialRulesDraw::PerObject && Pass) MaterialRulesDraw::ForObject(*(NiGeometry**)Pass);
	RenderPassStandard(Pass, Arg2, Arg3, Arg4);
	HiddenObjectCulling::After();
}

static void __cdecl RenderPassSkinnedHook(void* Pass, UInt32 Arg2, UInt32 Arg3, UInt32 Arg4) {
	if (HiddenObjectCulling::Before(Pass, true)) return;
	if (MaterialRulesDraw::PerObject && Pass) MaterialRulesDraw::ForObject(*(NiGeometry**)Pass);
	RenderPassSkinned(Pass, Arg2, Arg3, Arg4);
	HiddenObjectCulling::After();
}

void InstallRenderPassDetours() {
	if (HiddenObjectCulling::Installed || MaterialRulesDraw::PerObject) return;
	const bool culling = TheSettingManager->SettingsMain.Main.HiddenObjectCulling;
	const bool materials = !TheSettingManager->Original() && (TheSettingManager->GetSettingI("Shaders.PBR.Main", "Mode") == 2
		|| TheSettingManager->GetSettingI("Shaders.PBR.MaterialRules", "Enabled") != 0 || TheSettingManager->GetSettingI("Shaders.PBR.Metal", "MetalOn") != 0);
	if (!culling) Logger::Log("[HiddenObjectCulling] off (switch it on in the Performance page or the toml and restart)");
	if (!culling && !materials) {
		Logger::Log("[HiddenObjectCulling] no RenderPassImmediately detours installed (culling and material rules/metal off at start)");
		return;
	}
	// Each entry: a jump there already means another plugin detoured it (Detours stacks on top; its code still runs through the trampoline).
	for (UInt32 entry : { 0x00B98E80u, 0x00B99110u }) {
		const UInt8 first = *(const UInt8*)entry;
		Logger::Log("[HiddenObjectCulling] 0x%08X first byte 0x%02X (%s)", entry, first, (first == 0xE9 || first == 0xEB || first == 0xFF) ? "already detoured by another plugin, stacked" : "vanilla");
	}
	DetourTransactionBegin();
	DetourUpdateThread(GetCurrentThread());
	DetourAttach(&(PVOID&)RenderPassStandard, &RenderPassStandardHook);
	DetourAttach(&(PVOID&)RenderPassSkinned, &RenderPassSkinnedHook);
	const LONG result = DetourTransactionCommit();
	HiddenObjectCulling::Installed = culling && result == NO_ERROR;
	MaterialRulesDraw::PerObject = materials && result == NO_ERROR;
	Logger::Log("[HiddenObjectCulling] RenderPassImmediately_Standard 0xB98E80 and _Skinned 0xB99110 detoured: %s (error %ld)", result == NO_ERROR ? "installed" : "FAILED, nothing changed", result);
	if (MaterialRulesDraw::PerObject) Logger::Log("[PBR] material rules: per-object upload via RenderPassImmediately_Standard/_Skinned");
}

void (__thiscall* RenderReflections)(WaterManager*, NiCamera*, ShadowSceneNode*) = (void (__thiscall*)(WaterManager*, NiCamera*, ShadowSceneNode*))Hooks::RenderReflections;
void __fastcall RenderReflectionsHook(WaterManager* This, UInt32 edx, NiCamera* Camera, ShadowSceneNode* SceneNode) {
	
	D3DXVECTOR4* ShadowData = &TheShaderManager->Effects.ShadowsExteriors->Constants.Data;
	float ShadowDataBackup = ShadowData->x;

	D3DXVECTOR4* TerrainParallaxData = &TheShaderManager->Shaders.Terrain->ParallaxConstants.Data;
	float TerrainParallaxBackup = TerrainParallaxData->x;

	if (DWNode::Get()) DWNode::AddNode("BEGIN REFLECTIONS RENDERING", NULL, NULL);
	ShadowData->x = -1.0f; // Disables the shadows rendering for water reflections (the geo is rendered with the same shaders used in the normal scene!)
	TerrainParallaxData->x = 0;
	{
		HiddenObjectCulling::Suspend notWorld;	// reflection passes are not the main view
		struct CloudsReflection { CloudsReflection() { ++VolumetricCloudsEffect::InReflections; } ~CloudsReflection() { --VolumetricCloudsEffect::InReflections; } } cloudsReflection;
		GpuItem reflectionsItem(TheRenderManager->device, "Water reflections");
		VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds;
		// the flat clouds stay in the water's reflection, unless the volumetric ones are drawn into it (then they stay culled)
		if (clouds && !clouds->ReflectionWanted()) clouds->RestoreGameClouds();
		(*RenderReflections)(This, Camera, SceneNode);
		if (clouds) clouds->EndReflectionPass(TheRenderManager->device);
		if (clouds) clouds->CullGameClouds();
	}
	ShadowData->x = ShadowDataBackup;
	TerrainParallaxData->x = TerrainParallaxBackup;
	if (DWNode::Get()) DWNode::AddNode("END REFLECTIONS RENDERING", NULL, NULL);
}

void (__thiscall* RenderPipboy)(Main*, NiGeometry*, NiDX9Renderer*) = (void (__thiscall*)(Main*, NiGeometry*, NiDX9Renderer*))Hooks::RenderPipboy;
void __fastcall RenderPipboyHook(Main* This, UInt32 edx, NiGeometry* Geo, NiDX9Renderer* Renderer) {
	WorldSceneGraph->UpdateParticleShaderFoV(Player->firstPersonFoV);
//	Player->SetFoV(Player->firstPersonFoV);
	HiddenObjectCulling::Suspend notWorld;
	(*RenderPipboy)(This, Geo, Renderer);
}

float (__thiscall* GetWaterHeightLOD)(TESWorldSpace*) = (float (__thiscall*)(TESWorldSpace*))Hooks::GetWaterHeightLOD;
float __fastcall GetWaterHeightLODHook(TESWorldSpace* This, UInt32 edx) {
	
	float r = This->waterHeight;
	if (*(void**)This == (void*)0x0103195C) r = TheShaderManager->Shaders.Water->Constants.Default.waterSettings.x;
	return r;

}

bool bSkippedRender_RenderedMenu = false;
bool bDoneRender_LockPickMenu = false;

void(__cdecl* ProcessImageSpaceShaders)(NiDX9Renderer*, BSRenderedTexture*, BSRenderedTexture*) = (void(__cdecl*)(NiDX9Renderer*, BSRenderedTexture*, BSRenderedTexture*))Hooks::ProcessImageSpaceShaders;
void __cdecl ProcessImageSpaceShadersHook(NiDX9Renderer* Renderer, BSRenderedTexture* SourceTarget, BSRenderedTexture* DestinationTarget) {
	bool bLiveRenderedMenu = false; // FORenderedMenu, FOPipBoyManager
	bool bLive3DMenu = false; // Normal menus, but 3D, lockpick etc
	if (TESMain::IsMenuBackgroundReady() && TheGameMenuManager->IsLiveMenu && InterfaceManager->currentMode != 1) {
		const bool bLockPickMenu = LockPickMenu::GetSingleton() && TheGameMenuManager->IsLiveMenu(Menu::kMenuType_LockPick, false, false) == GameMenuManager::MENU_LIVE;
		const bool bPipBoyLive = InterfaceManager->IsPipBoyOpen() && TheGameMenuManager->IsLiveMenu(Menu::kMenuType_BigFour, false, false) == GameMenuManager::MenuPauseState::MENU_LIVE;
		const bool bRenderedMenuLive = InterfaceManager->pRenderedMenu && TheGameMenuManager->IsLiveMenu(InterfaceManager->menuStack[0], false, false) == GameMenuManager::MenuPauseState::MENU_LIVE;
		bLiveRenderedMenu = bPipBoyLive || bRenderedMenuLive;
		bLive3DMenu = bLockPickMenu;
	}

	if (bLive3DMenu) {
		if (bDoneRender_LockPickMenu) {
			bDoneRender_LockPickMenu = false;
			ProcessImageSpaceShaders(Renderer, SourceTarget, DestinationTarget);
			return;
		}
		else {
			bDoneRender_LockPickMenu = true;
		}
	}
	else {
		bDoneRender_LockPickMenu = false;
	}
	
	if (bLiveRenderedMenu) {
		if (!bSkippedRender_RenderedMenu) {
			bSkippedRender_RenderedMenu = true;
			ProcessImageSpaceShaders(Renderer, SourceTarget, DestinationTarget);
			return;
		}
		else {
			bSkippedRender_RenderedMenu = false;
		}
	}
	else {
		bSkippedRender_RenderedMenu = false;
	}

	IDirect3DDevice9* Device = TheRenderManager->device;
	NiDX9RenderState* RenderState = TheRenderManager->renderState;
	IDirect3DSurface9* GameSurface = NULL;
	IDirect3DSurface9* OutputSurface = NULL;
	
	TheRenderManager->UpdateSceneCameraData();
	TheRenderManager->SetupSceneCamera();
	TheShaderManager->UpdateConstants();

	if (SourceTarget && TheSettingManager->SettingsMain.Main.RenderPreTonemapping) {
		SourceTarget->GetD3DTexture(0)->GetSurfaceLevel(0, &GameSurface); // get the surface from the game render target

		// Disable render state settings that create artefacts
		RenderState->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ZWRITEENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILMASK, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILWRITEMASK, 255, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILREF, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_COLORWRITEENABLE, 15, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ALPHATESTENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ALPHABLENDENABLE, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_ALPHAREF, 0, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_NORMALIZENORMALS, D3DZB_FALSE, RenderStateArgs);
		RenderState->SetRenderState(D3DRS_POINTSIZE, 810365505, RenderStateArgs); // fix flickering linked to alpha somehow

		TheShaderManager->RenderEffectsPreTonemapping(GameSurface);
	
	}

	ProcessImageSpaceShaders(Renderer, SourceTarget, DestinationTarget);

	if (!DestinationTarget && TheRenderManager->currentRTGroup) {
		OutputSurface = TheRenderManager->currentRTGroup->RenderTargets[0]->data->Surface;
		if (!TheSettingManager->SettingsMain.Main.RenderPreTonemapping) TheShaderManager->RenderEffectsPreTonemapping(OutputSurface);
		TheShaderManager->RenderEffects(OutputSurface);
		TheRenderManager->CheckAndTakeScreenShot(OutputSurface, TheSettingManager->SettingsMain.Main.HDRScreenshot);
#ifdef NVR_DEV
		TestRunner::OnFrameRendered(OutputSurface);
#endif
	}

	if (GameSurface) GameSurface->Release();
}

static void RenderMainMenuMovie() { 

	if (TheSettingManager->SettingsMain.Main.ReplaceIntro && InterfaceManager->IsActive(Menu::MenuType::kMenuType_Main))
		TheBinkManager->Render(MainMenuMovie);
	else
		TheBinkManager->Close();

}

CallDetour kRenderInterfaceDetour;
void __fastcall RenderInterfaceHook(void* apThis, void*, void* apCuller, bool abPipboyVisible) {
	RenderMainMenuMovie();
	ThisCall(kRenderInterfaceDetour.GetOverwrittenAddr(), apThis, apCuller, abPipboyVisible);
	TheGameMenuManager->Render();
}

static void SetTileShaderConstants() {
	
	float ViewProj[16];
	NiVector4 TintColor = { 1.0f, 1.0f, 1.0f, 0.0f };

	if (InterfaceManager->IsActive(Menu::MenuType::kMenuType_Main)) {
		TheRenderManager->device->GetVertexShaderConstantF(0, ViewProj, 4);
		if ((int)ViewProj[3] == -1 && (int)ViewProj[7] == 1 && (int)ViewProj[15] == 1) TheRenderManager->device->SetPixelShaderConstantF(0, (const float*)&TintColor, 1);
	}

}

__declspec(naked) void SetTileShaderConstantsHook() {

	__asm {
		pushad
		call	SetTileShaderConstants
		popad
		cmp		byte ptr [esi + 0xAC], 0
		jmp		Jumpers::SetTileShaderConstants::Return
	}

}

void* (__thiscall* ShowDetectorWindow)(DetectorWindow*, HWND, HINSTANCE, NiNode*, char*, int, int, int, int) = (void* (__thiscall*)(DetectorWindow*, HWND, HINSTANCE, NiNode*, char*, int, int, int, int))::Hooks::ShowDetectorWindow;
void* __fastcall ShowDetectorWindowHook(DetectorWindow* This, UInt32 edx, HWND Handle, HINSTANCE Instance, NiNode* RootNode, char* FormCaption, int X, int Y, int Width, int Height) {
	
	NiAVObject* Object = NULL;
	void* r = NULL;

	r = (ShowDetectorWindow)(This, Handle, Instance, RootNode, (char*)"Pipeline detector by Alenet", X, Y, 1280, 1024);
	for (int i = 0; i < RootNode->m_children.end; i++) {
		NiNode* Node = (NiNode*)RootNode->m_children.data[i];
		Node->m_children.data[0] = NULL;
		Node->m_children.data[1] = NULL;
		Node->m_children.end = 0;
		Node->m_children.numObjs = 0;
	}
	return r;

}

void DetectorWindowSetNodeName(char* Buffer, int Size, char* Format, char* ClassName, char* Name, float LPosX, float LPosY, float LPosZ) {

	sprintf(Buffer, "%s", Name);

}

static void DetectorWindowCreateTreeView(HWND TreeView) {

	HFONT Font = CreateFontA(14, 0, 0, 0, FW_DONTCARE, NULL, NULL, NULL, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Consolas");
	SendMessageA(TreeView, WM_SETFONT, (WPARAM)Font, TRUE);
	SendMessageA(TreeView, TVM_SETBKCOLOR, NULL, 0x001E1E1E);
	SendMessageA(TreeView, TVM_SETTEXTCOLOR, NULL, 0x00DCDCDC);

}

__declspec(naked) void DetectorWindowCreateTreeViewHook() {

	__asm {
		pushad
		push	eax
		call	DetectorWindowCreateTreeView
		pop		eax
		popad
		mov     ecx, [ebp - 0x48]
		mov		[ecx + 0x0C], eax
		mov     esp, ebp
		pop     ebp
		jmp		Jumpers::DetectorWindow::CreateTreeViewReturn
	}

}

void DetectorWindowDumpAttributes(HWND TreeView, UInt32 Msg, WPARAM wParam, LPTVINSERTSTRUCTA lParam) {

	TVITEMEXA Item = { NULL };
	char T[260] = { '\0' };

	Item.pszText = T;
	Item.mask = TVIF_TEXT;
	Item.hItem = (HTREEITEM)SendMessageA(TreeView, TVM_GETNEXTITEM, TVGN_PARENT, (LPARAM)lParam->hParent);
	Item.cchTextMax = 260;
	SendMessageA(TreeView, TVM_GETITEMA, 0, (LPARAM)&Item);
	if (!memcmp(Item.pszText, "Pass", 4))
		SendMessageA(TreeView, TVM_DELETEITEM, 0, (LPARAM)lParam->hParent);
	else
		if (strlen(Item.pszText)) SendMessageA(TreeView, Msg, wParam, (LPARAM)lParam);

}

__declspec(naked) void DetectorWindowDumpAttributesHook() {

	__asm {
		call	DetectorWindowDumpAttributes
		add		esp, 16
		jmp		Jumpers::DetectorWindow::DumpAttributesReturn
	}

}

__declspec(naked) void DetectorWindowConsoleCommandHook() {

	__asm {
		call	DWNode::Create
		jmp		Jumpers::DetectorWindow::ConsoleCommandReturn
	}

}

// Enables culling of muzzle flashes so they don't stay after firing
void __fastcall MuzzleLightCullingFix(MuzzleFlash* This) {
	if (This->light) {
		if (!This->bEnabled) {
			This->light->m_flags |= 1;
		}
		else {
			This->light->m_flags &= ~1;
		}
	}
	ThisCall(0x9BB8A0, This);
}

BSFogProperty* __cdecl ShadowSceneNode__GetFogPropertyEx(UInt32 aeType) {
	if (TheShaderManager->Effects.VolumetricFog->Enabled && !TheShaderManager->GameState.isUnderwater) {
		aeType = 1;  // Use UI scene node and thus render no fog.
	}

	return BSShaderManager::GetShadowSceneNode(static_cast<BSShaderManager::SceneGraphType>(aeType))->fogProperty;
}

NiPoint2* __fastcall WaterFogRemover(NiPoint2* point, void*, float x, float y)
{
	point->x = 0.f;
	point->y = 0.f;
	return point;
}

// Compatibility patch for DXVK 16bits buffer upgrade.
typedef bool(__cdecl* DisableFormatUpgradeFunc)();
typedef bool(__cdecl* EnableFormatUpgradeFunc)();

BSRenderedTexture* (__cdecl* CreateBSRenderedTexture)(BSString*, const UInt32, const UInt32, NiTexture::FormatPrefs*, UInt32, bool, NiDepthStencilBuffer*, UInt32, UInt32) = (BSRenderedTexture * (__cdecl*)(BSString*, const UInt32, const UInt32, NiTexture::FormatPrefs*, UInt32, bool, NiDepthStencilBuffer*, UInt32, UInt32))Hooks::CreateRenderedTexture;
BSRenderedTexture* __cdecl CreateSaveTextureHook(BSString* apName, const UInt32 uiWidth, const UInt32 uiHeight, NiTexture::FormatPrefs* kPrefs, 
	UInt32 eMSAAPref, bool bUseDepthStencil, NiDepthStencilBuffer* pkDSBuffer, UInt32 a7, UInt32 uiBackgroundColor) {
	HMODULE hDLL = GetModuleHandle(L"d3d9.dll");

	// If the loaded library is DXVK-HDR (https://github.com/EndlesslyFlowering/dxvk), these will pass
	DisableFormatUpgradeFunc disable = (DisableFormatUpgradeFunc)GetProcAddress(hDLL, "DXVK_D3D9_HDR_DisableRenderTargetUpgrade");
	EnableFormatUpgradeFunc enable = (DisableFormatUpgradeFunc)GetProcAddress(hDLL, "DXVK_D3D9_HDR_EnableRenderTargetUpgrade");

	if (disable)
		disable(); // Temporarily disable the format upgrade for the texture
	BSRenderedTexture* pTexture = CreateBSRenderedTexture(apName, uiWidth, uiHeight, kPrefs, eMSAAPref, bUseDepthStencil, pkDSBuffer, a7, uiBackgroundColor);
	if (enable)
		enable(); // Restore the format upgrade functionality 

	return pTexture;
}

// 0xE69660
bool __fastcall NiDX9Renderer__Do_EndFrame(NiDX9Renderer* apThis, void*) {
	bool bResult = ThisStdCall<bool>(0xE69660, apThis);
	StartupTrace::FirstFrame();

	// Reload effects if queued.
	if (TheShaderManager && TheShaderManager->EffectReloadQueued) {
		TheShaderManager->ReloadEffects();
		TheShaderManager->EffectReloadQueued = false;
	}

	return bResult;
}


// Code to increase all lights strength
//__forceinline NiVector4* GetConstant(int index) {
//	return &((NiVector4*)0x11FA0C0)[index];
//}
//
//__forceinline NiColorAlpha* GetLightConstant(int index) {
//	return reinterpret_cast<NiColorAlpha*>(GetConstant(index));
//}
//
//__forceinline void ScaleColor(NiColorAlpha* Color, float scale) {
//	Color->r *= scale;
//	Color->g *= scale;
//	Color->b *= scale;
//}
//
//void __fastcall ShadowLightShader__UpdateLights(void* apThis, void*, void* apShaderProp, void* apRenderPass, D3DXMATRIX aMatrix, void* apTransform, UInt32 aeRenderPassType, void* apSkinInstance) {
//	ThisCall(0xB78A90, apThis, apShaderProp, apRenderPass, aMatrix, apTransform, aeRenderPassType, apSkinInstance);
	//Logger::Log("scaling light by %f", TheShaderManager->ShaderConst.HDR.PointLightMult);
	//NiColorAlpha* pColor;

	// ambient light is constant 0
	//ScaleColor(GetLightConstant(0), TheShaderManager->ShaderConst.HDR.PointLightMult);

	// pointlight registers go from 0 to 10
	//for (UInt32 i = 0; i < 12; i++) {
	//	ScaleColor(GetLightConstant(i), TheShaderManager->ShaderConst.HDR.PointLightMult);
	//}

	// emittance color is index 27
	//ScaleColor(GetLightConstant(27), TheShaderManager->ShaderConst.HDR.PointLightMult);
//}

