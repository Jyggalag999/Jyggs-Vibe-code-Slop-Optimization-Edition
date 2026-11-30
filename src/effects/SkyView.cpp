#include "SkyView.h"
#include "../core/GpuProfiler.h"

void SkyViewEffect::RegisterTextures() {
	TheTextureManager->InitTexture("TESR_SkyViewLUT", &Textures.TableTexture, &Textures.TableSurface, 128, 64, D3DFMT_A16B16G16R16F);
}

bool SkyViewEffect::ShouldRender() {
	SkyShaders* sky = TheShaderManager->Shaders.Sky;
	return Enabled && Effect && Textures.TableSurface && sky && sky->PhysicalSettings.Enabled && sky->Constants.PhysSky.x > 0.0f &&
		TheShaderManager->GameState.isExterior;
}

// The table only depends on the sun's height and the haze: redrawn when either moves (and every 120 frames, in case the surface was lost).
void SkyViewEffect::RenderTable(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget) {
	SkyShaders* sky = TheShaderManager->Shaders.Sky;
	const float sunZ = sky->Constants.PhysSkySun.z, haze = sky->Constants.PhysSky.w;
	if (fabsf(sunZ - builtSunZ) < 0.0005f && haze == builtHaze && ++framesSinceBuilt < 120) return;
	GpuScope gpuScope(Device, Name);
	TheShaderManager->RenderEffectToRT(Textures.TableSurface, this, false, 0);
	Device->SetRenderTarget(0, RenderTarget);
	builtSunZ = sunZ;
	builtHaze = haze;
	framesSinceBuilt = 0;
}
