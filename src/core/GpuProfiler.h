#pragma once
/*
* GPU profiler: measures how long the GPU spends on each NVR effect and the shadow maps, with D3D9 timestamp
* queries, and logs a table sorted by cost every Main.Main.Profiler IntervalSeconds.
*
* Results are read back kFrames frames later and never waited on, so the profiler doesn't stall the GPU.
* Scopes nest; a scope inside another one with the same name is ignored, so an effect whose dedicated path calls
* EffectRecord::Render is counted once. Names must be strings that live for the whole session (effect names,
* literals). Off (no queries at all) when Main.Main.Profiler Enabled is false.
*
* Each report also says how long the GPU was busy vs waiting per frame (CPU-bound or GPU-bound), the CPU time
* from the start of the world render to the last NVR pass, and the CPU time spent issuing each pass.
*/
#include <d3d9.h>

namespace GpuProfiler {
	void	FrameStart(IDirect3DDevice9* Device);	// when the world render of a frame begins (Main::Render hook)
	void	EndFrame(IDirect3DDevice9* Device);	// once per frame, after the last NVR pass
	void	Release();							// drop all queries (device reset / shutdown)

	// World render by category (Main.Main.Profiler WorldBreakdown): a timestamp on every change of the bound pass's
	// category, own array, not the Begin/End scopes. No queries and no classification when off.
	enum WorldCat { WC_Terrain, WC_Objects, WC_POM, WC_Skin, WC_Grass, WC_Water, WC_Sky, WC_Lamp, WC_Other, WC_Count };
	extern bool	WorldOn;								// inside the first world scene of a frame with the breakdown on
	void	WorldBegin(IDirect3DDevice9* Device, bool IsFirstPerson);	// RenderWorldSceneGraph start
	void	WorldEnd(IDirect3DDevice9* Device);			// RenderWorldSceneGraph end
	extern bool	PreOn;									// between the frame's work start and the first world scene, breakdown on
	void	PreStack(const char* ShaderName);		// PreOn only: bucket the call stack (game return addresses) of a pre-scene bind, outside NVR scopes
	int		PreId(const char* ShaderName);				// interns a shader name for PreBind (-1 = none)
	void	PreBind(IDirect3DDevice9* Device, int Id);	// a pass was bound before the world scene; only call when PreOn
	void	WorldBind(IDirect3DDevice9* Device, int Category);	// a pass was bound; only call when WorldOn

	// Named GPU items next to the world render (water reflections, occlusion queries...): begin/end timestamps, only with
	// WorldBreakdown on. Report lines say whether each ran before or inside the first world scene. Names must be literals.
	int		ItemBegin(IDirect3DDevice9* Device, const char* Name);	// -1 when off
	void	ItemEnd(IDirect3DDevice9* Device, int Index);

	int		Begin(IDirect3DDevice9* Device, const char* Name);	// -1 when off or ignored
	void	End(IDirect3DDevice9* Device, int Index);

	// CPU-only measurements that fold into the same report. Names must be literals.
	bool	Active();										// profiler on
	LONGLONG Tick();										// QueryPerformanceCounter ticks (0 when off)
	void	AddCpu(const char* Name, LONGLONG StartTick);	// adds CPU time since StartTick to Name
	void	AddCount(const char* Name, UInt32 Count);		// adds to a counter, reported as avg per frame
}

class GpuItem {
public:
	GpuItem(IDirect3DDevice9* Device, const char* Name) : device(Device), index(GpuProfiler::ItemBegin(Device, Name)) {}
	~GpuItem() { if (index >= 0) GpuProfiler::ItemEnd(device, index); }
	GpuItem(const GpuItem&) = delete;
	GpuItem& operator=(const GpuItem&) = delete;
private:
	IDirect3DDevice9*	device;
	int					index;
};

class GpuScope {
public:
	GpuScope(IDirect3DDevice9* Device, const char* Name) : device(Device), index(GpuProfiler::Begin(Device, Name)) {}
	~GpuScope() { if (index >= 0) GpuProfiler::End(device, index); }
	GpuScope(const GpuScope&) = delete;
	GpuScope& operator=(const GpuScope&) = delete;
private:
	IDirect3DDevice9*	device;
	int					index;
};
