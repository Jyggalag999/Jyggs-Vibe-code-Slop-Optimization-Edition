#ifdef NVR_DEV
// DEV ONLY - remove before publishing (see _PLAN/TEST_RUNNER.md).
// Test runner commands for Locations, weather presets, time slots and the LUT effect.
#include "LocationApply.h"
#include "../TestRunner.h"
#include "../Occlusion/Occlusion.h"
#include "../GameMenuManager.h"
#include "../Menu/MenuUI.h"
#include "../Menu/PresetsPage.h"
#include "../Menu/MenuBackend.h"
#include "../OurFeatures.h"
#include <fstream>

using namespace Locations;

namespace {
	typedef std::vector<std::string> Args;

	std::string Join(const std::vector<std::string>& v) {
		std::string s;
		for (auto& x : v) s += (s.empty() ? "" : " > ") + x;
		return s.empty() ? "-" : s;
	}

	const char* WeatherTypeName(UInt8 t) {
		switch (t) {
		case TESWeather::WeatherType::kType_Pleasant: return "pleasant";
		case TESWeather::WeatherType::kType_Cloudy: return "cloudy";
		case TESWeather::WeatherType::kType_Rainy: return "rainy";
		case TESWeather::WeatherType::kType_Snow: return "snow";
		}
		return "none";
	}

	std::string CurrentWeather() { return TheLocationManager ? TheLocationManager->GetStatus().Weather : std::string(); }

	// Paths for writefile / deletefile: only under the Cartographer config and KEYWORDS folders.
	bool SafePath(const std::string& asPath) {
		std::string l = asPath;
		for (char& c : l) { c = (char)tolower((unsigned char)c); if (c == '/') c = '\\'; }
		if (l.find("..") != std::string::npos || l.find(':') != std::string::npos) return false;
		return l.rfind("config\\cartographer\\", 0) == 0 || l.rfind("keywords\\", 0) == 0;
	}
}

void RegisterLocationTests() {
	// occlusion on|off: built-in occlusion hiding, like its hotkey
	TestRunner::Register("occlusion", [](const Args& a, std::string& m) {
		if (a.empty()) { m = "usage: occlusion on|off"; return false; }
		Occlusion::SetCulling(_stricmp(a[0].c_str(), "off") != 0);
		m = "occlusion " + a[0];
		return true;
	});
	// forceweather <editorID>
	TestRunner::Register("forceweather", [](const Args& a, std::string& m) {
		if (a.empty()) { m = "usage: forceweather <editorID> [pleasant|cloudy|rainy|snow]"; return false; }
		TESWeather* w = (TESWeather*)DataHandler->GetFormByName(a[0].c_str(), TESForm::FormType::kFormType_Weather);
		if (!w || !Tes || !Tes->sky) { m = "no weather " + a[0]; return false; }
		Tes->sky->ForceWeather(w);
		const char* got = WeatherTypeName(w->GetWeatherType());
		char buf[256];
		sprintf_s(buf, "%s form %08X '%s' type %s", a[0].c_str(), ((TESForm*)w)->refID, ((TESForm*)w)->GetEditorName() ? ((TESForm*)w)->GetEditorName() : "", got);
		m = buf;
		if (a.size() > 1 && _stricmp(a[1].c_str(), got) != 0) {
			m += std::string(" WARNING: expected type ") + a[1] + ", so the game will not treat it as that (isRainy/isSnow follow the type)";
			Logger::Log("[Test] WARNING: forceweather %s", m.c_str());
		}
		return true;
	});
	// listweathers <pleasant|cloudy|rainy|snow|all>: every weather of that type with its form ID (log)
	TestRunner::Register("listweathers", [](const Args& a, std::string& m) {
		if (!DataHandler) { m = "no data"; return false; }
		const std::string want = a.empty() ? "all" : a[0];
		unsigned n = 0;
		for (TList<TESWeather>::Iterator Itr = DataHandler->weathers.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
			TESWeather* w = Itr.Get();
			const char* t = WeatherTypeName(w->GetWeatherType());
			if (_stricmp(want.c_str(), "all") != 0 && _stricmp(want.c_str(), t) != 0) continue;
			const char* id = ((TESForm*)w)->GetEditorName();
			Logger::Log("[Test] weather %08X %s type %s", ((TESForm*)w)->refID, id && *id ? id : "(no editor id)", t);
			n++;
		}
		char buf[64];
		sprintf_s(buf, "%u weathers of type %s", n, want.c_str());
		m = buf;
		return true;
	});
	// savepreset <weather|current> [slot|-] [ws]
	TestRunner::Register("savepreset", [](const Args& a, std::string& m) {
		std::string weather = a.empty() || a[0] == "current" ? CurrentWeather() : a[0];
		std::string slot = a.size() > 1 && a[1] != "-" ? a[1] : std::string();
		bool ws = a.size() > 2 && a[2] == "ws";
		return TheLocationManager->SaveWeatherPreset(weather, slot, ws, m);
	});
	TestRunner::Register("dumpweathers", [](const Args&, std::string& m) { return TheLocationManager->DumpWeathers(m); });
	// slot <Dawn|Day|...|plain|none>: the slot preview (stays on while the runner runs, no menu needed)
	TestRunner::Register("slot", [](const Args& a, std::string& m) {
		std::string s = a.empty() || a[0] == "none" ? std::string() : (a[0] == "plain" ? std::string("Plain") : a[0]);
		TheLocationManager->SetSlotPreview(s);
		m = s.empty() ? "preview off" : s;
		return true;
	});
	// testhour <hour|off>: the hour time slots use, without touching the game clock (setting GameHour made the
	// game re-run every NPC schedule at once and crashed in its task queue during the first test run)
	TestRunner::Register("testhour", [](const Args& a, std::string& m) {
		float h = a.empty() || a[0] == "off" ? -1.0f : (float)atof(a[0].c_str());
		TheLocationManager->SetTestHour(h);
		m = h < 0.0f ? "off (game hour)" : a[0];
		return true;
	});
	// baseline: "the menu opened now" (values changed after this count as user edits for savepreset)
	TestRunner::Register("baseline", [](const Args&, std::string& m) { TheLocationManager->BeginEdit(); m = "taken"; return true; });
	TestRunner::Register("lutsave", [](const Args&, std::string& m) { return TheLocationManager->SaveLutToWeatherPreset(m); });
	TestRunner::Register("bake", [](const Args& a, std::string& m) {
		if (!TheShaderManager->Effects.Lut) { m = "no Lut effect"; return false; }
		return TheShaderManager->Effects.Lut->Bake(a.empty() ? std::string() : a[0], m);
	});
	TestRunner::Register("lutreset", [](const Args&, std::string& m) {
		if (TheShaderManager->Effects.Lut) TheShaderManager->Effects.Lut->ResetGrade();
		m = "grade neutral";
		return true;
	});
	// status: what Locations resolved, for the report
	TestRunner::Register("status", [](const Args&, std::string& m) {
		const LocationStatus& s = TheLocationManager->GetStatus();
		char buf[256];
		snprintf(buf, sizeof(buf), "target %s%s, weather %s (%s), blending %d %.0f%%, slots %s->%s %.0f%%%s",
			s.Target.c_str(), s.Interior ? " (interior)" : "", s.Weather.empty() ? "-" : s.Weather.c_str(), s.WeatherPlugin.c_str(),
			s.WeatherBlending ? 1 : 0, s.WeatherBlendT * 100.0f, s.TimeSlotsOn ? s.SlotA.c_str() : "-", s.TimeSlotsOn ? s.SlotB.c_str() : "-",
			s.TimeT * 100.0f, s.Preview.empty() ? "" : " (preview)");
		m = std::string(buf) + ", NVR stack " + Join(s.Features[FeatureNVR].stack) + ", weather presets " + Join(s.WeatherPresets) +
			", slot presets " + Join(s.SlotPresetsA);
		return true;
	});
	// menu <page>|close: opens the settings menu on a page ("@OurFeatures", "Shaders.Bloom", ...) so a screenshot shows it
	TestRunner::Register("menu", [](const Args& a, std::string& m) {
		if (a.empty()) { m = "usage: menu <page>|close"; return false; }
		if (a[0] == "close") { TheGameMenuManager->Enabled = false; m = "menu closed"; return true; }
		TheGameMenuManager->ActiveWindow = GameMenuManager::Window::Settings;
		TheGameMenuManager->Enabled = true;
		MenuUI::SelectPage(a[0].c_str());
		m = "menu open on " + a[0];
		return true;
	});
	// features: logs OurFeatures::Active() of every registry row (1 = the feature is active now)
	TestRunner::Register("features", [](const Args&, std::string& m) {
		int n;
		const OurFeatures::Feature* t = OurFeatures::Table(n);
		m = std::string("OriginalBehaviour=") + (TheSettingManager->Original() ? "1" : "0") + ", one [Test] feature line per row";
		for (int i = 0; i < n; i++) {
			char value[80];
			const bool has = TheSettingManager->Config.GetValue(t[i].keys[0].section, t[i].keys[0].key, value);
			Logger::Log("[Test] feature %s = %d%s", t[i].name, has ? (OurFeatures::Active(t[i].id) ? 1 : 0) : -1, has ? "" : " (key not on this branch)");
		}
		return true;
	});
	// effect <Name> on|off: like the menu's toggle (loads the effect when needed)
	TestRunner::Register("effect", [](const Args& a, std::string& m) {
		if (a.size() < 2) { m = "usage: effect <Name> on|off"; return false; }
		EffectRecord* e = TheShaderManager->GetEffectByName(a[0].c_str());
		if (!e) { m = "no effect " + a[0]; return false; }
		const bool want = a[1] == "on" || a[1] == "1" || a[1] == "true";
		if (e->Enabled != want) TheShaderManager->SwitchShaderStatus(a[0].c_str());
		m = a[0] + (e->Enabled ? " on" : " off");
		return e->Enabled == want;
	});
	// shader <Name> on|off: like the menu's toggle for a shader collection (PBR, Terrain, ...)
	TestRunner::Register("shader", [](const Args& a, std::string& m) {
		if (a.size() < 2) { m = "usage: shader <Name> on|off"; return false; }
		ShaderCollection* s = TheShaderManager->GetShaderCollectionByName(a[0].c_str());
		if (!s) { m = "no shader collection " + a[0]; return false; }
		const bool want = a[1] == "on" || a[1] == "1" || a[1] == "true";
		if (s->Enabled != want) TheShaderManager->SwitchShaderStatus(a[0].c_str());
		m = a[0] + (s->Enabled ? " on" : " off");
		return s->Enabled == want;
	});
	// menustate <Name>: the menu's switch state (GetMenuShaderEnabled, what the menu draws), the live effect/shader record, HasUserKey, one [Test] line
	TestRunner::Register("menustate", [](const Args& a, std::string& m) {
		if (a.empty()) { m = "usage: menustate <Name>"; return false; }
		EffectRecord* e = TheShaderManager->GetEffectByName(a[0].c_str());
		ShaderCollection* s = e ? nullptr : TheShaderManager->GetShaderCollectionByName(a[0].c_str());
		if (!e && !s) { m = "no effect or shader " + a[0]; return false; }
		const std::string st = "Shaders." + a[0] + ".Status";
		const bool menu = TheSettingManager->GetMenuShaderEnabled(a[0].c_str());
		const bool rec = e ? e->Enabled : s->Enabled;
		char buf[200];
		snprintf(buf, sizeof(buf), "%s menu=%d record=%d userkey=%d %s", a[0].c_str(), menu, rec, TheSettingManager->HasUserKey(st.c_str(), "Enabled") ? 1 : 0, menu == rec ? "OK" : "MISMATCH");
		m = buf;
		return menu == rec;
	});
	// menuaudit [Name...]: for every effect/shader on the menu (or the named ones): toggle twice like the menu switch and compare the menu state with the record each time
	TestRunner::Register("menuaudit", [](const Args& a, std::string& m) {
		StringList names;
		if (a.empty()) TheSettingManager->FillMenuSections(&names, "Shaders");
		else for (auto& n : a) names.push_back(n);
		int bad = 0, n = 0;
		for (const std::string& name : names) {
			EffectRecord* e = TheShaderManager->GetEffectByName(name.c_str());
			ShaderCollection* s = e ? nullptr : TheShaderManager->GetShaderCollectionByName(name.c_str());
			if (!e && !s) { Logger::Log("[Test] audit %s: not an effect or shader collection (skipped)", name.c_str()); continue; }
			n++;
			bool ok = true; char line[400]; int len = 0;
			for (int step = 0; step < 3; step++) {
				if (step) TheShaderManager->SwitchShaderStatus(name.c_str());
				const bool menu = TheSettingManager->GetMenuShaderEnabled(name.c_str());
				const bool rec = e ? e->Enabled : s->Enabled;
				len += snprintf(line + len, sizeof(line) - len, "%s menu=%d rec=%d%s", step ? " ->" : "", menu, rec, menu == rec ? "" : " MISMATCH");
				if (menu != rec) ok = false;
			}
			len += snprintf(line + len, sizeof(line) - len, " userkey=%d", TheSettingManager->HasUserKey(("Shaders." + name + ".Status").c_str(), "Enabled") ? 1 : 0);
			Logger::Log("[Test] audit %s %s: %s", e ? "effect" : "shader", name.c_str(), line);
			if (!ok) bad++;
		}
		char buf[80]; snprintf(buf, sizeof(buf), "%d checked, %d mismatches", n, bad);
		m = buf;
		return bad == 0;
	});
	// menuroundtrip pages|features|sun|style|lut: writes through the menu's own Commit path, reads back after reopening the page and after a reload, restores
	TestRunner::Register("menuroundtrip", [](const Args& a, std::string& m) {
		std::vector<std::string> lines;
		const bool ok = MenuUI::DevRoundTrip(a.empty() ? "" : a[0], lines);
		for (const std::string& l : lines) Logger::Log("[Test] roundtrip %s", l.c_str());
		m = ok ? "round trip OK" : "round trip FAILED";
		return ok;
	});
	// menuset <Section> <Key> <value>: a value written the way the menu's sliders write it (applied next frame)
	TestRunner::Register("menuset", [](const Args& a, std::string& m) {
		if (a.size() < 3) { m = "usage: menuset <Section> <Key> <value>"; return false; }
		const bool ok = MenuUI::DevSet(a[0], a[1], a[2]);
		m = a[0] + " " + a[1] + (ok ? " = " + a[2] : std::string(": unknown setting"));
		return ok;
	});
	// seethrough on|off: the menu's see-through edit mode (same as KeySeeThrough while the menu is open)
	TestRunner::Register("seethrough", [](const Args& a, std::string& m) {
		const bool want = !a.empty() && _stricmp(a[0].c_str(), "off") != 0;
		if (MenuBackend::SeeThrough() != want) MenuBackend::ToggleSeeThrough();
		m = std::string("see-through ") + (MenuBackend::SeeThrough() ? "on" : "off");
		return true;
	});
	// presetedit format|run|check|show|showempty|cleanup: the preset editor's NVR settings picker and typed values (PresetsPage.cpp)
	TestRunner::Register("presetedit", [](const Args& a, std::string& m) {
		const std::string mode = a.empty() ? "" : a[0];
		if (mode == "show" || mode == "showempty") TheGameMenuManager->Enabled = true;
		std::vector<std::string> lines;
		const bool ok = PresetsPage::DevTest(mode, lines);
		for (const std::string& l : lines) Logger::Log("[Test] presetedit %s", l.c_str());
		m = "presetedit " + mode + (ok ? " OK" : " FAILED");
		return ok;
	});
	// setplayerz <Section> <Key> [offset]: set a float setting to the player's height + offset (e.g. the fog base height)
	TestRunner::Register("setplayerz", [](const Args& a, std::string& m) {
		if (a.size() < 2 || !Player) { m = "usage: setplayerz <Section> <Key> [offset]"; return false; }
		float z = Player->pos.z + (a.size() > 2 ? (float)atof(a[2].c_str()) : 0.0f);
		TheSettingManager->SetSettingF(a[0].c_str(), a[1].c_str(), z);
		char buf[64];
		snprintf(buf, sizeof(buf), " = %g (player z %g)", z, Player->pos.z);
		m = a[0] + " " + a[1] + buf;
		return true;
	});
	// value <Section> <Key>: log a setting's current value
	TestRunner::Register("value", [](const Args& a, std::string& m) {
		if (a.size() < 2) { m = "usage: value <Section> <Key>"; return false; }
		char v[80];
		TheSettingManager->GetSettingS(a[0].c_str(), a[1].c_str(), v);
		int type = TheSettingManager->GetSettingType(a[0].c_str(), a[1].c_str());
		if (type != SettingManager::Configuration::NodeType::String) snprintf(v, sizeof(v), "%g", TheSettingManager->GetSettingF(a[0].c_str(), a[1].c_str()));
		m = a[0] + " " + a[1] + " = " + v;
		return true;
	});
	// writefile <path under Data> <text, \n = new line> / deletefile <path>: test presets and KEYWORDS files
	TestRunner::Register("writefile", [](const Args& a, std::string& m) {
		if (a.size() < 2 || !SafePath(a[0])) { m = "usage: writefile Config\\Cartographer\\... or KEYWORDS\\... <text>"; return false; }
		std::string text;
		for (size_t i = 1; i < a.size(); i++) text += (i > 1 ? " " : "") + a[i];
		for (size_t p; (p = text.find("\\n")) != std::string::npos;) text.replace(p, 2, "\r\n");
		std::ofstream f("Data\\" + a[0], std::ios::binary | std::ios::trunc);
		if (!f) { m = "could not write Data\\" + a[0]; return false; }
		f << text << "\r\n";
		m = "wrote Data\\" + a[0];
		return true;
	});
	TestRunner::Register("deletefile", [](const Args& a, std::string& m) {
		if (a.empty() || !SafePath(a[0])) { m = "usage: deletefile Config\\Cartographer\\... or KEYWORDS\\..."; return false; }
		const bool ok = DeleteFileA(("Data\\" + a[0]).c_str()) != 0;
		m = (ok ? "deleted Data\\" : "not found Data\\") + a[0];
		return true;
	});
}
#endif // NVR_DEV
