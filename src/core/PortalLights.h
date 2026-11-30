#pragma once
// Interior room/portal light priority (plan: _PLAN/PORTAL_LIGHT_PRIORITY_PLAN.md).
// Reads the engine's room/portal graph (no hooks, no writes) and gives each light a tier: 0 = its room is visible from the
// camera (or unknown), 1 = one portal away and its sphere reaches a portal into a visible room, 2 = behind walls.
// GetNearbyLights sorts by tier first; tier 2 never gets a shadow slot. Off here whenever the cell has no usable graph.
#include <vector>
#include <unordered_map>
#include <cmath>

namespace PortalLights {

	struct Portal { float cx, cy, cz, r; int a, b; };	// r = radius of the sphere around the portal rectangle; a, b = room indices
	struct LightState {
		int			rooms[4];
		int			roomCount;
		float		x, y, z;
		bool		placed;
		int			tier;			// committed tier
		int			pending;		// tier seen last frame
		ULONGLONG	since;			// when pending started (ms)
		UInt32		frame;			// last frame this light was asked for
	};

	struct State {
		const void*								cell = nullptr;
		BSPortalGraph*							graph = nullptr;
		UInt32									roomCount = 0, portalCount = 0;
		std::vector<void*>						rooms;
		std::vector<Portal>						portals;
		std::vector<std::vector<int>>			adj;		// room -> neighbour rooms
		std::vector<int>						depth;		// per room: 0 visible, 1 one portal away, ... -1 unreachable
		std::unordered_map<ShadowSceneLight*, LightState> lights;
		bool									active = false;
		UInt32									frame = 0;
		UInt32									tierCount[3] = {};
		UInt32									skippedRooms = 0;
	};
	inline State S;

	constexpr UInt32 HoldMs = 250;				// a light changes tier only after holding the new one this long
	constexpr UInt32 MaxRooms = 512, MaxPortals = 2048;
	constexpr UInt32 PortalRoomsOffset = 0xFC, PortalCenterOffset = 0x08, PortalExtentsOffset = 0x14;

	// SEH-guarded raw reads (no C++ objects with destructors in these functions)
	static int ReadListRaw(const NiListBaseRaw* List, void** Out, int Cap) {
		int n = 0;
		__try {
			NiListNodeRaw* Node = List->head;
			int guard = 0;
			while (Node && n < Cap && guard++ < Cap * 2) {
				Out[n++] = Node->element;
				Node = Node->next;
			}
		}
		__except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
		return n;
	}

	static bool ReadPortalRaw(void* Portal, float* Center, float* Extents, void** Rooms) {
		__try {
			const UInt8* P = (const UInt8*)Portal;
			memcpy(Center, P + PortalCenterOffset, 12);
			memcpy(Extents, P + PortalExtentsOffset, 8);
			Rooms[0] = *(void* const*)(P + PortalRoomsOffset);
			Rooms[1] = *(void* const*)(P + PortalRoomsOffset + 4);
		}
		__except (EXCEPTION_EXECUTE_HANDLER) { return false; }
		return true;
	}

	static bool PointInRoom(void* Room, NiPoint3* Point) {
		__try {
			return ((bool(__thiscall*)(void*, NiPoint3*))0x00C39B00)(Room, Point);
		}
		__except (EXCEPTION_EXECUTE_HANDLER) { return false; }
	}

	static bool ReadGraphCounts(BSPortalGraph* G, UInt32& Rooms, UInt32& Portals, void*& RoomRoot) {
		__try {
			Rooms = G->kMultiBoundRooms.count;
			Portals = G->kPortalList.count;
			RoomRoot = G->spRoomRoot;
		}
		__except (EXCEPTION_EXECUTE_HANDLER) { return false; }
		return true;
	}

	inline int RoomIndex(void* Room) {
		for (size_t i = 0; i < S.rooms.size(); i++) if (S.rooms[i] == Room) return (int)i;
		return -1;
	}

	inline void Rebuild(BSPortalGraph* G) {
		S.rooms.clear(); S.portals.clear(); S.adj.clear(); S.depth.clear(); S.lights.clear();
		void* Buffer[MaxPortals];
		int n = ReadListRaw(&G->kMultiBoundRooms, Buffer, MaxRooms);
		if (n > 0) S.rooms.assign(Buffer, Buffer + n);
		S.adj.resize(S.rooms.size());
		S.depth.assign(S.rooms.size(), -1);
		n = ReadListRaw(&G->kPortalList, Buffer, MaxPortals);
		for (int i = 0; i < n; i++) {
			float C[3], E[2]; void* R[2];
			if (!Buffer[i] || !ReadPortalRaw(Buffer[i], C, E, R)) continue;
			int a = RoomIndex(R[0]), b = RoomIndex(R[1]);
			if (a < 0 || b < 0 || a == b) continue;
			S.portals.push_back({ C[0], C[1], C[2], sqrtf(E[0] * E[0] + E[1] * E[1]), a, b });
			S.adj[a].push_back(b);
			S.adj[b].push_back(a);
		}
	}

	// Once per frame in an interior. Returns true when tiers can be used this frame.
	inline bool BeginFrame(ShadowSceneNode* Node, const void* Cell, const char* CellName, const D3DXVECTOR4& CameraPos) {
		S.frame++;
		S.tierCount[0] = S.tierCount[1] = S.tierCount[2] = 0;
		S.active = false;
		const bool newCell = Cell != S.cell;
		if (newCell) { S.cell = Cell; S.graph = nullptr; S.lights.clear(); }

		BSPortalGraph* G = (BSPortalGraph*)Node->portalGraph;
		if (!G) {
			if (newCell) Logger::Log("[PortalLights] %s: no portal graph: off here", CellName ? CellName : "?");
			return false;
		}
		UInt32 RoomCount = 0, PortalCount = 0; void* RoomRoot = nullptr;
		if (!ReadGraphCounts(G, RoomCount, PortalCount, RoomRoot)) {
			if (newCell) Logger::Log("[PortalLights] %s: portal graph unreadable: off here", CellName ? CellName : "?");
			return false;
		}
		bool rebuilt = false;
		if (G != S.graph || RoomCount != S.roomCount || PortalCount != S.portalCount) {
			S.graph = G; S.roomCount = RoomCount; S.portalCount = PortalCount;
			Rebuild(G);
			rebuilt = true;
			Logger::Log("[PortalLights] %s: %u rooms, %u portals (%u rooms and %u portals usable)", CellName ? CellName : "?",
				RoomCount, PortalCount, (UInt32)S.rooms.size(), (UInt32)S.portals.size());
		}
		if (S.rooms.empty()) return false;
		if (!RoomRoot) return false;		// camera outside every room

		void* Visible[MaxRooms];
		int n = ReadListRaw(&G->kMultiBoundRoomAccumList, Visible, MaxRooms);
		if (n <= 0) return false;

		// depth by BFS from the visible rooms
		std::fill(S.depth.begin(), S.depth.end(), -1);
		std::vector<int> Queue;
		for (int i = 0; i < n; i++) {
			int r = RoomIndex(Visible[i]);
			if (r >= 0 && S.depth[r] < 0) { S.depth[r] = 0; Queue.push_back(r); }
		}
		if (Queue.empty()) return false;
		for (size_t q = 0; q < Queue.size(); q++) {
			int r = Queue[q];
			for (int nb : S.adj[r]) if (S.depth[nb] < 0) { S.depth[nb] = S.depth[r] + 1; Queue.push_back(nb); }
		}

		if (rebuilt) {		// does the engine's camera room agree with a point test at the camera? (logged once per cell)
			NiPoint3 Cam(CameraPos.x, CameraPos.y, CameraPos.z);
			bool inRoot = PointInRoom(RoomRoot, &Cam);
			Logger::Log("[PortalLights] camera room %s the point test at the camera; %u rooms in the visible list",
				inRoot ? "matches" : "does NOT match", (UInt32)n);
		}
		S.active = true;
		return true;
	}

	inline int RawTier(LightState& L, float Radius) {
		if (L.roomCount == 0) return 0;		// in no room: unknown = safe
		int best = -1;
		for (int i = 0; i < L.roomCount; i++) {
			int d = S.depth[L.rooms[i]];
			if (d >= 0 && (best < 0 || d < best)) best = d;
		}
		if (best == 0) return 0;
		if (best != 1) return 2;
		for (const Portal& P : S.portals) {
			int other;
			if (S.depth[P.a] == 0) other = P.b; else if (S.depth[P.b] == 0) other = P.a; else continue;
			bool mine = false;
			for (int i = 0; i < L.roomCount; i++) if (L.rooms[i] == other) mine = true;
			if (!mine) continue;
			float dx = L.x - P.cx, dy = L.y - P.cy, dz = L.z - P.cz;
			float reach = Radius + P.r;
			if (dx * dx + dy * dy + dz * dz < reach * reach) return 1;
		}
		return 2;
	}

	// Tier of a light this frame, with hysteresis. Only call when BeginFrame returned true.
	inline int TierOf(ShadowSceneLight* Light, float x, float y, float z, float Radius) {
		auto it = S.lights.find(Light);
		const bool fresh = it == S.lights.end();
		LightState& L = fresh ? S.lights[Light] : it->second;
		if (fresh) { memset(&L, 0, sizeof(L)); }
		const float dx = x - L.x, dy = y - L.y, dz = z - L.z;
		if (!L.placed || dx * dx + dy * dy + dz * dz > 4.0f) {		// moved: look the rooms up again
			NiPoint3 P(x, y, z);
			L.roomCount = 0;
			for (size_t i = 0; i < S.rooms.size() && L.roomCount < 4; i++)
				if (PointInRoom(S.rooms[i], &P)) L.rooms[L.roomCount++] = (int)i;
			L.x = x; L.y = y; L.z = z; L.placed = true;
		}
		L.frame = S.frame;
		const int raw = RawTier(L, Radius);
		const ULONGLONG now = GetTickCount64();
		if (fresh) { L.tier = L.pending = raw; L.since = now; }
		else if (raw == L.tier) L.pending = raw;
		else if (raw != L.pending) { L.pending = raw; L.since = now; }
		else if (now - L.since >= HoldMs) { L.tier = raw; }
		S.tierCount[L.tier]++;
		return L.tier;
	}

	inline void EndFrame(int ShadowLights) {
		if ((S.frame & 255) == 0) {		// forget lights not asked for in a while
			for (auto it = S.lights.begin(); it != S.lights.end();)
				it = (S.frame - it->second.frame > 120) ? S.lights.erase(it) : std::next(it);
		}
		if (S.active && GpuProfiler::Active()) {
			GpuProfiler::AddCount("PortalLights: tier0 lights", S.tierCount[0]);
			GpuProfiler::AddCount("PortalLights: tier1 lights", S.tierCount[1]);
			GpuProfiler::AddCount("PortalLights: tier2 lights", S.tierCount[2]);
			GpuProfiler::AddCount("PortalLights: cubemaps drawn", ShadowLights);
		}
	}
}
