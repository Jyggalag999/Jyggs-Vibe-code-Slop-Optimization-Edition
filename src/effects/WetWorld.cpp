#include "WetWorld.h"
#include "../core/GpuProfiler.h"

void WetWorldEffect::UpdateConstants() {
	// Rain fall & puddles
	if (TheShaderManager->GameState.isRainy && Constants.PuddlesAnimator.switched == false) {
		// it just started raining
		Constants.PuddlesAnimator.switched = true;
		Constants.PuddlesAnimator.Start(increaseRate, 1);
	}
	else if (!TheShaderManager->GameState.isRainy && Constants.PuddlesAnimator.switched) {
		// it just stopped raining
		Constants.PuddlesAnimator.switched = false;
		Constants.PuddlesAnimator.Start(decreaseRate, 0);
	}
	Constants.Data.x = TheShaderManager->Effects.Rain->Constants.RainAnimator.GetValue();
	Constants.Data.y = TheShaderManager->GameState.isRainy;
	Constants.Data.z = Constants.PuddlesAnimator.GetValue();

	if (Constants.Data.x || Constants.Data.z) TheShaderManager->orthoRequired = true; // mark ortho map calculation as necessary
}

void WetWorldEffect::UpdateSettings() {
	increaseRate = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "Increase");
	decreaseRate = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "Decrease");

	Constants.Coeffs.x = max(TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "PuddleRoughness"), 0.001f);
	Constants.Coeffs.y = max(TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "WetRoughness"), 0.001f);
	Constants.Data.w = TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "Amount");
	keepComposite = TheSettingManager->GetSettingI("Shaders.WetWorld.Main", "KeepComposite") != 0;
}

void WetWorldEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_WetWorldCoeffs", &Constants.Coeffs);
	TheShaderManager->RegisterConstant("TESR_WetWorldData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_WetWorldLights", &Constants.Lights);
}

void WetWorldEffect::RegisterTextures() {
	// created on first use at the ortho map's size (EnsureMask); the name must exist before the effect is loaded
	TheTextureManager->RegisterTexture("TESR_WetMaskBuffer", (IDirect3DBaseTexture9**)&MaskTexture);
}

void WetWorldEffect::ReleaseMask() {
	if (MaskSurface) { MaskSurface->Release(); MaskSurface = nullptr; }
	if (MaskTexture) { MaskTexture->Release(); MaskTexture = nullptr; }
	if (TempSurface) { TempSurface->Release(); TempSurface = nullptr; }
	if (TempTexture) { TempTexture->Release(); TempTexture = nullptr; }
	maskResolution = 0;
	maskValid = false;
}

bool WetWorldEffect::EnsureMask(IDirect3DDevice9* Device, int Resolution) {
	if (MaskTexture && TempTexture && maskResolution == Resolution) return true;
	ReleaseMask();
	if (FAILED(Device->CreateTexture(Resolution, Resolution, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F, D3DPOOL_DEFAULT, &MaskTexture, NULL)) ||
		FAILED(Device->CreateTexture(Resolution, Resolution, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F, D3DPOOL_DEFAULT, &TempTexture, NULL))) {
		Logger::Log("[ERROR] : WetWorld could not create the puddle mask targets (%i x %i)", Resolution, Resolution);
		ReleaseMask();
		return false;
	}
	MaskTexture->GetSurfaceLevel(0, &MaskSurface);
	TempTexture->GetSurfaceLevel(0, &TempSurface);
	maskResolution = Resolution;
	Logger::Log("WetWorld puddle mask: %i x %i (ortho map size)", Resolution, Resolution);
	return true;
}

/*
* Renders the puddle mask (technique 0: crease test + two blurs) into the mask target, in ortho UV space.
*/
void WetWorldEffect::UpdateMask(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget) {
	GpuScope maskScope(Device, "WetWorld.Mask");
	Effect->SetTechnique(Effect->GetTechnique(0));
	SetCT();
	UINT Passes = 0;
	if (SUCCEEDED(Effect->Begin(&Passes, NULL))) {
		for (UINT p = 0; p < Passes; p++) {
			// pass 0 reads the ortho map and writes the mask, pass 1 blurs mask -> temp, pass 2 blurs temp -> mask (s0 is the blur source)
			Device->SetRenderTarget(0, p == 1 ? TempSurface : MaskSurface);
			Effect->BeginPass(p);
			if (p == 1) Device->SetTexture(0, MaskTexture);
			else if (p == 2) Device->SetTexture(0, TempTexture);
			Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
			Effect->EndPass();
		}
		Effect->End();
	}
	Device->SetRenderTarget(0, RenderTarget);
}

void WetWorldEffect::Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) {
	if (!Enabled || Effect == nullptr || !ShouldRender()) {
		renderTime = 0.0f;
		return;
	}
	GpuScope gpuScope(Device, Name);

	const int resolution = TheShaderManager->Effects.ShadowsExteriors->Settings.OrthoMap.Resolution;
	if (resolution > 0 && EnsureMask(Device, resolution)) {
		// the mask follows the ortho map (same UV space): rebuild when it was redrawn, or when the rain amount (the crease radius) moved
		const float amount = Constants.Data.z;
		if (!maskValid || lastOrthoRedraw != TheShadowManager->OrthoRedrawCount || fabsf(amount - lastPuddleAmount) > 0.05f) {
			UpdateMask(Device, RenderTarget);
			maskValid = true;
			lastOrthoRedraw = TheShadowManager->OrthoRedrawCount;
			lastPuddleAmount = amount;
		}
	}
	else return; // no mask target: nothing sensible to draw

	EffectRecord::Render(Device, RenderTarget, RenderedSurface, 1, ClearRenderTarget, SourceBuffer); // technique 1: scene shading
}

bool WetWorldEffect::ShouldRender() { 
	return (Constants.Data.x || Constants.Data.z) && TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater;
};