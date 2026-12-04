// Sandstorm: weather-driven dust storm (dust clouds, distance haze, streaks, sun scattering, lamps seen through dust). Ported from NVR Unofficial
// Optimized (p84), GPL, which in turn ports Physically-Based-Reloaded. Native D3D9 single full-screen pass only (no dust grid / fast path).

float4 TESR_ReciprocalResolution;
float4 TESR_FogColor;
float4 TESR_SunColor;
float4 TESR_SunAmbient;
float4 TESR_SunPosition;
float4 TESR_SunAmount;
float4 TESR_SandstormData;
float4 TESR_SandstormWind;
float4 TESR_SandstormShape;
float4 TESR_SandstormColor;
float4 TESR_SandstormCover;
float4 TESR_SandstormLights; // x light scattering, y sun light scale, z ambient scale
float4 TESR_SandstormEmissive;
float4 TESR_SandstormWater;
float4 TESR_SandstormQuality;
float4 TESR_LightPosition[12];
float4 TESR_ShadowLightPosition[12];
float4 TESR_LightColor[24];
float4 TESR_ShadowFade;

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_OrthoMapBuffer : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_ShadowAtlas : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
// ---- The half-resolution path (techniques March, Temporal, Composite) ----
float4 TESR_SandstormShadow;   // xyz: the dust's colour in its own shadow, w: SunDim
float4 TESR_SandstormLayers;   // x: ground sand, y: upper haze, z: march steps, w: history weight (0 = start over)
float4 TESR_SandstormHalf;     // xy: one half-resolution texel (UV), z: frame number (jitter), w: distance the sand has travelled (units)
float4 TESR_SandstormDrift;    // xyz: dust pattern phase in the wind's frame around the camera (noise tiles, wrapped), w: churn phase
float4 TESR_SandstormSheet;    // xyz: wind sheet phase, w: sheet strength
float4 TESR_SandstormRibbon;   // xy: ground ribbon phase, z: ribbon strength, w: stretch of the dust along the wind
float4 TESR_SandstormLow;      // xyz: the dense dust's colour low down, w: churn
float4 TESR_SandstormMove;     // xyz: add to a camera-relative point of this frame to get where its dust was last frame
float4x4 TESR_SandstormPrevViewProj;
// ---- movement and lighting (both paths) ----
float4 TESR_SandstormGust;      // x: extra distance the gusts have pushed the dust (units), y: sheet strength factor, w: gust 0..1
float4 TESR_SandstormFront;     // x: storm front, distance upwind of the camera (units), y: its edge width, z: 1 arriving (storm upwind of it), -1 leaving (storm downwind of it), 0 none, w: storm share at the camera
float4 TESR_SandstormFront2;    // x: wall height (units), y: wall opacity, z: lamp beams, w: wall density
float4 TESR_SandstormFlash;     // xyz: nearest point of the lightning strike (camera relative), w: strength (0 = none)
float4 TESR_SandstormFlashColor; // xyz: strike colour (linear), w: radius of its light (units)

sampler3D TESR_SandNoise3D : register(s4) < string ResourceName = "Effects\SandNoise3D.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; ADDRESSW = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_BlueNoiseSampler : register(s5) < string ResourceName = "Effects\bluenoise256.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_SandCurrent : register(s6) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_SandHistory : register(s7) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };

texture NoTexture;

#include "Includes/Helpers.hlsl"
#include "Includes/Depth.hlsl"
#include "Includes/Shadows.hlsl"

float4x4 TESR_ShadowCameraToLightTransformNear;
float4x4 TESR_ShadowCameraToLightTransformMiddle;
float4x4 TESR_ShadowCameraToLightTransformFar;
float4x4 TESR_ShadowCameraToLightTransformLod;
float4x4 TESR_ShadowCameraToLightTransformOrtho;
float4 TESR_ShadowFormatData;
float4 TESR_ShadowNearCenter;
float4 TESR_ShadowMiddleCenter;
float4 TESR_ShadowFarCenter;
float4 TESR_ShadowLodCenter;

float4 SunCascadeTexCoord(float4 coord) {
	coord.xyz /= coord.w;
	coord.x = coord.x * 0.5f + 0.5f;
	coord.y = coord.y * -0.5f + 0.5f;
	return coord;
}

static const int MaxSteps = 12;

struct VSOUT
{
	float4 vertPos : POSITION;
	float2 UVCoord : TEXCOORD0;
};

struct VSIN
{
	float4 vertPos : POSITION0;
	float2 UVCoord : TEXCOORD0;
};

VSOUT FrameVS(VSIN IN)
{
	VSOUT OUT = (VSOUT)0.0f;
	OUT.vertPos = IN.vertPos;
	OUT.UVCoord = IN.UVCoord;
	return OUT;
}

float hash13(float3 p)
{
	p = frac(p * 0.1031f);
	p += dot(p, p.zyx + 31.32f);
	return frac((p.x + p.y) * p.z);
}

float valueNoise(float3 x)
{
	float3 i = floor(x);
	float3 f = frac(x);
	f = f * f * (3.0f - 2.0f * f);
	return lerp(lerp(lerp(hash13(i), hash13(i + float3(1, 0, 0)), f.x),
	                 lerp(hash13(i + float3(0, 1, 0)), hash13(i + float3(1, 1, 0)), f.x), f.y),
	            lerp(lerp(hash13(i + float3(0, 0, 1)), hash13(i + float3(1, 0, 1)), f.x),
	                 lerp(hash13(i + float3(0, 1, 1)), hash13(i + float3(1, 1, 1)), f.x), f.y), f.z);
}

float fbm(float3 p)
{
	float sum = valueNoise(p) * 0.55f;
	float weight = 0.55f;
	[branch] if (TESR_SandstormQuality.y > 1.5f) {
		sum += valueNoise(p * 2.03f + 17.1f) * 0.3f;
		weight += 0.3f;
		[branch] if (TESR_SandstormQuality.y > 2.5f) {
			sum += valueNoise(p * 4.01f + 41.7f) * 0.15f;
			weight += 0.15f;
		}
	}
	return sum / weight;
}

float phase(float cosTheta, float g)
{
	float g2 = g * g;
	return (1.0f - g2) / (4.0f * 3.14159265f * pow(max(1.0f + g2 - 2.0f * g * cosTheta, 1e-4f), 1.5f));
}

float SunCascadeShadow(float3 position)
{
	float4x4 lightTransform;
	float2 quadrant;
	float bleed;
	[branch] if (length(position - TESR_ShadowNearCenter.xyz) < TESR_ShadowNearCenter.w) {
		lightTransform = TESR_ShadowCameraToLightTransformNear; quadrant = float2(0.0f, 0.0f); bleed = 0.1f;
	}
	else if (length(position - TESR_ShadowMiddleCenter.xyz) < TESR_ShadowMiddleCenter.w) {
		lightTransform = TESR_ShadowCameraToLightTransformMiddle; quadrant = float2(0.5f, 0.0f); bleed = 0.2f;
	}
	else if (length(position - TESR_ShadowFarCenter.xyz) < TESR_ShadowFarCenter.w) {
		lightTransform = TESR_ShadowCameraToLightTransformFar; quadrant = float2(0.0f, 0.5f); bleed = 0.6f;
	}
	else if (length(position - TESR_ShadowLodCenter.xyz) < TESR_ShadowLodCenter.w) {
		lightTransform = TESR_ShadowCameraToLightTransformLod; quadrant = float2(0.5f, 0.5f); bleed = 0.8f;
	}
	else return 1.0f;
	float4 lightSpace = SunCascadeTexCoord(mul(float4(position, 1.0f), lightTransform));
	float4 moments = tex2Dlod(TESR_ShadowAtlas, float4(lightSpace.xy * 0.5f + quadrant, 0.0f, 0.0f));
	float bias = TESR_ShadowFormatData.x == 0.0f ? 0.00001f : 0.01f;
	if (TESR_ShadowFormatData.x == 0.0f) return GetLightAmountValueVSM(moments.xy, lightSpace.z, bias, bleed);
	if (TESR_ShadowFormatData.x == 1.0f) return GetLightAmountValueEVSM2(moments.xy, lightSpace.z, bias, bleed, TESR_ShadowFormatData.y);
	return GetLightAmountValueEVSM4(moments, lightSpace.z, bias, bleed, TESR_ShadowFormatData.y);
}

float SunVisibility(float3 relative)
{
	[branch] if (TESR_ShadowFade.y < 0.5f || TESR_ShadowFade.x >= 0.999f) return 1.0f;
	return lerp(saturate(SunCascadeShadow(relative)), 1.0f, saturate(TESR_ShadowFade.x));
}


float OpenAbove(float3 relative)
{
	[branch] if (TESR_SandstormCover.x < 0.5f) return 1.0f;
	float4 ortho = mul(float4(relative, 1.0f), TESR_ShadowCameraToLightTransformOrtho);
	ortho.xyz /= ortho.w;
	if (abs(ortho.x) > 1.0f || abs(ortho.y) > 1.0f || ortho.z < 0.0f || ortho.z > 1.0f) return 1.0f;
	float top = tex2Dlod(TESR_OrthoMapBuffer, float4(ortho.x * 0.5f + 0.5f, ortho.y * -0.5f + 0.5f, 0.0f, 0.0f)).r;
	return top > ortho.z - 0.0001f;
}

static const float LeeReach[8] = { 50.0f, 110.0f, 190.0f, 290.0f, 410.0f, 550.0f, 710.0f, 900.0f };

float InTheWind(float3 relative, float2 wind)
{
	float reached = 1.0f;
	[unroll] for (int k = 0; k < 8; k++)
		reached *= OpenAbove(relative + float3(-wind * LeeReach[k], LeeReach[k] * 0.2f));
	return reached;
}

float InTheWindCoarse(float3 relative, float2 wind)
{
	float reached = 1.0f;
	[unroll] for (int k = 1; k < 8; k += 2)
		reached *= OpenAbove(relative + float3(-wind * LeeReach[k], LeeReach[k] * 0.2f));
	return reached;
}


float ViewDistance(float2 coord, float visibility)
{
	float depth = readDepthLod(coord);
	if (depth / farZ >= 0.9961f) return visibility * 6.0f;
	return length(toWorld(coord) * depth);
}

float3 PointGlow(float4 light, float4 color, float3 camera, float3 dir, float distance, float density) {
    [branch] if (light.w <= 0.0f || color.w <= 0.0f) return 0.0f;
    float3 toLight = light.xyz - camera;
    float along = dot(toLight, dir);
    float across = sqrt(max(dot(toLight, toLight) - along * along, 0.0f) + light.w * light.w * 0.01f);
    float swept = (atan((distance - along) / across) + atan(along / across)) / across;
    float through = exp(-density * clamp(along, 0.0f, distance));
    // lamp beams: dust scatters mostly forward, so looking toward a lamp it gets a bright halo
    float toward = saturate(along / max(length(toLight), 1.0f));
    float t2 = toward * toward, t4 = t2 * t2, t8 = t4 * t4;
    float beam = 1.0f + TESR_SandstormFront2.z * (1.5f * t8 + 5.0f * t8 * t8 * t8);
    return linearize(color.rgb) * color.w * light.w * light.w * swept * through * beam;
}

// ---- storm front: a vertical plane across the wind that moves over the camera. Arriving (side 1) the storm lies upwind of it;
// leaving (side -1) the storm lies downwind of it ----
// share of the storm at distance t along the ray (1 everywhere when there is no front)
float FrontShare(float3 dir, float t)
{
	float side = TESR_SandstormFront.z;
	if (side == 0.0f) return 1.0f;
	float upwind = -dot(dir.xy, TESR_SandstormWind.xy) * t;
	float past = smoothstep(TESR_SandstormFront.x - TESR_SandstormFront.y, TESR_SandstormFront.x + TESR_SandstormFront.y, upwind);
	return side > 0.0f ? past : 1.0f - past;
}

// the length of the ray's stretch [from, distance] that is inside the storm
float FrontLength(float3 dir, float from, float distance)
{
	float length0 = max(distance - from, 0.0f);
	if (TESR_SandstormFront.z == 0.0f) return length0;
	float k = -dot(dir.xy, TESR_SandstormWind.xy);
	float k2 = abs(k) < 1e-4f ? 1e-4f : k;
	float crossing = TESR_SandstormFront.x / k2;
	if ((k2 > 0.0f) == (TESR_SandstormFront.z > 0.0f)) return max(distance - max(from, crossing), 0.0f);
	return max(min(distance, max(crossing, 0.0f)) - from, 0.0f);
}

// 0 .. 1: how much the front is seen as a wall from outside (the camera is not in the storm); fades as the camera reaches it
float WallShare()
{
	return TESR_SandstormFront.z == 0.0f ? 0.0f : saturate((TESR_SandstormFront.z * TESR_SandstormFront.x - TESR_SandstormFront.y * 0.5f) / (TESR_SandstormFront.y * 2.0f));
}

// The full resolution pass's wall (it has no constant registers to spare): a flat face with a bent crest. x opacity,
// y height share 0 foot .. 1 top. billow is a value 0..1 that bends the crest.
float2 FrontWall(float3 dir, float distance, float billow)
{
	float k = -dot(dir.xy, TESR_SandstormWind.xy) * TESR_SandstormFront.z;
	if (k <= 0.02f) return 0.0f;
	float t = TESR_SandstormFront.x * TESR_SandstormFront.z / k;
	if (t >= distance) return 0.0f;
	float h = dir.z * t + 200.0f;
	float top = TESR_SandstormFront2.x * saturate(0.2f + 1.6f * (billow - 0.1f)) * 1.3f;
	float alpha = (1.0f - smoothstep(0.7f * top, top + 1.0f, h)) * smoothstep(0.02f, 0.35f, k) * TESR_SandstormFront2.y;
	return float2(alpha, saturate(h / max(top, 1.0f)));
}

// lightning inside the storm: light from the strike, strongest where the ray passes near it
float3 FlashInDust(float3 dir, float distance)
{
	float3 added = 0.0f;
	if (TESR_SandstormFlash.w > 0.0f) {
		float along = clamp(dot(TESR_SandstormFlash.xyz, dir), 0.0f, distance);
		float3 offset = dir * along - TESR_SandstormFlash.xyz;
		float radius2 = TESR_SandstormFlashColor.w * TESR_SandstormFlashColor.w;
		added = TESR_SandstormFlashColor.rgb * TESR_SandstormColor.rgb * TESR_SandstormFlash.w * (0.15f + 0.85f * radius2 / max(radius2 + dot(offset, offset), 1.0f));
	}
	return added;
}


float4 SandstormPS(VSOUT IN) : COLOR0
{
	float2 uv = IN.UVCoord;
	float4 color = linearize(tex2D(TESR_RenderedBuffer, uv));

	float intensity = TESR_SandstormData.x;
	float density = TESR_SandstormData.y * intensity;
	float visibility = TESR_SandstormData.z;
	float heightFalloff = TESR_SandstormData.w;
	float time = TESR_SandstormWind.w;
	float2 wind = TESR_SandstormWind.xy;
	float speed = TESR_SandstormWind.z;
	float billowing = TESR_SandstormShape.x;
	float noiseScale = TESR_SandstormShape.y;

	float3 dir = normalize(toWorld(uv));

	float fullDensity = max(TESR_SandstormData.y, 1e-6f);
	float2 texel = TESR_ReciprocalResolution.xy * 2.0f;
	float distance;
	[branch] if (TESR_SandstormQuality.z > 0.5f) {
		float shown = 0.0f;
		[unroll] for (int y = -1; y <= 1; y++)
			[unroll] for (int x = -1; x <= 1; x++)
				shown += (2 - abs(x)) * (2 - abs(y)) * exp(-ViewDistance(uv + float2(x, y) * texel, visibility) * fullDensity);
		distance = min(-log(max(shown / 16.0f, 1e-9f)) / fullDensity, visibility * 6.0f);
	}
	else distance = ViewDistance(uv, visibility);

	float3 camera = TESR_CameraPosition.xyz;

	float start = 0.0f;
	float surfaceDetail = 1.0f;
	[branch] if (TESR_SandstormWater.x > 0.0f) {
		start = dir.z > 1e-3f ? TESR_SandstormWater.y / dir.z : 1e9f;
		[branch] if (start < 1e8f && abs(distance - start) <= max(64.0f, start * 0.05f)) {
			distance = start + visibility * 6.0f;
			float2 spread = TESR_ReciprocalResolution.xy * 3.0f;
			const float3 toLuma = float3(0.2126f, 0.7152f, 0.0722f);
			float around = dot(linearize(tex2Dlod(TESR_RenderedBuffer, float4(uv + float2(spread.x, 0.0f), 0.0f, 0.0f))).rgb, toLuma)
				+ dot(linearize(tex2Dlod(TESR_RenderedBuffer, float4(uv - float2(spread.x, 0.0f), 0.0f, 0.0f))).rgb, toLuma)
				+ dot(linearize(tex2Dlod(TESR_RenderedBuffer, float4(uv + float2(0.0f, spread.y), 0.0f, 0.0f))).rgb, toLuma)
				+ dot(linearize(tex2Dlod(TESR_RenderedBuffer, float4(uv - float2(0.0f, spread.y), 0.0f, 0.0f))).rgb, toLuma);
			float difference = dot(color.rgb, toLuma) / max(around * 0.25f, 1e-4f) - 1.0f;
			surfaceDetail = 1.0f + 0.8f * difference * (1.0f - smoothstep(0.12f, 0.3f, abs(difference)));
		}
		[branch] if (start >= distance) return delinearize(color);
		distance -= start;
		camera += dir * start;
	}

	float daytime = smoothstep(0.1f, 0.6f, TESR_SunAmount.x);
	float3 ambient = (linearize(TESR_FogColor.rgb) * 0.6f + linearize(TESR_SunAmbient.rgb) * 0.4f) * TESR_SandstormLights.z;
	float3 sunLight = linearize(TESR_SunColor.rgb) * TESR_SandstormLights.y * daytime;
	float sunPhase = phase(dot(dir, normalize(TESR_SunPosition.xyz)), 0.55f) * 4.0f * 3.14159265f;
	float3 dustAmbient = TESR_SandstormColor.rgb * ambient * TESR_SandstormColor.w;
	float3 dustSun = TESR_SandstormColor.rgb * sunLight * lerp(0.35f, sunPhase, saturate(TESR_SandstormShape.w * 0.5f)) * max(TESR_SandstormShape.w, 0.25f)
		* TESR_SandstormColor.w;
	float3 dustLight = dustAmbient + dustSun;

	float travelled = speed * time + TESR_SandstormGust.x;
	float3 drift = float3(wind * travelled, -speed * 0.05f * time);
	float jitter = frac(52.9829189f * frac(dot(uv / TESR_ReciprocalResolution.xy, float2(0.06711056f, 0.00583715f))) + time * 7.123f);

	float marchEnd = min(distance, visibility * 1.5f);
	float transmittance = 1.0f;
	float3 scattered = 0.0f;
	float nearCut = TESR_SandstormEmissive.y;
	float nearTransmittance = 1.0f;
	float3 nearScattered = 0.0f;
	const float Steps = TESR_SandstormQuality.x;
	[loop] for (int i = 0; i < MaxSteps; i++) {
		[branch] if (i >= Steps) continue;
		float t0 = marchEnd * pow((i + jitter) / Steps, 2.0f);
		float t1 = marchEnd * pow(min(i + 1 + jitter, Steps) / Steps, 2.0f);
		float3 p = camera + dir * (0.5f * (t0 + t1));
		float height = exp(-max(p.z - camera.z + 200.0f, 0.0f) / heightFalloff);
		float clouds = fbm((p - drift) / noiseScale);
		float local = density * height * lerp(1.0f, saturate(clouds * 2.2f - 0.35f) * 1.8f, billowing) * (t1 - t0);
		float middle = 0.5f * (t0 + t1);
		[branch] if (start + middle < 500.0f) local *= lerp(lerp(0.35f, 1.0f, InTheWindCoarse(dir * (start + middle), wind)), 1.0f, smoothstep(350.0f, 500.0f, start + middle));
		local *= FrontShare(dir, start + middle);
		float absorbed = 1.0f - exp(-local);
		float3 light = dustAmbient + dustSun * SunVisibility(dir * (start + middle));
		scattered += transmittance * absorbed * light * (0.8f + 0.4f * clouds);
		transmittance *= 1.0f - absorbed;
		float nearShare = saturate((nearCut - t0) / max(t1 - t0, 1e-3f));
		float nearAbsorbed = 1.0f - exp(-local * nearShare);
		nearScattered += nearTransmittance * nearAbsorbed * light * (0.8f + 0.4f * clouds);
		nearTransmittance *= 1.0f - nearAbsorbed;
	}

	float endHeight = exp(-max(dir.z * marchEnd + 200.0f, 0.0f) / heightFalloff);
	float wallShare = WallShare();
	float2 wall = 0.0f;
	[branch] if (wallShare > 0.0f) {
		float across = dot(dir.xy, float2(-wind.y, wind.x)) * 7.0f;   // sines, not noise: no constant registers to spare
		wall = FrontWall(dir, readDepth(uv) / farZ >= 0.9961f ? 1e9f : start + distance, 0.5f + 0.25f * sin(across) * sin(across * 0.44f + dir.z * 9.0f));
		wall.x *= wallShare;
	}
	float haze = (1.0f - exp(-FrontLength(dir, start + marchEnd, start + distance) * density * lerp(endHeight, 1.0f, 0.5f))) * (1.0f - wallShare);
	scattered += transmittance * (haze * dustLight + wall.x * (dustAmbient * lerp(0.4f, 0.8f, wall.y) + dustSun * lerp(0.08f, 0.3f, wall.y)));
	transmittance *= 1.0f - saturate(haze + wall.x);
	scattered += FlashInDust(dir, distance) * (1.0f - transmittance);
	float3 dustScattered = scattered;

	[branch] if (TESR_SandstormLights.x > 0.0f && start <= 0.0f) {
		float3 glow = 0.0f;
		[loop] for (int l = 0; l < 12; l++) {
			glow += PointGlow(TESR_ShadowLightPosition[l], TESR_LightColor[l], camera, dir, distance, density);
			glow += PointGlow(TESR_LightPosition[l], TESR_LightColor[12 + l], camera, dir, distance, density);
		}
		scattered += glow * density * TESR_SandstormColor.rgb * TESR_SandstormLights.x * 0.01f * TESR_SandstormFront.w;
	}

	float3 result = color.rgb * transmittance + scattered;

	float rawDepth = readDepth(uv);
	bool skyBehind = rawDepth / farZ >= 0.9961f;
	float emissive = 0.0f;
	[branch] if (TESR_SandstormEmissive.x > 0.0f) {
		float dustLuma = max(dot(dustLight, float3(0.2126f, 0.7152f, 0.0722f)), 1e-4f) * TESR_SandstormEmissive.x * (skyBehind ? 2.0f : 1.0f);
		emissive = saturate((dot(color.rgb, float3(0.2126f, 0.7152f, 0.0722f)) - dustLuma) / dustLuma);
		float3 nearResult = color.rgb * nearTransmittance + nearScattered + (scattered - dustScattered);
		result = lerp(result, nearResult, emissive);
	}
	result *= surfaceDetail;
	return delinearize(float4(result, color.a));
}

// ---- Half-resolution path ----
// March (half res): rgb the light the dust sends toward the eye, a how much of the scene shows through.
// Temporal (half res): blends it into the reprojected history. Composite (full res): depth-aware upsample, then the sharp parts
// (sand running over the ground, streaks, the dimmed sun disk).
static const int MaxHalfSteps = 24;
static const float3 Extinction = float3(0.8f, 1.0f, 1.35f);   // blue is lost first, so the sun reddens through the dust

float4 SandNoise(float3 uvw)
{
	return tex3Dlod(TESR_SandNoise3D, float4(uvw, 0.0f));
}

float SandTile()
{
	return max(TESR_SandstormShape.y, 100.0f) * 4.0f;   // the noise volume's red channel has 4 cells per tile
}

float Billow(float n)
{
	return lerp(1.0f, saturate(n * 2.8f - 0.85f) * 2.2f, TESR_SandstormShape.x);
}

struct SandLight
{
	float3 ambient;
	float3 sun;      // the sun's light with the phase toward the eye, before shadows and the dust's own dimming
	float3 sunDir;
};

SandLight GetSandLight(float3 dir)
{
	SandLight L;
	float daytime = smoothstep(0.1f, 0.6f, TESR_SunAmount.x);
	L.sunDir = normalize(TESR_SunPosition.xyz);
	L.ambient = (linearize(TESR_FogColor.rgb) * 0.6f + linearize(TESR_SunAmbient.rgb) * 0.4f) * TESR_SandstormLights.z * TESR_SandstormColor.w;
	float sunPhase = phase(dot(dir, L.sunDir), 0.55f) * 4.0f * 3.14159265f;
	L.sun = linearize(TESR_SunColor.rgb) * TESR_SandstormLights.y * daytime * TESR_SandstormColor.w
		* lerp(0.35f, sunPhase, saturate(TESR_SandstormShape.w * 0.5f)) * max(TESR_SandstormShape.w, 0.25f);
	return L;
}

// How much sunlight (per colour) gets through the storm: the column overhead (longer for a low sun; set by the storm's strength, not
// by Visibility, so thin-haze looks dim the sun too) plus the dust right around the point (height 0..1, thickness toward the sun).
float3 SunThrough(float height, float nearThickness, float3 sunDir)
{
	float column = 0.5f / max(sunDir.z, 0.25f);
	float tau = TESR_SandstormData.x * TESR_SandstormFront.w * (column + TESR_SandstormData.y * height * nearThickness);
	// the second term stands for light scattered more than once: a thick storm stays orange instead of going black
	float3 depth = tau * TESR_SandstormShadow.w * Extinction;
	return exp(-depth) * 0.65f + exp(-depth * 0.25f) * 0.35f;
}

// high 0 .. 1: the dense dust low down is red-brown (LowColor), higher up it is the lighter DustColor
float3 DustAlbedo(float lit, float high)
{
	return lerp(TESR_SandstormShadow.rgb, lerp(TESR_SandstormLow.rgb, TESR_SandstormColor.rgb, saturate(high)), saturate(lit));
}

float HighAt(float above)
{
	return saturate((above - 100.0f) / (TESR_SandstormData.w * 0.5f));
}

// a camera relative point in the dust's pattern: stretched along the wind, anchored to the world by the phase
float3 DustCoord(float3 relative, float tile)
{
	float2 wind = TESR_SandstormWind.xy;
	return float3(dot(relative.xy, wind) / (tile * TESR_SandstormRibbon.w), dot(relative.xy, float2(-wind.y, wind.x)) / tile,
		relative.z / (tile * 0.6f)) + TESR_SandstormDrift.xyz;
}

// ---- The storm front's wall, marched with long steps: a towering cauliflower face, dense and dark at its foot, its heads lit
// by the sun. v is the depth into the storm from the plane; the noise pushes the face in and out of it.
float WallDensityAt(float3 relative, float height, out float top, bool fine)
{
	float side = TESR_SandstormFront.z;
	float H = TESR_SandstormFront2.x;
	float2 wind = TESR_SandstormWind.xy;
	float v = side * (-dot(relative.xy, wind) - TESR_SandstormFront.x);
	float c = dot(TESR_CameraPosition.xy + relative.xy, float2(-wind.y, wind.x));
	float roll = TESR_SandstormWind.w * 0.01f * TESR_SandstormLow.w;
	float3 coord = float3(c / (H * 1.7f), height / (H * 1.2f) - roll, v / (H * 1.7f) + roll * 0.4f);
	float big = SandNoise(coord).r;
	float small = fine ? SandNoise(coord * 3.0f + big * 0.35f).g : 0.5f;
	float head = SandNoise(float3(coord.x * 1.3f, 0.21f, roll)).g;
	top = H * (0.55f + 0.75f * head + 0.3f * (abs(small - 0.5f) - 0.2f));
	float bulge = H * 0.45f * (saturate(abs(big - 0.5f) * 3.0f) + 0.6f * saturate(abs(small - 0.5f) * 3.0f) - 0.55f);
	return smoothstep(0.0f, H * 0.1f, v + bulge) * (1.0f - smoothstep(top * 0.8f, top, height));
}

// rgb the wall's light toward the eye, a how much it hides
float4 MarchWall(float3 dir, float distance, float jitter, SandLight L)
{
	float side = TESR_SandstormFront.z;
	float H = TESR_SandstormFront2.x;
	float k = -dot(dir.xy, TESR_SandstormWind.xy) * side;
	if (k < 0.04f) return 0.0f;
	float x = TESR_SandstormFront.x * side;   // how far outside the storm the camera is
	float t0 = max((x - H * 0.5f) / k, 0.0f);
	float t1 = min((x + H * 0.8f) / k, distance);
	if (dir.z > 0.01f) t1 = min(t1, H * 1.45f / dir.z);
	if (t1 <= t0) return 0.0f;
	float stepLength = (t1 - t0) / 14.0f;
	float sigma = TESR_SandstormFront2.w * 6.0f / H;
	float3 toSun = L.sunDir * (H * 0.18f);
	float through = 1.0f;
	float3 light = 0.0f;
	[loop] for (int i = 0; i < 14; i++) {
		if (through < 0.02f) break;
		float3 p = dir * (t0 + stepLength * (i + jitter));
		float height = p.z + 200.0f;
		float top, unused;
		float d = WallDensityAt(p, height, top, true);
		[branch] if (d > 0.01f) {
			float share = saturate(height / max(top, 1.0f));
			float blocked = WallDensityAt(p + toSun, height + toSun.z, unused, false);
			float lit = saturate(0.95f - 0.85f * blocked + (share - 0.55f) * 0.5f);
			float3 albedo = lerp(TESR_SandstormShadow.rgb * 0.8f, lerp(TESR_SandstormLow.rgb, TESR_SandstormColor.rgb, saturate(share * 1.4f)), lit);
			float3 here = albedo * (L.ambient * lerp(0.45f, 1.1f, share) + L.sun * (0.08f + 0.7f * lit));
			float absorbed = 1.0f - exp(-d * (2.0f - share) * sigma * stepLength);
			light += through * absorbed * here;
			through *= 1.0f - absorbed;
		}
	}
	float fade = smoothstep(0.04f, 0.25f, k) * TESR_SandstormFront2.y;
	return float4(light, 1.0f - through) * fade;
}

// how far the sky counts as, for the upsample and the history: past the wall while one is up
float Reach(float visibility)
{
	return TESR_SandstormFront.z == 0.0f ? visibility : max(visibility, abs(TESR_SandstormFront.x) * 0.5f);
}

float4 MarchPS(VSOUT IN, float2 vpos : VPOS) : COLOR0
{
	float2 uv = (floor(vpos) * 2.0f + 0.5f) * TESR_ReciprocalResolution.xy;   // the top left pixel of the 2 x 2 block
	float density = TESR_SandstormData.y * TESR_SandstormData.x;
	float visibility = TESR_SandstormData.z;
	float heightFalloff = TESR_SandstormData.w;
	float hazeFalloff = heightFalloff * 3.0f;
	float noiseScale = TESR_SandstormShape.y;
	float tile = SandTile();
	float upper = TESR_SandstormLayers.y;
	float steps = TESR_SandstormLayers.z;
	float2 wind = TESR_SandstormWind.xy;

	float3 dir = normalize(toWorld(uv));
	float3 camera = TESR_CameraPosition.xyz;
	float distance = ViewDistance(uv, visibility);
	SandLight L = GetSandLight(dir);
	float churn = TESR_SandstormLow.w;
	float stretch = TESR_SandstormRibbon.w;
	// the sun's direction in the pattern's stretched coordinates, for the short march toward it
	float3 sunStep = float3(dot(L.sunDir.xy, wind) / (tile * stretch), dot(L.sunDir.xy, float2(-wind.y, wind.x)) / tile, L.sunDir.z / (tile * 0.6f)) * noiseScale;

	float jitter = frac(tex2Dlod(TESR_BlueNoiseSampler, float4(vpos / 256.0f, 0.0f, 0.0f)).r + TESR_SandstormHalf.z * 0.61803398875f);
	float marchEnd = min(distance, visibility * 1.5f);
	float transmittance = 1.0f;
	float3 scattered = 0.0f;
	[loop] for (int i = 0; i < MaxHalfSteps; i++) {
		if (i >= steps || transmittance < 0.01f) break;
		float a0 = i / steps, a1 = (i + 1) / steps;
		float t0 = marchEnd * a0 * a0;
		float t1 = marchEnd * a1 * a1;
		float t = lerp(t0, t1, jitter);
		float3 rel = dir * t;
		float above = max(rel.z + 200.0f, 0.0f);
		float height = exp(-above / heightFalloff);
		// billows drawn out along the wind, pushed around by a larger pattern that wells upward, and rolled over as they travel
		float3 q = DustCoord(rel, tile);
		float2 warp = SandNoise(q / 3.0f - float3(0.0f, 0.0f, TESR_SandstormDrift.w)).gb - 0.5f;
		q.yz += warp * 0.35f;
		float roll = (q.x * 3.0f + warp.x) * 6.2831853f - TESR_SandstormWind.w * 0.9f;
		q.xz += churn * float2(0.03f * cos(roll), 0.09f * sin(roll));
		float4 octaves = SandNoise(q);
		float n = dot(octaves, float4(0.5f, 0.27f, 0.15f, 0.08f));
		// dark pockets and lighter gaps passing by
		float pocket = SandNoise(q * 0.25f + 0.37f).r;
		float gaps = lerp(1.0f, saturate(pocket * 2.6f - 0.8f) * 1.9f, TESR_SandstormShape.x * 0.8f);
		float body = density * height * Billow(n) * gaps;
		float haze = density * 0.2f * upper * exp(-above / hazeFalloff);
		float local = (body + haze) * (t1 - t0);
		[branch] if (t < 500.0f) local *= lerp(lerp(0.35f, 1.0f, InTheWindCoarse(rel, wind)), 1.0f, smoothstep(350.0f, 500.0f, t));
		local *= FrontShare(dir, t);
		float absorbed = 1.0f - exp(-local);

		// a short march toward the sun: two samples of the big shapes
		float n1 = SandNoise(q + sunStep * 0.3f).r;
		float n2 = SandNoise(q + sunStep * 1.2f).r;
		float lit = 0.65f + (n - 0.5f * (n1 + n2)) * 1.8f;   // thinner toward the sun = the lit side of a billow
		lit -= (pocket - 0.5f) * 0.7f;                       // and the dense pockets are the dark ones
		float shadow = SunVisibility(rel);
		float3 sunThrough = SunThrough(height, (Billow(n1) * 0.2f + Billow(n2) * 0.5f) * noiseScale, L.sunDir);
		float3 light = DustAlbedo(lit * lerp(0.5f, 1.0f, shadow), HighAt(above)) * (L.ambient + L.sun * sunThrough * shadow);
		scattered += transmittance * absorbed * light;
		transmittance *= 1.0f - absorbed;
	}

	// beyond the march: the body thinned by height, and the upper haze. While the front is seen from outside, its wall instead.
	float endAbove = max(dir.z * marchEnd + 200.0f, 0.0f);
	float endHeight = exp(-endAbove / heightFalloff);
	// far off the upper haze keeps a share of the density at any height (half at UpperHaze 1, as the full resolution pass), so the
	// sky is covered however low HeightFalloff is
	float wallShare = WallShare();
	float tail = (1.0f - exp(-FrontLength(dir, marchEnd, distance) * density * lerp(endHeight, 1.0f, saturate(0.5f * upper)))) * (1.0f - wallShare);
	float3 farLight = DustAlbedo(0.65f, HighAt(endAbove)) * (L.ambient + L.sun * SunThrough(endHeight, noiseScale * 0.7f, L.sunDir));
	scattered += transmittance * tail * farLight;
	transmittance *= 1.0f - tail;
	[branch] if (wallShare > 0.0f) {
		// the sky is behind any front, however far off the front is
		float4 wall = MarchWall(dir, readDepthLod(uv) / farZ >= 0.9961f ? 1e9f : distance, jitter, L) * wallShare;
		scattered += transmittance * wall.rgb;
		transmittance *= 1.0f - wall.a;
	}
	scattered += FlashInDust(dir, distance) * (1.0f - transmittance);

	[branch] if (TESR_SandstormLights.x > 0.0f) {
		float3 glow = 0.0f;
		[loop] for (int l = 0; l < 12; l++) {
			glow += PointGlow(TESR_ShadowLightPosition[l], TESR_LightColor[l], camera, dir, distance, density);
			glow += PointGlow(TESR_LightPosition[l], TESR_LightColor[12 + l], camera, dir, distance, density);
		}
		scattered += glow * density * TESR_SandstormColor.rgb * TESR_SandstormLights.x * 0.01f * TESR_SandstormFront.w;
	}
	return float4(scattered, transmittance);
}

float4 TemporalPS(VSOUT IN, float2 vpos : VPOS) : COLOR0
{
	float2 texel = TESR_SandstormHalf.xy;
	float2 here = (floor(vpos) + 0.5f) * texel;
	float4 current = tex2Dlod(TESR_SandCurrent, float4(here, 0.0f, 0.0f));
	float weight = TESR_SandstormLayers.w;
	[branch] if (weight <= 0.0f) return current;
	float4 lo = current, hi = current;
	[unroll] for (int y = -1; y <= 1; y++) {
		[unroll] for (int x = -1; x <= 1; x++) {
			float4 n = tex2Dlod(TESR_SandCurrent, float4(here + float2(x, y) * texel, 0.0f, 0.0f));
			lo = min(lo, n); hi = max(hi, n);
		}
	}
	// reproject the dust at a typical depth along this ray: the camera's turn and walk, and the wind
	float2 uv = (floor(vpos) * 2.0f + 0.5f) * TESR_ReciprocalResolution.xy;
	float3 dir = normalize(toWorld(uv));
	// (with a front's wall far off, its dust is that far away)
	float depth = min(ViewDistance(uv, Reach(TESR_SandstormData.z)), max(TESR_SandstormData.z * 0.4f, WallShare() * abs(TESR_SandstormFront.x)));
	float4 clipPos = mul(float4(dir * depth + TESR_SandstormMove.xyz, 1.0f), TESR_SandstormPrevViewProj);
	[branch] if (clipPos.w <= 0.0f) return current;
	float2 previous = clipPos.xy / clipPos.w * float2(0.5f, -0.5f) + 0.5f;
	[branch] if (any(previous < 0.0f) || any(previous > 1.0f)) return current;
	// the history is read where that half resolution texel was drawn (its block's top left pixel, not its middle)
	float4 history = tex2Dlod(TESR_SandHistory, float4(previous + 0.5f * texel - TESR_ReciprocalResolution.xy * 0.5f, 0.0f, 0.0f));
	float4 slack = (hi - lo) * 0.25f;
	history = clamp(history, lo - slack, hi + slack);
	return lerp(current, history, weight);
}

// The half resolution dust for a full resolution pixel: the four nearest texels, weighted by how well their depth fits this one.
float4 UpsampleDust(float2 vpos, float distance, float visibility)
{
	float2 at = floor(vpos) * 0.5f;
	float2 base = floor(at);
	float2 f = at - base;
	float limit = Reach(visibility) * 6.0f;
	float4 sum = 0.0f;
	float total = 0.0f;
	[unroll] for (int y = 0; y < 2; y++) {
		[unroll] for (int x = 0; x < 2; x++) {
			float2 cell = base + float2(x, y);
			float lowDistance = ViewDistance((cell * 2.0f + 0.5f) * TESR_ReciprocalResolution.xy, visibility);
			float bilinear = (x ? f.x : 1.0f - f.x) * (y ? f.y : 1.0f - f.y) + 0.02f;
			float fit = abs(min(lowDistance, limit) - min(distance, limit)) / max(min(distance, limit), 100.0f);
			float w = bilinear / (0.01f + fit);
			sum += tex2Dlod(TESR_SandHistory, float4((cell + 0.5f) * TESR_SandstormHalf.xy, 0.0f, 0.0f)) * w;
			total += w;
		}
	}
	return sum / total;
}

float3 RelativeAt(float2 uv)
{
	return toWorld(uv) * readDepthLod(uv);
}

// The upwind shelter test as one real loop (the unrolled ones above need more branch registers than this pass has).
float SheltersFrom(float3 relative, float2 wind)
{
	float reached = 1.0f;
	int first = TESR_SandstormQuality.w > 0.5f ? 0 : 1;
	int stride = TESR_SandstormQuality.w > 0.5f ? 1 : 2;
	int count = TESR_SandstormQuality.w > 0.5f ? 8 : 4;
	[loop] for (int k = 0; k < 8; k++) {
		if (k >= count) break;
		float reach = 50.0f + (first + k * stride) * (50.0f + (first + k * stride) * 10.0f);   // LeeReach
		reached *= OpenAbove(relative + float3(-wind * reach, reach * 0.2f));
	}
	return reached;
}

float4 CompositePS(VSOUT IN, float2 vpos : VPOS) : COLOR0
{
	float2 uv = IN.UVCoord;
	float4 color = linearize(tex2Dlod(TESR_RenderedBuffer, float4(uv, 0.0f, 0.0f)));

	float intensity = TESR_SandstormData.x;
	float density = TESR_SandstormData.y * intensity;
	float visibility = TESR_SandstormData.z;
	float2 wind = TESR_SandstormWind.xy;
	float2 across = float2(-wind.y, wind.x);
	float tile = SandTile();
	float travel = TESR_SandstormHalf.w;
	float3 camera = TESR_CameraPosition.xyz;
	float3 dir = normalize(toWorld(uv));
	float distance = ViewDistance(uv, visibility);
	bool skyBehind = readDepthLod(uv) / farZ >= 0.9961f;
	SandLight L = GetSandLight(dir);
	float3 sunThrough = SunThrough(0.9f, TESR_SandstormShape.y * 0.7f, L.sunDir);
	float3 dustLight = DustAlbedo(0.65f, 0.2f) * (L.ambient + L.sun * sunThrough);
	float nearShadow = SunVisibility(dir * min(distance, 300.0f));   // one lookup for the near sheets and the sand on the ground near by
	float groundShadow = nearShadow;
	float farShare = skyBehind ? 0.0f : smoothstep(400.0f, 800.0f, distance);
	[branch] if (farShare > 0.0f) groundShadow = lerp(nearShadow, SunVisibility(dir * distance), farShare);

	// the ground: an optional thin haze of sand just above it (GroundSand), and the ribbons: thin streamers snaking over it.
	// Every weight fades smoothly (no hard edge anywhere): how far the surface is below the eye, the distance, the flatness.
	float sandTau = 0.0f;
	float ribbons = 0.0f;
	float sinks = skyBehind ? 0.0f : smoothstep(20.0f, 120.0f, -dir.z * distance);
	float weight = sinks * smoothstep(150.0f, 600.0f, distance) * (1.0f - smoothstep(2500.0f, 5000.0f, distance));
	float ribbonWeight = skyBehind ? 0.0f : smoothstep(8.0f, 60.0f, -dir.z * distance) * smoothstep(80.0f, 220.0f, distance)
		* (1.0f - smoothstep(2000.0f, 4500.0f, distance)) * step(0.001f, TESR_SandstormRibbon.z);
	[branch] if ((TESR_SandstormLayers.x > 0.0f && weight > 0.0f) || ribbonWeight > 0.0f) {
		float3 here = RelativeAt(uv);
		float3 right = RelativeAt(uv + float2(TESR_ReciprocalResolution.x, 0.0f)) - here;
		float3 down = RelativeAt(uv + float2(0.0f, TESR_ReciprocalResolution.y)) - here;
		float3 normal = normalize(cross(right, down));
		float flatness = smoothstep(0.55f, 0.85f, abs(normal.z)) * FrontShare(dir, distance);   // keeps them off walls
		weight *= flatness;
		ribbonWeight *= flatness;
		[branch] if (TESR_SandstormLayers.x > 0.0f && weight > 0.0f) {
			float path = min(105.0f / max(-dir.z, 0.08f), distance);   // length of the ray inside 1.5 m above the ground
			float fineShare = 0.5f * (1.0f - smoothstep(4000.0f, 12000.0f, distance / max(-dir.z, 0.05f)));   // no fine grain a pixel cannot hold
			float n = 0.0f;
			[unroll] for (int k = 0; k < 2; k++) {
				float2 at = camera.xy + here.xy - dir.xy * (path * 0.5f * k);   // at the ground, and halfway along the path
				float2 along = float2(dot(at, wind), dot(at, across));
				float coarse = SandNoise(float3((along.x - travel * 2.0f) / tile, along.y / (tile * 0.25f), 0.37f + 0.19f * k)).g;
				float fine = SandNoise(float3((along.x - travel * 3.0f) / (tile * 0.4f), along.y / (tile * 0.1f), 0.71f + 0.23f * k)).b;
				n += 0.5f * (0.35f + 0.65f * lerp(coarse, fine, fineShare));
			}
			sandTau = density * TESR_SandstormLayers.x * 0.6f * path * n * weight;
		}
		[branch] if (ribbonWeight > 0.0f) {
			// where the ray runs about 25 units above the ground: the streamers lie there, not painted on the surface
			float3 at = here - dir * min(25.0f / max(-dir.z, 0.12f), 200.0f);
			float a = dot(at.xy, wind) / 2400.0f + TESR_SandstormRibbon.x;
			float c = dot(at.xy, across) / 300.0f + TESR_SandstormRibbon.y;
			c += (SandNoise(float3(a * 2.0f, c * 0.25f, 0.31f)).r - 0.5f) * 1.3f;   // snaking
			float n = SandNoise(float3(a, c, 0.13f)).g;
			float thread = 1.0f - smoothstep(0.0f, 0.2f, abs(n - 0.62f));
			thread *= thread;
			float broken = smoothstep(0.38f, 0.68f, SandNoise(float3(a * 3.0f, c * 0.5f, 0.57f)).r);
			// broken up into grains and gusts, so a thread never reads as a painted line
			float grain = SandNoise(float3(a * 11.0f, c * 3.0f, 0.79f)).b;
			ribbons = thread * broken * smoothstep(0.25f, 0.85f, grain) * ribbonWeight;
			[branch] if (ribbons > 0.0f) ribbons *= SheltersFrom(here + float3(0.0f, 0.0f, 25.0f), wind);
		}
	}
	float3 groundLight = DustAlbedo(0.65f, 0.2f) * (L.ambient + L.sun * sunThrough * groundShadow);
	color.rgb = lerp(color.rgb, groundLight, min(1.0f - exp(-sandTau), 0.5f));

	float4 dust = UpsampleDust(vpos, distance, visibility);

	float3 result = color.rgb * dust.a + dust.rgb;
	// the sun shrinks to a small dim disc where the storm hides the sky around it
	[branch] if (skyBehind && TESR_SandstormShadow.w > 0.0f) {
		float toSun = dot(dir, L.sunDir);
		float disk = smoothstep(0.99988f, 0.99995f, toSun);
		float halo = pow(saturate(toSun), 800.0f) * 0.2f;
		float shown = saturate((1.0f - dust.a) * 1.2f) * intensity * TESR_SandstormFront.w * (1.0f - WallShare()) * smoothstep(0.1f, 0.6f, TESR_SunAmount.x);
		float3 face = linearize(TESR_SunColor.rgb) * SunThrough(0.0f, 0.0f, L.sunDir) * 1.4f + dust.rgb * 0.5f;
		result = lerp(result, face, disk * shown * TESR_SandstormShadow.w);
		result += face * halo * shown * TESR_SandstormShadow.w * (1.0f - disk);
	}

	float emissive = 0.0f, nearT = 1.0f;
	[branch] if (TESR_SandstormEmissive.x > 0.0f) {
		// against the lit, undimmed dust (as the full resolution pass has it); the sky is never see-through
		float dustLuma = max(dot(TESR_SandstormColor.rgb * (L.ambient + L.sun), float3(0.2126f, 0.7152f, 0.0722f)), 1e-4f) * TESR_SandstormEmissive.x;
		emissive = skyBehind ? 0.0f : saturate((dot(color.rgb, float3(0.2126f, 0.7152f, 0.0722f)) - dustLuma) / dustLuma);
		// the dust just in front: the march's height factor at camera height, lit half like the dust around it (lamps included), so a
		// see-through glow or smoke does not turn into a dark cut-out at night
		nearT = exp(-density * TESR_SandstormFront.w * exp(-200.0f / TESR_SandstormData.w) * min(distance, TESR_SandstormEmissive.y));
		float3 nearLight = lerp(dustLight, dust.rgb / max(1.0f - dust.a, 1e-3f), 0.5f);
		result = lerp(result, color.rgb * nearT + nearLight * (1.0f - nearT), emissive);
	}

	// ribbons of sand over the ground, thinning out into the brownout with distance
	[branch] if (ribbons > 0.0f) {
		float3 ribbonLight = TESR_SandstormColor.rgb * (L.ambient + L.sun * sunThrough * groundShadow);
		float cover = saturate(ribbons * TESR_SandstormRibbon.z * (0.3f + 0.2f * TESR_SandstormGust.w) * intensity) * exp(-distance / (visibility * 3.0f));
		result = lerp(result, ribbonLight, cover);
	}

	// wind sheets: three slabs of air at growing distances, each with torn wisps of sand drawn out along the wind and racing
	// with it. Far to near, so the near ones pass in front. They show the wind's direction and give parallax. Kept faint and
	// broken up: a solid, bright sheet reads as a flat cartoon blob, above all against the sky.
	float sheetPower = TESR_SandstormSheet.w * TESR_SandstormGust.y * intensity * (skyBehind ? 0.4f : 1.0f);
	[branch] if (sheetPower > 0.0f) {
		float3 sheetLight = lerp(TESR_SandstormLow.rgb, TESR_SandstormColor.rgb, 0.7f) * (L.ambient + L.sun * sunThrough * nearShadow);
		float scale = TESR_SandstormShape.z;
		[loop] for (int s = 2; s >= 0; s--) {
			float t = s == 2 ? 2500.0f : s == 1 ? 900.0f : 300.0f;
			[branch] if (t < distance) {
				float k = s == 2 ? 2.0f : 1.0f;   // whole numbers: the wrapped phases repeat at every slab
				float3 rel = dir * t;
				float3 q = (float3(dot(rel.xy, wind) / (scale * 8.0f), dot(rel.xy, across) / scale, rel.z / (scale * 0.5f)) + TESR_SandstormSheet.xyz) / k
					+ s * float3(0.13f, 0.41f, 0.27f);
				q.z += (SandNoise(q * float3(1.0f, 0.5f, 0.5f)).r - 0.5f) * 0.35f;   // wavy sheets
				float sheet = smoothstep(0.45f, 0.95f, SandNoise(q).g) * smoothstep(0.36f, 0.66f, SandNoise(q * float3(0.5f, 0.25f, 0.25f) + 0.6f).r);
				float4 tear = SandNoise(q * float3(2.0f, 4.0f, 4.0f) + 0.27f);   // torn into fine streaks
				sheet *= smoothstep(0.3f, 0.8f, tear.g * 0.65f + tear.b * 0.35f);
				sheet *= smoothstep(700.0f * k, 50.0f, rel.z + 130.0f);   // low over the ground
				sheet *= saturate((distance - t) / (t * 0.15f + 40.0f)) * exp(-t / (visibility * 3.0f)) * FrontShare(dir, t);
				[branch] if (sheet > 0.005f) {
					if (s < 2) sheet *= SheltersFrom(rel, wind);
					result = lerp(result, sheetLight, saturate(sheet * sheetPower * 0.45f));
				}
			}
		}
	}
	// dev builds only (the DLL passes 0 otherwise): 1 dust.a, 2 see-through weight, 3 nearT, 4 ground sand tau; bottom strip = 0..1 ramp
	[branch] if (TESR_SandstormLights.w > 0.5f) {
		float mode = TESR_SandstormLights.w;
		float v = mode < 1.5f ? dust.a : mode < 2.5f ? emissive : mode < 3.5f ? nearT : sandTau;
		if (uv.y > 0.97f) v = floor(uv.x * 11.0f) * 0.1f;
		return float4(v, v, v, 1.0f);
	}
	return delinearize(float4(result, color.a));
}

technique Sandstorm
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 SandstormPS();
	}
}

technique SandstormMarch
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 MarchPS();
	}
}

technique SandstormTemporal
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 TemporalPS();
	}
}

technique SandstormComposite
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 CompositePS();
	}
}
