// Blood stain map update (src/effects/BloodStains.cpp). A world map wrapped around the player, like the snow footprint map:
// r amount 0..1, g which world tile the texel holds, b age 0 fresh .. 1 dried, a ground height of the stain.
// The snow overlay and WetWorld read it; nothing here is drawn to the screen.

float4 TESR_CameraPosition;
float4 TESR_BloodParams;		// y: 1 / map range
float4 TESR_BloodUpdate;		// x fade this update, y ageing, z stamp count, w 1 = clear the map
float4 TESR_BloodStamps[16];	// x, y world position, z ground height, w radius

sampler2D TESR_BloodStainMap : register(s0) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
static const float MapRes = 1024.0f;	// must equal BloodStainsEffect::MapRes

struct VSOUT
{
	float4 vertPos : POSITION;
	float2 UVCoord : TEXCOORD0;
};

VSOUT MapVS(float4 position : POSITION)
{
	VSOUT o;
	position.xy = sign(position.xy);
	o.vertPos = float4(position.xy, 0.0f, 1.0f);
	o.UVCoord = float2(0.5f * (1.0f + position.x), 0.5f * (1.0f - position.y)) + 0.5f / MapRes;
	return o;
}

float Hash(float2 p)
{
	p = frac(p / 289.0f) * 289.0f;	// keep the numbers small far from the world's origin
	float3 q = frac(float3(p.xyx) * 0.1031f);
	q += dot(q, q.yzx + 33.33f);
	return frac((q.x + q.y) * q.z);
}

float Noise(float2 p)
{
	float2 i = floor(p), f = frac(p);
	f = f * f * (3.0f - 2.0f * f);
	return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), f.x), lerp(Hash(i + float2(0, 1)), Hash(i + float2(1, 1)), f.x), f.y);
}

float4 MapUpdate(VSOUT IN) : COLOR0
{
	const float range = 1.0f / TESR_BloodParams.y;
	float2 t = IN.UVCoord * range;
	float2 k = round((TESR_CameraPosition.xy - t) / range);
	float2 w = t + k * range;
	float tile = (k.x + 512.0f) * 1024.0f + (k.y + 512.0f);

	float4 prev = tex2Dlod(TESR_BloodStainMap, float4(IN.UVCoord, 0.0f, 0.0f));
	bool kept = TESR_BloodUpdate.w < 0.5f && prev.g == tile;
	float amount = kept ? max(0.0f, prev.r - TESR_BloodUpdate.x) : 0.0f;
	float age = kept ? saturate(prev.b + TESR_BloodUpdate.y) : 0.0f;
	float height = kept ? prev.a : 0.0f;

	// ragged edges: the same noise for every stamp, so a growing pool keeps its outline
	float ragged = 1.0f + (Noise(w * 0.09f) - 0.5f) * 0.9f + (Noise(w * 0.27f + 17.0f) - 0.5f) * 0.5f;
	[unroll]
	for (int i = 0; i < 16; i++) {
		float4 s = TESR_BloodStamps[i];
		float d = length(w - s.xy) / max(s.w, 1.0f) * ragged;
		float added = (1.0f - smoothstep(0.6f, 1.1f, d)) * (i < TESR_BloodUpdate.z ? 1.0f : 0.0f);
		if (added > 0.01f) {
			if (added > amount * 0.5f) age = lerp(age, 0.0f, added);
			amount = max(amount, added);
			height = s.z;
		}
	}
	return float4(amount, tile, age, height);
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 MapVS();
		PixelShader = compile ps_3_0 MapUpdate();
	}
}
