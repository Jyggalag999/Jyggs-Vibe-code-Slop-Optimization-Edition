#include "CompileSplash.h"
#include <d3dx9core.h>
#include <set>

namespace {
	bool Finished = false;
	unsigned Processed = 0;	// shaders + effects handled (compiled or from the cache)
	unsigned Compiled = 0;
	unsigned Total = 0;		// 0 until counted
	ULONGLONG LastDraw = 0;
	ID3DXFont* TitleFont = NULL;
	ID3DXFont* TextFont = NULL;
	bool FontFailed = false;

	bool Exists(const std::string& Path) {
		DWORD a = GetFileAttributesA(Path.c_str());
		return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
	}

	// Same rules as ShaderManager::LoadShader / ShaderRecord::LoadShader: a game shader name loads when it belongs to a
	// collection and its template (if it has one) or its own <name>.hlsl exists, once each for the default, Exteriors
	// and Interiors folders. Effects: one per <name>.fx.hlsl.
	unsigned CountTotal() {
		std::set<std::string> names;
		const char* subs[3] = { "", "Exteriors\\", "Interiors\\" };
		// Effects load before the shader collections are registered, so count with a temporary set of our own
		// (constructing one only reads its menu switch) and the loader's own matching rule.
		WaterShaders water; TonemappingShaders tonemapping; POMShaders pom; PBRShaders pbr; SkyShaders sky;
		SkinShaders skin; GrassShaders grass; TerrainShaders terrain;
		ShaderManager::ShadersStruct s{ &water, &tonemapping, &pom, &pbr, NULL, &sky, &skin, &grass, &terrain };
		ShaderCollection* collections[] = { s.Water, s.Tonemapping, s.POM, s.PBR, s.Sky, s.Skin, s.Grass, s.Terrain };

		for (ShaderCollection* c : collections) {
			for (auto& [name, temp] : c->Templates()) {
				std::string n(name);
				if (!temp.Name || ShaderManager::MatchShaderCollection(s, n.c_str()) != c) continue;
				for (const char* sub : subs)
					if (Exists(std::string(ShadersPath) + sub + temp.Name + ".hlsl")) names.insert(sub + n);
			}
		}
		for (const char* sub : subs) {
			WIN32_FIND_DATAA f;
			HANDLE h = FindFirstFileA((std::string(ShadersPath) + sub + "*.hlsl").c_str(), &f);
			if (h == INVALID_HANDLE_VALUE) continue;
			do {
				std::string n(f.cFileName);
				n.resize(n.size() - 5);	// drop ".hlsl"
				if (n.find(".vso") == std::string::npos && n.find(".pso") == std::string::npos) continue;	// templates
				ShaderCollection* c = ShaderManager::MatchShaderCollection(s, n.c_str());
				if (c && c->GetTemplate(n.c_str()).Name == NULL) names.insert(sub + n);
			} while (FindNextFileA(h, &f));
			FindClose(h);
		}

		// Shaders our own code loads by name from a subfolder (Shadows\, Bink\...): every .hlsl in a folder that is not
		// Includes, Cache or the Exteriors/Interiors variants above.
		{
			WIN32_FIND_DATAA d;
			HANDLE hd = FindFirstFileA((std::string(ShadersPath) + "*").c_str(), &d);
			if (hd != INVALID_HANDLE_VALUE) {
				do {
					if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || d.cFileName[0] == '.') continue;
					const std::string dir(d.cFileName);
					if (!_stricmp(dir.c_str(), "Includes") || !_strnicmp(dir.c_str(), "Cache", 5) || !_stricmp(dir.c_str(), "Exteriors") || !_stricmp(dir.c_str(), "Interiors")) continue;	// Cache*: also renamed cache copies
					WIN32_FIND_DATAA f;
					HANDLE h = FindFirstFileA((std::string(ShadersPath) + dir + "\\*.hlsl").c_str(), &f);
					if (h == INVALID_HANDLE_VALUE) continue;
					do names.insert(dir + "\\" + f.cFileName); while (FindNextFileA(h, &f));
					FindClose(h);
				} while (FindNextFileA(hd, &d));
				FindClose(hd);
			}
		}

		unsigned effects = 0;
		WIN32_FIND_DATAA f;
		HANDLE h = FindFirstFileA((std::string(EffectsPath) + "*.fx.hlsl").c_str(), &f);
		if (h != INVALID_HANDLE_VALUE) {
			do effects++; while (FindNextFileA(h, &f));
			FindClose(h);
		}
		Logger::Log("CompileSplash: %u shaders + %u effects to load", (unsigned)names.size(), effects);
		return (unsigned)names.size() + effects;
	}

	void Draw(IDirect3DDevice9* device) {
		if (FontFailed) return;
		if (!TitleFont || !TextFont) {
			if (FAILED(D3DXCreateFontA(device, 34, 0, FW_BOLD, 1, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Segoe UI", &TitleFont)) ||
				FAILED(D3DXCreateFontA(device, 22, 0, FW_NORMAL, 1, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Segoe UI", &TextFont))) {
				Logger::Log("CompileSplash: could not create the font, no compile screen");
				FontFailed = true;
				return;
			}
		}

		// Draw to the back buffer, then put back whatever render target and viewport were bound.
		IDirect3DSurface9* backBuffer = NULL;
		IDirect3DSurface9* oldTarget = NULL;
		D3DVIEWPORT9 oldViewport;
		if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer))) return;
		device->GetRenderTarget(0, &oldTarget);
		device->GetViewport(&oldViewport);
		device->SetRenderTarget(0, backBuffer);

		D3DSURFACE_DESC desc;
		backBuffer->GetDesc(&desc);
		const LONG w = (LONG)desc.Width, mid = (LONG)desc.Height / 2;
		const unsigned total = Total > Processed ? Total : Processed;
		const float done = total ? (float)Processed / total : 0.0f;

		// Bar: grey frame, dark inside, blue fill.
		const LONG barW = w / 2, barH = 22, x0 = (w - barW) / 2, y0 = mid + 4;
		D3DRECT frame = { x0 - 2, y0 - 2, x0 + barW + 2, y0 + barH + 2 };
		D3DRECT inside = { x0, y0, x0 + barW, y0 + barH };
		D3DRECT fill = { x0, y0, x0 + (LONG)(barW * done), y0 + barH };
		device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 0), 1.0f, 0);
		device->Clear(1, &frame, D3DCLEAR_TARGET, D3DCOLOR_XRGB(110, 110, 110), 1.0f, 0);
		device->Clear(1, &inside, D3DCLEAR_TARGET, D3DCOLOR_XRGB(20, 20, 20), 1.0f, 0);
		if (fill.x2 > fill.x1) device->Clear(1, &fill, D3DCLEAR_TARGET, D3DCOLOR_XRGB(60, 140, 255), 1.0f, 0);

		if (SUCCEEDED(device->BeginScene())) {
			RECT title = { 0, mid - 80, w, mid - 40 };
			RECT status = { 0, mid - 36, w, mid - 6 };
			RECT note = { 0, y0 + barH + 12, w, y0 + barH + 42 };
			char text[160];
			sprintf_s(text, "Compiling shaders...  %u / %u  (%d%%)", Processed, total, (int)(done * 100.0f));
			TitleFont->DrawTextA(NULL, "NVGX: New Vegas Graphics Extender", -1, &title, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP, D3DCOLOR_XRGB(90, 170, 255));
			TextFont->DrawTextA(NULL, text, -1, &status, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP, D3DCOLOR_XRGB(230, 230, 230));
			TextFont->DrawTextA(NULL, "Only on the first start or after an update or settings change. The game has not frozen.", -1, &note, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP, D3DCOLOR_XRGB(150, 150, 150));
			device->EndScene();
		}
		device->Present(NULL, NULL, NULL, NULL);

		device->SetRenderTarget(0, oldTarget ? oldTarget : backBuffer);
		device->SetViewport(&oldViewport);
		if (oldTarget) oldTarget->Release();
		backBuffer->Release();
	}
}

void CompileSplash::Tick(bool Compiling) {
	if (Finished) return;
	Processed++;
	if (Compiling) Compiled++;
	if (!Compiled || !TheRenderManager || !TheRenderManager->device || !TheShaderManager) return;	// nothing compiles: no screen
	if (!Total) Total = CountTotal();

	// Lets Windows see the game is alive, so it does not swap the window for a "Not responding" ghost.
	MSG msg;
	PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE);

	const ULONGLONG now = GetTickCount64();
	if (Compiled > 1 && now - LastDraw < 100) return;
	LastDraw = now;
	if (TheRenderManager->device->TestCooperativeLevel() != D3D_OK) return;
	Draw(TheRenderManager->device);
}

void CompileSplash::Done() {
	if (Finished) return;
	Finished = true;
	if (Compiled) Logger::Log("CompileSplash: %u of %u counted shaders/effects loaded before the first frame, %u compiled", Processed, Total, Compiled);
	if (TitleFont) { TitleFont->Release(); TitleFont = NULL; }
	if (TextFont) { TextFont->Release(); TextFont = NULL; }
}
