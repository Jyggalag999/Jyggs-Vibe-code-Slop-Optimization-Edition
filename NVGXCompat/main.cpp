// Compatibility stub, built as NewVegasReloaded.dll: lets mods that ask NVSE for a plugin named "NewVegasReloaded",
// or check that a module of that file name is loaded, see NVGX. It contains no NVR code, loads nothing and hooks nothing.
#include <windows.h>
#include "../src/base/NVGXVersion.h"

// The two fields NVSE reads back from NVSEPlugin_Query (PluginInfo in the NVSE plugin API).
struct PluginInfo {
	enum { kInfoVersion = 1 };
	unsigned long infoVersion;
	const char* name;
	unsigned long version;
};

extern "C" {

	bool NVSEPlugin_Query(const void*, PluginInfo* info) {
		info->infoVersion = PluginInfo::kInfoVersion;
		info->name = "NewVegasReloaded";
		info->version = NVGX_COMPAT_VERSION;
		return true;
	}

	bool NVSEPlugin_Load(const void*) { return true; }

};
