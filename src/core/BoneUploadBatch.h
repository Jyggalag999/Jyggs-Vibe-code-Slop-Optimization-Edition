#pragma once
// Batched skinning bone uploads (plan: _PLAN/BONE_UPLOAD_BATCH_PLAN.md).
// NiD3DVertexShader::SetShaderConstantArray (0x00E89C70) calls SetVertexShaderConstantF once per bone with consecutive
// registers. This detour gathers the bones into one stack buffer and uploads them in one call: same registers, same
// values, same order. Anything unusual (no reorder table, memcpy-kind entry, non-matrix entry, big arrays) goes to the original.
// Off = the detour is not installed (Main.Main.Performance BatchBoneUploads); after that the flag is read live.

namespace BoneUploadBatch {
	inline UInt32 Batched = 0;		// partitions batched since the last flush (profiler counters)
	inline UInt32 CallsSaved = 0;

	inline void FlushCounters() {
		if (!Batched) return;
		GpuProfiler::AddCount("BoneUploads: partitions batched", Batched);
		GpuProfiler::AddCount("BoneUploads: calls saved", CallsSaved);
		Batched = 0;
		CallsSaved = 0;
	}
}

// Layout facts the hook relies on (IDB: NiShaderConstantMapEntry, NiD3DShaderProgram, NiDX9RenderState)
static_assert(sizeof(NiShaderConstantMapEntry) == 0x38, "NiShaderConstantMapEntry size");
static_assert(offsetof(NiD3DShaderProgram, RenderState) == 0x28, "NiD3DShaderProgram::m_pkD3DRenderState");
static_assert(offsetof(NiDX9RenderState, Device) == 0x10F8, "NiDX9RenderState::m_pkD3DDevice");

namespace BoneUploadBatch {
	constexpr UInt32 MaxRegisters = 256;
	constexpr UInt32 EntryFlagsOffset = 0x14, EntryRegisterOffset = 0x1C, EntryDataSourceOffset = 0x30;
	static_assert(offsetof(NiShaderConstantMapEntry, m_uiFlags) == EntryFlagsOffset, "m_uiFlags");
	static_assert(offsetof(NiShaderConstantMapEntry, m_uiShaderRegister) == EntryRegisterOffset, "m_uiShaderRegister");
	static_assert(offsetof(NiShaderConstantMapEntry, m_pvDataSource) == EntryDataSourceOffset, "m_pvDataSource");
	enum { ATTRIB_MATRIX3 = 8, ATTRIB_MATRIX4 = 9 };		// NiShaderAttributeDesc::AttributeType
	inline const int* const AttribTypeTable = (const int*)0x011F5FC4;	// NiShaderConstantMapEntry::ms_aeAttribType
}

bool (__thiscall* SetShaderConstantArrayVS)(NiD3DVertexShader*, NiShaderConstantMapEntry*, const void*, UInt32, UInt32, UInt16*) = (bool (__thiscall*)(NiD3DVertexShader*, NiShaderConstantMapEntry*, const void*, UInt32, UInt32, UInt16*))Hooks::SetShaderConstantArrayVS;

bool __fastcall SetShaderConstantArrayVSHook(NiD3DVertexShader* This, UInt32 edx, NiShaderConstantMapEntry* Entry,
		const void* Source, UInt32 Count, UInt32 RegsPer, UInt16* Reorder) {

	using namespace BoneUploadBatch;
	if (Count < 2 || !Reorder || !RegsPer || Count * RegsPer > MaxRegisters || !TheSettingManager->SettingsMain.Main.BatchBoneUploads)
		return SetShaderConstantArrayVS(This, Entry, Source, Count, RegsPer, Reorder);

	const UInt8* E = (const UInt8*)Entry;
	const UInt32 Flags = *(const UInt32*)(E + EntryFlagsOffset);
	const int Type = AttribTypeTable[Flags & 0xFF];
	if (Type != ATTRIB_MATRIX3 && Type != ATTRIB_MATRIX4)
		return SetShaderConstantArrayVS(This, Entry, Source, Count, RegsPer, Reorder);	// the original returns false
	if ((Flags & 0xF0000000) == 0x20000000 && *(void* const*)(E + EntryDataSourceOffset))
		return SetShaderConstantArrayVS(This, Entry, Source, Count, RegsPer, Reorder);	// memcpy kind

	IDirect3DDevice9* Device = This->RenderState ? This->RenderState->Device : NULL;
	if (!Device)
		return SetShaderConstantArrayVS(This, Entry, Source, Count, RegsPer, Reorder);

	float Buffer[MaxRegisters * 4];
	const UInt32 Bytes = 16 * RegsPer;
	for (UInt32 i = 0; i < Count; i++)
		memcpy((UInt8*)Buffer + i * Bytes, (const UInt8*)Source + (size_t)Bytes * Reorder[i], Bytes);
	Device->SetVertexShaderConstantF(*(const UInt32*)(E + EntryRegisterOffset), Buffer, Count * RegsPer);
	Batched++;
	CallsSaved += Count - 1;
	return true;
}
