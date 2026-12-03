// Render-to-texture scope lens (B42 Optics): its pixels carry the gun's depth, so shadows and AO leave them as they are.
float4 TESR_ScopeLens; // xy: lens centre (uv), z: radius in screen heights (0 = no lens), w: aspect ratio

bool IsScopeLens(float2 uv)
{
	float2 offset = (uv - TESR_ScopeLens.xy) * float2(TESR_ScopeLens.w, 1.0f);
	return dot(offset, offset) < TESR_ScopeLens.z * TESR_ScopeLens.z;
}
