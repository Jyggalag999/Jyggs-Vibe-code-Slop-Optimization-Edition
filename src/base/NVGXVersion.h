#pragma once
// NVSE plugin version reported by NVGX.dll.
#define NVGX_PLUGIN_VERSION 300

// The compatibility stub (NVGXCompat project) is built as NewVegasReloaded.dll, so mods that check for that plugin
// name or loaded file still find it. It reports the NVR release NVGX is based on (4.4.1).
#define NVGX_COMPAT_VERSION 441
// FileDescription in the stub's version resource. NVGX uses it to tell the stub from a real New Vegas Reloaded.
#define NVGX_STUB_DESCRIPTION "NVGX compatibility stub (not New Vegas Reloaded)"
