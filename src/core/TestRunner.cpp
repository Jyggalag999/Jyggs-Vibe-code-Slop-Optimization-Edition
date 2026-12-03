#ifdef NVR_DEV
// DEV ONLY - remove before publishing (see _PLAN/TEST_RUNNER.md).
#include "TestRunner.h"
#include "Locations/LocationApply.h"
#include "BenchFrame.h"
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace {
	struct State {
		bool						Started = false;
		bool						Finished = false;
		std::vector<std::string>	Lines;
		size_t						Next = 0;
		unsigned long long			WaitUntil = 0;
		unsigned long long			ReadySince = 0;
		std::string					ShotPending;	// screenshot name waiting for the next rendered frame
		unsigned					ShotFrames = 0;
		bool						ShotUI = false;	// name starts with "menu": taken after the ImGui menu is drawn (OnUIRendered)
		std::unordered_map<std::string, TestRunner::Command> Commands;
	};
	State& S() { static State s; return s; }

	std::string Lower(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }

	std::vector<std::string> Split(const std::string& line) {
		std::vector<std::string> out;
		std::istringstream in(line);
		std::string w;
		while (in >> w) out.push_back(w);
		return out;
	}

	std::string Rest(const std::string& line, size_t words) {	// the line after its first <words> words
		size_t p = 0;
		for (size_t i = 0; i < words; i++) {
			p = line.find_first_not_of(" \t", p);
			if (p == std::string::npos) return std::string();
			p = line.find_first_of(" \t", p);
			if (p == std::string::npos) return std::string();
		}
		p = line.find_first_not_of(" \t", p);
		return p == std::string::npos ? std::string() : line.substr(p);
	}

	const char* kFolder = "Data\\NVR_Tests\\";

	bool Load(const std::string& asFile) {
		std::ifstream f(std::string(kFolder) + asFile);
		if (!f) { Logger::Log("[Test] could not open %s%s", kFolder, asFile.c_str()); return false; }
		std::string line;
		while (std::getline(f, line)) {
			if (!line.empty() && line.back() == '\r') line.pop_back();
			size_t s = line.find_first_not_of(" \t");
			if (s == std::string::npos || line[s] == '#') continue;
			S().Lines.push_back(line.substr(s));
		}
		Logger::Log("[Test] start %s (%zu steps) build %s %s", asFile.c_str(), S().Lines.size(), __DATE__, __TIME__);
		return true;
	}

	// Where the player is, read-only (no hooks). Same format as the p84-features branch.
	void LogWhereImpl(char* out, size_t n) {
		TESObjectCELL* cell = Player->parentCell;
		const char* ws = nullptr;
		if (TESWorldSpace* w = Player->GetWorldSpace()) ws = w->GetEditorName();
		const char* cn = cell->GetEditorName();
		char grid[40] = "";
		if (!cell->IsInterior() && cell->coords) sprintf_s(grid, " grid %d,%d", (int)cell->coords->x, (int)cell->coords->y);
		sprintf_s(out, n, "worldspace %s cell %s%s pos %.0f,%.0f,%.0f",
			(ws && *ws) ? ws : "none", (cn && *cn) ? cn : "wilderness", grid,
			Player->pos.x, Player->pos.y, Player->pos.z);
	}
	void LogWhere() {
		if (!Player || !Player->parentCell) { Logger::Log("[Test] where: worldspace none cell none grid n/a pos n/a"); return; }
		char buf[256] = "";
		__try { LogWhereImpl(buf, sizeof(buf)); }
		__except (EXCEPTION_EXECUTE_HANDLER) { Logger::Log("[Test] where: FAILED (exception reading the cell)"); return; }
		Logger::Log("[Test] where: %s", buf);
	}

	// One script line. Returns false to stop the run.
	bool Run(const std::string& line) {
		State& s = S();
		const std::vector<std::string> w = Split(line);
		if (w.empty()) return true;
		const std::string cmd = Lower(w[0]);
		Logger::Log("[Test] step %zu: %s", s.Next, line.c_str());

		if (cmd == "echo") {
			Logger::Log("[Test] == %s", Rest(line, 1).c_str());
			if (w.size() >= 3 && Lower(w[1]) == "state") Bench::SetState(w[2].c_str());	// bench window label
			LogWhere();
			return true;
		}
		if (cmd == "end") return false;
		if (cmd == "wait") {
			float seconds = w.size() > 1 ? (float)atof(w[1].c_str()) : 1.0f;
			s.WaitUntil = GetTickCount64() + (unsigned long long)(seconds * 1000.0f);
			return true;
		}
		if (cmd == "set" && w.size() >= 4) {
			const std::string value = Rest(line, 3);
			int type = TheSettingManager->GetSettingType(w[1].c_str(), w[2].c_str());
			if (type < 0) { Logger::Log("[Test] FAIL unknown setting %s %s", w[1].c_str(), w[2].c_str()); return true; }
			if (type == SettingManager::Configuration::NodeType::String) {
				std::string copy = value;
				TheSettingManager->SetSettingS(w[1].c_str(), w[2].c_str(), &copy[0]);
			}
			else {
				std::string l = Lower(value);
				float v = l == "true" ? 1.0f : (l == "false" ? 0.0f : (float)atof(value.c_str()));
				TheSettingManager->SetSettingF(w[1].c_str(), w[2].c_str(), v);
			}
			return true;
		}
		if (cmd == "console" && w.size() >= 2) {
			const std::string c = Rest(line, 1);
			if (!LocationManager::RunConsoleLine(c.c_str())) Logger::Log("[Test] FAIL console '%s'", c.c_str());
			return true;
		}
		if (cmd == "reload") { if (TheLocationManager) TheLocationManager->Reload(); return true; }
		if (cmd == "screenshot" && w.size() >= 2) { s.ShotPending = w[1]; s.ShotFrames = 0; s.ShotUI = w[1].compare(0, 4, "menu") == 0; return true; }
		if (cmd == "compare" || cmd == "expect") return true;	// read by the report script from the step line

		auto it = s.Commands.find(cmd);
		if (it != s.Commands.end()) {
			std::string message;
			const bool ok = it->second(std::vector<std::string>(w.begin() + 1, w.end()), message);
			Logger::Log("[Test] %s %s: %s", ok ? "ok" : "FAIL", cmd.c_str(), message.c_str());
			return true;
		}
		Logger::Log("[Test] FAIL unknown command '%s'", w[0].c_str());
		return true;
	}
}

void TestRunner::Register(const char* asName, const Command& aCommand) {
	S().Commands[Lower(asName)] = aCommand;
}

bool TestRunner::Running() {
	return S().Started && !S().Finished;
}

void TestRunner::Update() {
	State& s = S();
	if (s.Finished) return;
	if (!s.Started) {
		char script[80];
		TheSettingManager->GetSettingS("Main.Develop.Main", "TestScript", script);
		if (!script[0] || script[0] == '"') { Logger::Log("[Test] off (TestScript '%s')", script); s.Finished = true; return; }	// off: never checked again this session
		// Start 5 s after the player is in the world with no menu open (a save is loaded).
		const bool ready = Player && Player->parentCell && InterfaceManager && InterfaceManager->IsActive(Menu::MenuType::kMenuType_None);
		static ULONGLONG lastWhy = 0;
		if (!ready && GetTickCount64() - lastWhy > 30000) {	// why it has not started yet (once per 30 s)
			lastWhy = GetTickCount64();
			Logger::Log("[Test] waiting for %s: player %d cell %d interface %d no-menu %d top menu %u", script, Player != nullptr, Player && Player->parentCell != nullptr,
				InterfaceManager != nullptr, InterfaceManager && InterfaceManager->IsActive(Menu::MenuType::kMenuType_None), InterfaceManager ? (UInt32)InterfaceManager->menuStack[0] : 0u);
		}
		if (!ready) { s.ReadySince = 0; return; }
		if (!s.ReadySince) s.ReadySince = GetTickCount64();
		if (GetTickCount64() - s.ReadySince < 5000) return;
		s.Started = true;
		if (!Load(script)) { s.Finished = true; return; }
	}
	if (!s.ShotPending.empty()) {	// wait for the screenshot (OnFrameRendered); give up after 120 frames
		if (++s.ShotFrames > 120) { Logger::Log("[Test] FAIL screenshot %s was not taken", s.ShotPending.c_str()); s.ShotPending.clear(); }
		return;
	}
	if (s.WaitUntil && GetTickCount64() < s.WaitUntil) return;
	s.WaitUntil = 0;
	while (s.Next < s.Lines.size()) {
		const std::string line = s.Lines[s.Next++];
		if (!Run(line)) { s.Next = s.Lines.size(); break; }
		if (s.WaitUntil || !s.ShotPending.empty()) return;	// later frames continue
	}
	s.Finished = true;
	Logger::Log("[Test] done");
}

void TestRunner::OnFrameRendered(IDirect3DSurface9* apSurface) {
	State& s = S();
	if (s.ShotPending.empty() || s.ShotUI || !apSurface) return;
	CreateDirectoryA("Data\\NVR_Tests", nullptr);
	CreateDirectoryA("Data\\NVR_Tests\\shots", nullptr);
	const std::string path = std::string(kFolder) + "shots\\" + s.ShotPending + ".png";
	HRESULT hr = D3DXSaveSurfaceToFileA(path.c_str(), D3DXIFF_PNG, apSurface, nullptr, nullptr);
	Logger::Log("[Test] %s screenshot %s", SUCCEEDED(hr) ? "ok" : "FAIL", path.c_str());
	s.ShotPending.clear();
}

// Called by GameMenuManager::Render after the ImGui menu is drawn: takes a pending "menu*" screenshot of the back buffer (scene + menu).
void TestRunner::OnUIRendered() {
	State& s = S();
	if (s.ShotPending.empty() || !s.ShotUI) return;
	IDirect3DSurface9* back = nullptr;
	if (FAILED(TheRenderManager->device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back) return;
	CreateDirectoryA("Data\NVR_Tests", nullptr);
	CreateDirectoryA("Data\NVR_Tests\shots", nullptr);
	const std::string path = std::string(kFolder) + "shots\\" + s.ShotPending + ".png";
	HRESULT hr = D3DXSaveSurfaceToFileA(path.c_str(), D3DXIFF_PNG, back, nullptr, nullptr);
	Logger::Log("[Test] %s screenshot (with menu) %s", SUCCEEDED(hr) ? "ok" : "FAIL", path.c_str());
	back->Release();
	s.ShotPending.clear();
	s.ShotUI = false;
}
#endif // NVR_DEV
