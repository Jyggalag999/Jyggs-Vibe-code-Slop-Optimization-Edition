// Volumetric light: sun shafts, the air lit by the sun where the sun shadow maps let light through (half-resolution march, temporal keep, blur,
// composite). Ported from NVR Unofficial Optimized (p84), GPL; the froxel grid and fog-volume parts were left out.
float4 TESR_ReciprocalResolution;
float4 TESR_SunColor;
float4 TESR_ShadowFade;
float4 TESR_VolumetricLightData;
float4 TESR_VolumetricLightData2;
float4 TESR_VolumetricLightData3;
float4 TESR_VolumetricLightClouds; // x cloud shafts (0 = off), y their range (m)
float4 TESR_CloudsShadow; // y: cloud shadow map range (m), z: map size
float4 TESR_CloudsShape; // x: cloud base (m)
float4 TESR_SunDirection;
float4 TESR_VolumetricLightLayout;
float4x4 TESR_VolumetricLightReproject;
float4x4 TESR_ShadowCameraToLightTransformNear;
float4x4 TESR_ShadowCameraToLightTransformMiddle;
float4x4 TESR_ShadowCameraToLightTransformFar;
float4x4 TESR_ShadowCameraToLightTransformLod;
float4 TESR_SmoothedSunDir;
float4 TESR_ShadowFormatData; // x: mode, y: format bits per pixel
float4 TESR_ShadowNearCenter;
float4 TESR_ShadowMiddleCenter;
float4 TESR_ShadowFarCenter;
float4 TESR_ShadowLodCenter;

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_ShadowAtlas : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_VolumetricLightMarch : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_VolumetricLightBuffer : register(s4) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_VolumetricLightTemp : register(s5) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_VolumetricLightHistory : register(s6) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_CloudShadow : register(s7) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
texture NoTexture;

static const float Strength = TESR_VolumetricLightData.x;
static const float Darken = TESR_VolumetricLightData.y;
static const float Density = TESR_VolumetricLightData.z;
static const float MarchDistance = TESR_VolumetricLightData.w;
static const float Steps = TESR_VolumetricLightData2.x;
static const float Anisotropy = TESR_VolumetricLightData2.y;
static const float Fade = TESR_VolumetricLightData2.z;
static const float NoiseFrame = TESR_VolumetricLightData2.w;
static const float HistoryWeight = TESR_VolumetricLightData3.x;
static const float BlurRadius = TESR_VolumetricLightData3.y;
static const float2 LowTexel = TESR_VolumetricLightLayout.xy;

struct VSOUT { float4 vertPos : POSITION; float2 UVCoord : TEXCOORD0; };
struct VSIN { float4 vertPos : POSITION0; float2 UVCoord : TEXCOORD0; };
VSOUT FrameVS(VSIN IN) { VSOUT OUT = (VSOUT)0.0f; OUT.vertPos = IN.vertPos; OUT.UVCoord = IN.UVCoord; return OUT; }

#include "Includes/Helpers.hlsl"
#include "Includes/Depth.hlsl"
#include "Includes/Shadows.hlsl"

float4 CascadeTexCoord(float4 coord) {
	coord.xyz /= coord.w;
	coord.x = coord.x * 0.5f + 0.5f;
	coord.y = coord.y * -0.5f + 0.5f;
	return coord;
}

float GradientNoise(float2 pixel) {
	pixel += NoiseFrame * 5.588238;
	return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
}

// How much sun reaches this camera-relative position (1 = lit), from the cascade that holds it.
float MarchShadow(float3 position) {
	float4x4 lightTransform;
	float2 quadrant;
	float bleed;
	[branch] if (length(position - TESR_ShadowNearCenter.xyz) < TESR_ShadowNearCenter.w) {
		lightTransform = TESR_ShadowCameraToLightTransformNear; quadrant = float2(0.0, 0.0); bleed = 0.1;
	}
	else if (length(position - TESR_ShadowMiddleCenter.xyz) < TESR_ShadowMiddleCenter.w) {
		lightTransform = TESR_ShadowCameraToLightTransformMiddle; quadrant = float2(0.5, 0.0); bleed = 0.2;
	}
	else if (length(position - TESR_ShadowFarCenter.xyz) < TESR_ShadowFarCenter.w) {
		lightTransform = TESR_ShadowCameraToLightTransformFar; quadrant = float2(0.0, 0.5); bleed = 0.6;
	}
	else if (length(position - TESR_ShadowLodCenter.xyz) < TESR_ShadowLodCenter.w) {
		lightTransform = TESR_ShadowCameraToLightTransformLod; quadrant = float2(0.5, 0.5); bleed = 0.8;
	}
	else return 1.0;
	float4 lightSpace = CascadeTexCoord(mul(float4(position, 1.0), lightTransform));
	float4 moments = tex2Dlod(TESR_ShadowAtlas, float4(lightSpace.xy * 0.5 + quadrant, 0.0, 0.0));
	float bias = TESR_ShadowFormatData.x == 0.0 ? 0.00001 : 0.01;
	if (TESR_ShadowFormatData.x == 0.0) return GetLightAmountValueVSM(moments.xy, lightSpace.z, bias, bleed);
	if (TESR_ShadowFormatData.x == 1.0) return GetLightAmountValueEVSM2(moments.xy, lightSpace.z, bias, bleed, TESR_ShadowFormatData.y);
	return GetLightAmountValueEVSM4(moments, lightSpace.z, bias, bleed, TESR_ShadowFormatData.y);
}

// Sunlight the volumetric clouds let through at a point (absolute metres): the same lookup into their shadow map as
// SunShadows' CloudShadowAt. 1 outside the map and above the cloud base.
float CloudSunAt(float3 world) {
	float range = max(TESR_CloudsShadow.y, 1000.0);
	float texel = range / max(TESR_CloudsShadow.z, 256.0);
	float2 centre = floor(TESR_CameraPosition.xy / 70.0 / texel) * texel;
	float3 light = normalize(TESR_SunDirection.xyz);
	light.z = max(light.z, 0.25);
	light = normalize(light);
	float2 q = world.xy + light.xy * ((TESR_CloudsShape.x - world.z) / light.z);
	float2 suv = (q - centre) / range + 0.5;
	float2 edge = min(suv, 1.0 - suv);
	float inside = saturate(min(edge.x, edge.y) * 10.0) * saturate((TESR_CloudsShape.x - world.z) / 50.0);
	return lerp(1.0, tex2Dlod(TESR_CloudShadow, float4(suv, 0, 0)).r, inside);
}

#define CLOUDSTEPS 20
float4 MarchPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	float2 uv = (vpos + 0.5) * LowTexel;
	float depth = readDepthLod(uv - 0.5 * (LowTexel - TESR_ReciprocalResolution.xy));
	float isSky = depth >= farZ * 0.996 ? 1.0 : 0.0;
	float planar = isSky > 0.0 ? MarchDistance : min(depth, MarchDistance);

	float3 ray = toWorld(uv);
	float sigma = Density * length(ray);
	float dt = planar / Steps;
	float offset = GradientNoise(vpos);

	float lit = 0.0, all = 0.0;
	[loop] for (float i = 0.0; i < Steps; i += 1.0) {
		float t = (i + offset) * dt;
		float transmittance = exp(-sigma * t);
		lit += MarchShadow(ray * t) * transmittance;
		all += transmittance;
	}
	float scattered = sigma * dt;
	float2 air = float2(lit, all) * scattered;
	// Cloud shafts: the clouds' shadows on the air, near and kilometres out. The sun shadow maps end long before the
	// clouds' shadows show any shape, so past MarchDistance only the cloud shadow map is read.
	[branch] if (TESR_VolumetricLightClouds.x > 0.0) {
		float3 camera = TESR_CameraPosition.xyz / 70.0;
		float3 dir = normalize(ray);
		float toMetres = length(ray) / 70.0;
		// the near air is too small to hold a cloud's shadow edge: one tap for all of it
		air.r *= lerp(1.0, CloudSunAt(camera + dir * (0.5 * planar * toMetres)), saturate(TESR_VolumetricLightClouds.x));
		float range = TESR_VolumetricLightClouds.y;
		float end = isSky > 0.0 ? range : min(depth * toMetres, range);
		if (dir.z > 0.001) end = min(end, max(TESR_CloudsShape.x - camera.z, 0.0) / dir.z);   // nothing above the cloud base
		float start = min(planar * toMetres, end);
		float through = 0.0;
		[loop] for (float k = 0.0; k < CLOUDSTEPS; k += 1.0)
			through += CloudSunAt(camera + dir * lerp(start, end, (k + offset) / CLOUDSTEPS));
		float amount = 0.3 * TESR_VolumetricLightClouds.x * saturate((end - start) / range);
		air += float2(through / CLOUDSTEPS, 1.0) * amount;
	}
	return float4(air, depth / farZ, 1.0);
}

float HistoryAt(float2 position, float expected01, out float2 history) {
	position = position / LowTexel - 0.5;
	float2 base = floor(position);
	float2 f = position - base;
	float4 t00 = tex2Dlod(TESR_VolumetricLightHistory, float4((base + 0.5) * LowTexel, 0, 0));
	float4 t10 = tex2Dlod(TESR_VolumetricLightHistory, float4((base + float2(1.5, 0.5)) * LowTexel, 0, 0));
	float4 t01 = tex2Dlod(TESR_VolumetricLightHistory, float4((base + float2(0.5, 1.5)) * LowTexel, 0, 0));
	float4 t11 = tex2Dlod(TESR_VolumetricLightHistory, float4((base + 1.5) * LowTexel, 0, 0));
	float4 w = float4((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);
	float tolerance = max(expected01 * 0.05, 0.0002);
	w *= abs(float4(t00.b, t10.b, t01.b, t11.b) - expected01) < tolerance;
	float sum = dot(w, 1.0);
	history = (t00.rg * w.x + t10.rg * w.y + t01.rg * w.z + t11.rg * w.w) / max(sum, 1.0e-4);
	return sum;
}

float4 TemporalPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	float2 uv = (vpos + 0.5) * LowTexel;
	float4 current = tex2Dlod(TESR_VolumetricLightMarch, float4(uv, 0, 0));

	float tolerance = max(current.b * 0.05, 0.00002);
	float2 low = current.rg, high = current.rg;
	[unroll] for (int y = -1; y <= 1; y++) {
		[unroll] for (int x = -1; x <= 1; x++) {
			if (x == 0 && y == 0) continue;
			float4 tap = tex2Dlod(TESR_VolumetricLightMarch, float4(uv + float2(x, y) * LowTexel, 0, 0));
			if (abs(tap.b - current.b) < tolerance) { low = min(low, tap.rg); high = max(high, tap.rg); }
		}
	}

	float3 position = toWorld(uv) * (current.b * farZ);
	float4 clip = mul(float4(position, 1.0), TESR_VolumetricLightReproject);
	float w = max(clip.w, 0.001);
	float2 last = float2(clip.x / w * 0.5 + 0.5, 0.5 - clip.y / w * 0.5);
	float2 history;
	float found = HistoryAt(last, clip.w / farZ, history);
	found *= all(last > 0.0) && all(last < 1.0);

	float2 margin = 0.1 * (high - low) + 1.0e-4;
	history = clamp(history, low - margin, high + margin);
	float weight = HistoryWeight * saturate(found);
	return float4(lerp(current.rg, history, weight), current.b, 1.0);
}

float4 BlurAxis(sampler2D source, float2 vpos, float2 axis) {
	float4 centre = tex2Dlod(source, float4((vpos + 0.5) * LowTexel, 0, 0));
	float tolerance = max(centre.b * 0.05, 0.00002);
	float sigma = max(BlurRadius * 0.5, 0.5);
	float falloff = -0.5 / (sigma * sigma);
	float2 sum = centre.rg;
	float weights = 1.0;
	[loop] for (int i = 1; i <= 8; i++) {
		if (i > BlurRadius) break;
		float gauss = exp(falloff * i * i);
		float4 a = tex2Dlod(source, float4(clamp((vpos + 0.5 + axis * i) * LowTexel, 0.0, 1.0), 0, 0));
		float4 b = tex2Dlod(source, float4(clamp((vpos + 0.5 - axis * i) * LowTexel, 0.0, 1.0), 0, 0));
		float wa = gauss / (1.0 + abs(a.b - centre.b) / tolerance);
		float wb = gauss / (1.0 + abs(b.b - centre.b) / tolerance);
		sum += a.rg * wa + b.rg * wb;
		weights += wa + wb;
	}
	return float4(sum / weights, centre.b, 1.0);
}

float4 BlurXPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 { return BlurAxis(TESR_VolumetricLightTemp, vpos, float2(1.0, 0.0)); }
float4 BlurYPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 { return BlurAxis(TESR_VolumetricLightMarch, vpos, float2(0.0, 1.0)); }

float4 CompositeAir(float2 uv, float4 color, float2 air) {
	float cosTheta = dot(normalize(toWorld(uv)), TESR_SmoothedSunDir.xyz);
	float g = Anisotropy;
	float phase = min((1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * cosTheta, 1.0e-4), 1.5), 8.0);

	float3 lin = linearize(max(color.rgb, 0.0));
	float shadedAir = saturate(air.g - air.r);
	lin = lin * (1.0 - Darken * Fade * shadedAir) + linearize(TESR_SunColor.rgb) * (Strength * Fade * phase * air.r);
	return float4(delinearize(max(lin, 0.0)), color.a);
}

float4 CompositePS(VSOUT IN) : COLOR0 {
	float2 uv = IN.UVCoord;
	float4 color = tex2Dlod(TESR_RenderedBuffer, float4(uv, 0, 0));
	float depth = readDepthLod(uv);

	float2 position = uv / LowTexel - 0.5;
	float2 base = floor(position);
	float2 fraction = position - base;
	float depth01 = depth / farZ;
	float tolerance = max(depth01 * 0.04, 0.00002);
	float2 air = 0.0;
	float weights = 1.0e-5;
	[unroll] for (int y = 0; y < 2; y++) {
		[unroll] for (int x = 0; x < 2; x++) {
			float4 tap = tex2Dlod(TESR_VolumetricLightBuffer, float4((base + float2(x, y) + 0.5) * LowTexel, 0, 0));
			float weight = (x ? fraction.x : 1 - fraction.x) * (y ? fraction.y : 1 - fraction.y);
			weight /= 1.0 + abs(tap.b - depth01) / tolerance;
			air += tap.rg * weight;
			weights += weight;
		}
	}
	air /= weights;
	return CompositeAir(uv, color, air);
}

technique Composite {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 CompositePS();
	}
}

technique March {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 MarchPS();
		Texture[3] = <NoTexture>;
		Texture[5] = <NoTexture>;
	}
}

technique BlurX {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 BlurXPS();
		Texture[3] = <NoTexture>;
	}
}

technique Temporal {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 TemporalPS();
		Texture[5] = <NoTexture>;
	}
}

technique BlurY {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 BlurYPS();
		Texture[4] = <NoTexture>;
	}
}
