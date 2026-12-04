// Lightning (Lightning.cpp, _PLAN/LIGHTNING_PLAN.md). Two techniques, run in the frame chain only while a strike shows:
//   Light  full screen: the strike's light on everything the depth and normals buffers show (the nearest point on the bolt's channel, a
//          falloff with distance, the surface's normal), the ground impact, and the sky flash (a lift on geometry, a glow on the sky).
//   Bolt   the ribbons (core + halo, camera-facing, built on the CPU), added over the picture. No hardware depth: the pixel shader compares the
//          ribbon's view depth with TESR_DepthBuffer, and sky pixels (nothing drawn there) always show it, so a bolt past the far plane works.
// The frame is gamma encoded HDR: light is added in linear light (as VolumetricClouds does), the ribbons add in the frame's own encoding.

float4 TESR_ReciprocalResolution;
float4 TESR_LightningData;     // x: flash (already x LightStrength), y: number of channel points, z: LightStrength, w: unused
float4 TESR_LightningColour;   // xyz: the flash colour (linear), w: brightness
float4 TESR_LightningImpact;   // xyz: the ground impact relative to the camera (units), w: its strength (0 = none)
float4 TESR_LightningSky;      // xyz: world direction to the strike, w: sky flash strength
float4 TESR_LightningLight;    // x: light radius (units), y: channel length (units), z: bolt thickness (1 = stock), w: how far the bolt's core takes the strike colour
float4 TESR_LightningPoints[16]; // the channel's points relative to the camera (units), w = 1 when used
float4 TESR_LightningPhoto2;   // photo bolt: x, y: the texture size in texels, z: halo width (screen pixels), w: halo gain
float4 TESR_LightningPhoto;    // photo bolt: x, y: the reveal axis start / end (v, or u when w = 1), z: top fade length (share of the axis), w: 1 when the axis is u

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D NVR_LightningBolts : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };   // the bolt's own photo texture (set by Lightning.cpp)
sampler2D TESR_NormalsBuffer : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

#include "Includes/Helpers.hlsl"
#include "Includes/Depth.hlsl"

struct VSOUT { float4 vertPos : POSITION; float2 UVCoord : TEXCOORD0; };
struct VSIN { float4 vertPos : POSITION0; float2 UVCoord : TEXCOORD0; };
VSOUT FrameVS(VSIN IN) { VSOUT OUT = (VSOUT)0.0f; OUT.vertPos = IN.vertPos; OUT.UVCoord = IN.UVCoord; return OUT; }

static const float SkyDepth = 0.9961;   // the same sky test as VolumetricClouds / VolumetricFog

// world offset from the camera -> view space (x right, y up, z forward)
float3 ToView(float3 rel) { return mul(float4(rel, 0.0), TESR_ViewTransform).xyz; }

// ---- Light ----
float4 LightPS(VSOUT IN) : COLOR0 {
	float2 uv = IN.UVCoord;
	float4 color = tex2Dlod(TESR_RenderedBuffer, float4(uv, 0, 0));
	float depth01 = tex2Dlod(TESR_DepthBuffer, float4(uv, 0, 0)).x;
	float3 lin = linearize(max(color.rgb, 0.0));
	float3 tint = TESR_LightningColour.rgb;

	[branch] if (depth01 >= SkyDepth) {
		// the sky: no flat lift (the cloud layer glows from inside, VolumetricClouds); only a faint wide glow toward the strike, for the far ones
		float3 dir = normalize(toWorld(uv));
		float toward = saturate(dot(dir, TESR_LightningSky.xyz));
		float t2 = toward * toward;
		float lift = TESR_LightningSky.w * t2 * t2 * t2 * (1.0 + 0.6 * saturate(1.0 - dir.z * 3.0));
		lin += tint * min(lift * 0.12, 0.025);
		return float4(delinearize(max(lin, 0.0)), color.a);
	}

	float3 P = reconstructPosition(uv);                                   // view space
	float3 N = normalize(tex2Dlod(TESR_NormalsBuffer, float4(uv, 0, 0)).xyz * 2.0 - 1.0);
	float3 upView = float3(TESR_ViewTransform[2][0], TESR_ViewTransform[2][1], TESR_ViewTransform[2][2]);
	float3 albedo = saturate(lin * 2.5 + 0.03);                          // the surface's own colour stands for its albedo
	float radius = max(TESR_LightningLight.x, 100.0);
	int count = (int)TESR_LightningData.y;

	float acc = 0.0;
	float3 prev = ToView(TESR_LightningPoints[0].xyz);
	[loop] for (int i = 1; i < 16; i++) {
		if (i >= count) break;
		float3 cur = ToView(TESR_LightningPoints[i].xyz);
		float3 seg = cur - prev;
		float len2 = max(dot(seg, seg), 1.0);
		float t = saturate(dot(P - prev, seg) / len2);
		float3 toLight = prev + seg * t - P;
		float d2 = dot(toLight, toLight);
		float3 Ldir = toLight * rsqrt(max(d2, 1.0));
		float atten = 1.0 / (1.0 + d2 / (radius * radius));
		float nl = saturate(dot(N, Ldir) * 0.5 + 0.5);
		acc += atten * nl * nl * (sqrt(len2) / radius) * 0.5;
		prev = cur;
	}
	// the ground impact: a smaller, harder patch of light
	float3 toImpact = ToView(TESR_LightningImpact.xyz) - P;
	float di2 = dot(toImpact, toImpact);
	float nli = saturate(dot(N, toImpact * rsqrt(max(di2, 1.0))) * 0.5 + 0.5);
	float impactRadius = radius * 0.5;
	acc += TESR_LightningImpact.w * nli * nli / (1.0 + di2 / (impactRadius * impactRadius)) * saturate(TESR_LightningImpact.w * 4.0);
	// the sky's flash: a soft lift on everything, more on surfaces facing up
	float skyL = TESR_LightningSky.w * (0.3 + 0.7 * saturate(dot(N, upView) * 0.5 + 0.5));
	// the light is compressed toward MaxLift (a strike a few metres away must not turn the surface white), and the sky term is capped
	static const float MaxLift = 1.8;
	float L = MaxLift * (1.0 - exp(-TESR_LightningData.x * acc / MaxLift)) + min(skyL, 0.1);
	lin += albedo * tint * L;
	return float4(delinearize(max(lin, 0.0)), color.a);
}

// ---- Bolt ----
struct BoltIN { float3 pos : POSITION0; float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1; };
struct BoltOUT { float4 pos : POSITION; float4 data : TEXCOORD0; };   // x side -1..1, y brightness, z halo (1) or core (0), w view depth

BoltOUT BoltVS(BoltIN IN) {
	BoltOUT OUT = (BoltOUT)0.0f;
	float3 view = ToView(IN.pos);
	float w = view.z;
	// own projection (no far plane): a point behind the camera has w <= 0 and z = 0.5 w < 0, so it is clipped
	OUT.pos = float4(view.x * TESR_ProjectionTransform[0][0], view.y * TESR_ProjectionTransform[1][1], 0.5 * w, w);
	OUT.data = float4(IN.t0.x, IN.t0.y, IN.t1.x, w);
	return OUT;
}

float4 BoltPS(BoltOUT IN, float2 vpos : VPOS) : COLOR0 {
	float2 uv = (vpos + 0.5) * TESR_ReciprocalResolution.xy;
	float depth01 = tex2Dlod(TESR_DepthBuffer, float4(uv, 0, 0)).x;
	float sceneZ = depth01 * farZ;
	float viewZ = IN.data.w;
	// hidden behind hills, buildings, actors (a little slack so the ground end of the channel is not cut away)
	clip(depth01 >= SkyDepth ? 1.0 : (sceneZ + 80.0 + 0.003 * viewZ - viewZ));
	float side = IN.data.x;
	float bright = IN.data.y;
	float3 tint = TESR_LightningColour.rgb;
	float edge = saturate(1.0 - abs(side));
	float3 colour;
	[branch] if (IN.data.z > 0.5) {
		// halo: a soft glow that reaches the ribbon's edge at zero
		colour = tint * (0.7 * exp(-side * side * 3.5) * (1.0 - side * side * side * side));
	}
	else {
		// core: white hot in the middle, the strike's colour toward the edge (CoreTint takes the white out)
		colour = lerp(tint, float3(1.0, 1.0, 1.0), 0.7 * (1.0 - TESR_LightningLight.w)) * (9.0 * edge * edge);
	}
	return float4(colour * bright * TESR_LightningColour.w, 1.0);
}

// ---- Photo: one upright quad per strike, the bolt cut from a real photo (the atlas holds a white-on-black mask) ----
struct PhotoIN { float3 pos : POSITION0; float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1; };   // t0 = (u, v), t1 = (brightness, reveal)
struct PhotoOUT { float4 pos : POSITION; float4 data : TEXCOORD0; float2 extra : TEXCOORD1; };   // data: u, v, brightness, view depth; extra: reveal

PhotoOUT PhotoVS(PhotoIN IN) {
	PhotoOUT OUT = (PhotoOUT)0.0f;
	float3 view = ToView(IN.pos);
	float w = view.z;
	OUT.pos = float4(view.x * TESR_ProjectionTransform[0][0], view.y * TESR_ProjectionTransform[1][1], 0.5 * w, w);
	OUT.data = float4(IN.t0.x, IN.t0.y, IN.t1.x, w);
	OUT.extra = float2(IN.t1.y, 0.0);
	return OUT;
}

float4 PhotoPS(PhotoOUT IN, float2 vpos : VPOS) : COLOR0 {
	float2 uv = (vpos + 0.5) * TESR_ReciprocalResolution.xy;
	float depth01 = tex2Dlod(TESR_DepthBuffer, float4(uv, 0, 0)).x;
	float sceneZ = depth01 * farZ;
	float viewZ = IN.data.w;
	clip(depth01 >= SkyDepth ? 1.0 : (sceneZ + 80.0 + 0.003 * viewZ - viewZ));
	float2 buv = IN.data.xy;
	// where along the bolt this pixel is: 0 at the top (or the left end), 1 at the ground (or the right end)
	float axis = TESR_LightningPhoto.w > 0.5 ? buv.x : buv.y;
	float along = (axis - TESR_LightningPhoto.x) / (TESR_LightningPhoto.y - TESR_LightningPhoto.x + 1e-5);
	// the leader: the bolt is uncovered from the top down, with a brighter tip at the front
	float reveal = IN.extra.x;
	float front = reveal * 1.05 - along;
	float shown = saturate(front * 18.0);
	float tip = exp(-front * front * 900.0) * (1.0 - reveal) * 2.5;
	// inside the cloud the top fades in
	float fade = TESR_LightningPhoto.z > 0.001 ? smoothstep(0.0, TESR_LightningPhoto.z, along) : 1.0;
	// The bolt texture is a distance field: A = distance to the nearest centreline texel / 32 (texels), R = the channel's brightness spread
	// outward from the line, G = branch factor (1 main channel, less toward branch tips). So the line is drawn from the distance in screen
	// pixels: one continuous thin line at any distance, a glow of the same width on screen, no soft tubes when magnified.
	float2 texSize = TESR_LightningPhoto2.xy;
	float2 ddu = ddx(buv * texSize), ddv = ddy(buv * texSize);
	float tpp = max(sqrt(max(dot(ddu, ddu), dot(ddv, ddv))), 0.02);          // texels per screen pixel
	float4 f = tex2D(NVR_LightningBolts, buv);
	float dTex = f.a * 32.0;
	float dPx = dTex / tpp;
	float branch = f.g;
	// pixels per metre at this depth (1 unit = 1/70 m): the core is 1.3 px far away, up to ~0.4 m (never more than 5 px) near
	float ppm = TESR_ProjectionTransform[0][0] * 0.5 / TESR_ReciprocalResolution.x * 70.0 / max(viewZ, 1.0);
	float thick = TESR_LightningLight.z;
	float wLo = max(1.3 * thick, 0.8);
	float w = clamp(0.4 * ppm * thick, wLo, max(5.0 * thick, wLo)) * (0.45 + 0.55 * branch);
	float core = 1.0 - smoothstep(max(w - 1.0, 0.0), w + 1.0, dPx);
	// the halo: a gaussian of fixed width in screen pixels (limited to 12 texels where the texture's field would run out)
	float haloPx = min(TESR_LightningPhoto2.z, 12.0 / tpp);
	float halo = exp(-(dPx * dPx) / (haloPx * haloPx)) * (0.4 + 0.6 * branch);
	float3 tint = TESR_LightningColour.rgb;
	float3 coreColour = lerp(tint, float3(0.92, 0.97, 1.0), 0.75 * (1.0 - TESR_LightningLight.w));
	float3 colour = coreColour * (core * 10.0 * (1.0 + tip)) * f.r + tint * halo * TESR_LightningPhoto2.w * 0.08 * f.r;
	return float4(colour * IN.data.z * shown * fade * TESR_LightningColour.w, 1.0);
}

technique Light {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 LightPS();
	}
}

technique Photo {
	pass {
		VertexShader = compile vs_3_0 PhotoVS();
		PixelShader = compile ps_3_0 PhotoPS();
		ZEnable = false;
		ZWriteEnable = false;
		CullMode = None;
		StencilEnable = false;
		AlphaTestEnable = false;
		AlphaBlendEnable = true;
		SrcBlend = One;
		DestBlend = One;
		ColorWriteEnable = 0x7;
	}
}

technique Bolt {
	pass {
		VertexShader = compile vs_3_0 BoltVS();
		PixelShader = compile ps_3_0 BoltPS();
		ZEnable = false;
		ZWriteEnable = false;
		CullMode = None;
		StencilEnable = false;
		AlphaTestEnable = false;
		AlphaBlendEnable = true;
		SrcBlend = One;
		DestBlend = One;
		ColorWriteEnable = 0x7;
	}
}
