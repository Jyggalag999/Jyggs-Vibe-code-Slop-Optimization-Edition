// Sandstorm: weather-driven dust storm (dust plumes, distance haze, sun scattering, lamps seen through dust). Ported from NVR Unofficial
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
float4 TESR_WaterSettings;      // x: water height

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_OrthoMapBuffer : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_ShadowAtlas : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
// ---- The half-resolution path (techniques Field, March, Temporal, Composite) ----
float4 TESR_SandstormTone;     // x: share of the weather's fog colour in the dust's ambient light, y: most colour the dust may add (MaxSaturation), w: SunDim
float4 TESR_SandstormLayers;   // x: sand moving on the ground, y: extra dust hugging the ground, z: march taps, w: history weight (0 = start over)
float4 TESR_SandstormHalf;     // xy: one half-resolution texel (UV), z: frame number (jitter)
float4 TESR_SandstormDrift;    // xy: where the camera is in the dust pattern (wind's frame, noise tiles, wrapped), z: churn phase, w: churn
float4 TESR_SandstormField;    // xy: dust field map centre minus camera, z: the ground at the camera (camera relative), w: world units per ortho depth unit
float4 TESR_SandstormNear;     // xyz: phase of the dust blowing past the camera (noise tiles of NearTile units, wrapped)
float4 TESR_SandstormMove;     // xyz: add to a camera-relative point of this frame to get where its dust was last frame
float4x4 TESR_SandstormPrevViewProj;
// ---- movement and lighting (both paths) ----
float4 TESR_SandstormGust;      // x: extra distance the gusts have pushed the dust (units), w: gust 0..1
float4 TESR_SandstormFront;     // x: storm front, distance upwind of the camera (units), y: its edge width, z: 1 arriving (storm upwind of it), -1 leaving (storm downwind of it), 0 none, w: storm share at the camera
float4 TESR_SandstormFront2;    // x: wall height (units), y: wall opacity, z: lamp beams, w: wall density
float4 TESR_SandstormFlash;     // xyz: nearest point of the lightning strike (camera relative), w: strength (0 = none)
float4 TESR_SandstormFlashColor; // xyz: strike colour (linear), w: radius of its light (units)

sampler3D TESR_SandNoise3D : register(s4) < string ResourceName = "Effects\SandNoise3D.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; ADDRESSW = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_BlueNoiseSampler : register(s5) < string ResourceName = "Effects\bluenoise256.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_SandCurrent : register(s6) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_SandHistory : register(s7) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
// the dust field map (technique SandstormField): r density factor, g dust top height, b sun optical depth / 1000, a gust band
sampler2D TESR_SandField : register(s8) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };

texture NoTexture;

sampler2D TESR_NormalsBuffer : register(s9) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_SandGroundSampler : register(s10) < string ResourceName = "Effects\SandGround\sand_ground.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };

#include "Includes/Helpers.hlsl"
#include "Includes/Depth.hlsl"
#include "Includes/Normals.hlsl"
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
	float noiseScale = TESR_SandstormShape.y * 0.36f;	// its clouds are smaller than the field's plumes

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
// Field (a small map around the camera): how dense and how tall the dust is column by column, and how much sunlight gets in.
// March (half res): along the view ray, the exact height fog with the field's density and height put into it at a few taps.
//   rgb the light the dust sends toward the eye, a how much of the scene shows through.
// Temporal (half res): blends it into the reprojected history. Composite (full res): depth-aware upsample, then what is near
// (dust blowing past, sand creeping over the ground) and the dimmed sun disk.
static const int MaxHalfSteps = 24;
static const float3 Extinction = float3(1.0f, 1.0f, 1.05f);	// sand sized grains dim all colours about alike
static const float3 ToLuma = float3(0.2126f, 0.7152f, 0.0722f);
static const float FieldSize = 12000.0f, FieldRes = 256.0f;	// must match SandstormEffect
static const float FieldK = 2.42f;		// makes the contrasted noise average 1 (measured on SandNoise3D)
static const float NearTile = 600.0f;	// must match SandstormEffect: noise tile of the dust blowing past (cells of 150)
static const float GroundReach = 40.0f;	// the dust hugging the ground thins out over about this height

float4 SandNoise(float3 uvw)
{
	return tex3Dlod(TESR_SandNoise3D, float4(uvw, 0.0f));
}

// ---- the dust field map ----
VSOUT FieldVS(float4 position : POSITION)
{
	VSOUT o;
	position.xy = sign(position.xy);
	o.vertPos = float4(position.xy, 0.0f, 1.0f);
	o.UVCoord = float2(0.5f * (1.0f + position.x), 0.5f * (1.0f - position.y)) + 0.5f / FieldRes;
	return o;
}

// camera relative xy to the dust pattern: plumes PlumeScale across, drawn out Stretch times along the wind, moving with it
float2 PatternAt(float2 rel)
{
	float2 wind = TESR_SandstormWind.xy;
	float tile = TESR_SandstormShape.y * 4.0f;	// the noise volume's red channel has 4 cells per tile
	return float2(dot(rel, wind) / (tile * TESR_SandstormShape.z), dot(rel, float2(-wind.y, wind.x)) / tile) + TESR_SandstormDrift.xy;
}

// x density factor (mean about 1, gaps near 0.1, plumes to 2.4), y the dust's top above the ground
float2 DustColumn(float2 q)
{
	float2 n = SandNoise(float3(q, TESR_SandstormDrift.z)).rg;
	float v = n.x * 0.65f + n.y * 0.35f;
	float density = lerp(1.0f, FieldK * pows(saturate(v * 1.6f - 0.3f), 1.4f), saturate(TESR_SandstormShape.x * 1.3f));
	float top = TESR_SandstormData.w * lerp(0.12f, 0.6f, saturate(0.3f * density + 0.8f * n.y - 0.15f));
	return float2(density, top);
}

float4 FieldPS(VSOUT IN) : COLOR0
{
	float2 q = PatternAt((IN.UVCoord - 0.5f) * FieldSize + TESR_SandstormField.xy);
	// bent by a larger pattern, so the plumes curl instead of lying in blobs or stripes (the same bend all along the sun taps)
	float2 warp = SandNoise(float3(q * 0.5f, TESR_SandstormDrift.z + 0.31f)).gr - 0.5f;
	q += warp * 0.17f;
	float2 here = DustColumn(q);

	float3 sun = normalize(TESR_SunPosition.xyz);
	float flatSun = max(length(sun.xy), 0.001f);
	float up = max(sun.z, 0.08f);
	float2 toward = sun.xy / flatSun;
	float length0 = min(here.y / up, 3000.0f / max(flatSun, 0.1f));	// the way toward the sun inside the dust
	float2 wind = TESR_SandstormWind.xy;
	float tile = TESR_SandstormShape.y * 4.0f;
	float2 perUnit = float2(dot(toward, wind) / (tile * TESR_SandstormShape.z), dot(toward, float2(-wind.y, wind.x)) / tile) * flatSun;
	float depth = 0.0f;
	[unroll] for (int i = 0; i < 8; i++) {
		float along = length0 * (i + 0.5f) / 8.0f;
		float2 there = DustColumn(q + perUnit * along);
		depth += there.x * exp(-along * up / there.y);
	}

	// gust bands lying across the wind
	float gust = saturate((SandNoise(float3(q.x * 2.0f, q.y * 0.5f, 0.77f)).r - 0.45f) * 3.0f);
	return float4(here.x, here.y, depth * length0 / 8000.0f, gust);
}

float4 FieldAt(float2 rel)
{
	return tex2Dlod(TESR_SandField, float4((rel - TESR_SandstormField.xy) / FieldSize + 0.5f, 0.0f, 0.0f));
}

// ---- light ----
struct SandLight
{
	float3 ambient;
	float3 sun;		// the sun's light before the phase, shadows and the dust's own dimming
	float3 phase;	// toward the eye, for light scattered once, twice, three times
	float3 sunDir;
};

SandLight GetSandLight(float3 dir)
{
	SandLight L;
	float daytime = smoothstep(0.1f, 0.6f, TESR_SunAmount.x);
	L.sunDir = normalize(TESR_SunPosition.xyz);
	L.ambient = lerp(linearize(TESR_SunAmbient.rgb), linearize(TESR_FogColor.rgb), TESR_SandstormTone.x) * TESR_SandstormLights.z * TESR_SandstormColor.w;
	L.sun = linearize(TESR_SunColor.rgb) * TESR_SandstormLights.y * daytime * TESR_SandstormColor.w;
	float cosine = dot(dir, L.sunDir);
	float amount = saturate(TESR_SandstormShape.w * 0.5f);
	L.phase = lerp(0.35f, 4.0f * 3.14159265f * float3(phase(cosine, 0.6f), phase(cosine, 0.3f), phase(cosine, 0.15f)), amount) * max(TESR_SandstormShape.w, 0.25f);
	return L;
}

// optical depth toward the sun: the storm's column overhead (longer for a low sun) plus the plumes between (field) above the point
float SunTau(float fieldDepth, float shareAbove, float3 sunDir)
{
	float column = 0.5f / max(sunDir.z, 0.25f);
	return TESR_SandstormTone.w * TESR_SandstormData.x * TESR_SandstormFront.w * (0.4f * column + TESR_SandstormData.y * fieldDepth * 1000.0f * shareAbove);
}

// The light a bit of dust sends toward the eye. TESR_SandstormColor is the grain's single scattering albedo: near white, a
// little warm. Light scattered again and again (three octaves, each dimmed less, aimed less and tinted once more) keeps thick
// dust bright and turns it slowly warmer, so thickness reads as density, not as a colour.
float3 InScatter(SandLight L, float tau, float shadow, float openness)
{
	float3 albedo = TESR_SandstormColor.rgb;
	float3 ambient = L.ambient * (0.5f + 0.5f * openness);
	float3 tint = albedo;
	float3 sum = 0.0f;
	float k = 1.0f;
	[unroll] for (int i = 0; i < 3; i++) {
		sum += tint * k * (ambient + L.sun * L.phase[i] * lerp(1.0f, shadow, k) * exp(-tau * Extinction * k));
		tint *= albedo;
		k *= 0.5f;
	}
	return sum / 1.75f;
}

// how much sunlight reaches a point of the storm that has no field (the sun's disk, the near dust)
float3 SunThrough(float3 sunDir)
{
	return exp(-SunTau(0.7f, 0.7f, sunDir) * Extinction);
}

// the dust adds only so much colour (MaxSaturation x its brightness), whatever colour the weather's lights are
float3 Guard(float3 c)
{
	float luma = dot(c, ToLuma);
	float chroma = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
	float limit = TESR_SandstormTone.y * luma;
	return chroma > limit ? luma + (c - luma) * (limit / max(chroma, 1e-5f)) : c;
}

// the ground under a camera relative point, camera relative: the top-down height map where it reaches, never far above or
// below the ground at the camera (roofs must not lift the dust layer)
float GroundAt(float3 relative)
{
	float foot = TESR_SandstormField.z;
	[branch] if (TESR_SandstormCover.x < 0.5f) return foot;
	float4 ortho = mul(float4(relative, 1.0f), TESR_ShadowCameraToLightTransformOrtho);
	ortho.xyz /= ortho.w;
	if (abs(ortho.x) > 1.0f || abs(ortho.y) > 1.0f) return foot;
	float top = tex2Dlod(TESR_OrthoMapBuffer, float4(ortho.x * 0.5f + 0.5f, ortho.y * -0.5f + 0.5f, 0.0f, 0.0f)).r;
	return clamp(relative.z - (top - ortho.z) * TESR_SandstormField.w, foot - 600.0f, foot + 250.0f);
}

// the exact integral of exp(-height / H) over a stretch of the ray whose height above the ground goes from h0 to h1
float ExpColumn(float h0, float h1, float H, float span)
{
	float a = max(h0, 0.0f) / H, b = max(h1, 0.0f) / H;
	float x = b - a;
	float first = exp(-a);
	return span * (abs(x) > 0.002f ? (first - exp(-b)) / x : first);
}

// dust along a stretch of ray: the column plus the thicker layer hugging the ground, in units of the base density
float DustAlong(float h0, float h1, float H, float span)
{
	return ExpColumn(h0, h1, H, span) + TESR_SandstormLayers.y * ExpColumn(h0, h1, H * GroundReach / (H + GroundReach), span);
}

float MeanTop()
{
	return TESR_SandstormData.w * 0.38f;	// the field's average dust top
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
	float roll = TESR_SandstormWind.w * 0.01f * TESR_SandstormDrift.w;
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
			float3 albedo = TESR_SandstormColor.rgb * lerp(TESR_SandstormColor.rgb, 1.0f, saturate(share * 1.4f)) * lerp(0.8f, 1.0f, lit);	// dense foot: warmer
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
	float steps = TESR_SandstormLayers.z;
	float2 wind = TESR_SandstormWind.xy;

	float3 dir = normalize(toWorld(uv));
	float3 camera = TESR_CameraPosition.xyz;
	float distance = ViewDistance(uv, visibility);
	SandLight L = GetSandLight(dir);

	float jitter = frac(tex2Dlod(TESR_BlueNoiseSampler, float4(vpos / 256.0f, 0.0f, 0.0f)).r + TESR_SandstormHalf.z * 0.61803398875f);
	float marchEnd = min(distance, visibility * 4.0f);
	float transmittance = 1.0f;
	float3 scattered = 0.0f;
	float previous = 0.0f;
	[loop] for (int i = 0; i < MaxHalfSteps; i++) {
		if (i >= steps || transmittance < 0.01f) break;
		float next = marchEnd * (exp(3.0f * (i + 1) / steps) - 1.0f) / 19.0855f;	// short stretches near, long far
		float t = lerp(previous, next, jitter);
		float3 rel = dir * t;
		float4 field = FieldAt(rel.xy);
		float D = lerp(1.0f, field.r, smoothstep(100.0f, 350.0f, t));	// the camera is never inside a solid plume
		float H = max(field.g, 100.0f);
		float ground = GroundAt(rel);
		float local = density * D * DustAlong(dir.z * previous - ground, dir.z * next - ground, H, next - previous);
		[branch] if (t < 500.0f) local *= lerp(lerp(0.35f, 1.0f, InTheWindCoarse(rel, wind)), 1.0f, smoothstep(350.0f, 500.0f, t));
		local *= FrontShare(dir, t);
		float absorbed = 1.0f - exp(-local);

		float above = exp(-max(rel.z - ground, 0.0f) / H);	// share of this column's dust above the point
		float shadow = 1.0f;
		[branch] if (t < 1500.0f) shadow = SunVisibility(rel);
		float openness = exp(-0.35f * density * D * H * above);
		scattered += transmittance * absorbed * InScatter(L, SunTau(field.b, above, L.sunDir), shadow, openness);
		transmittance *= 1.0f - absorbed;
		previous = next;
	}

	// beyond the taps: the plain height fog. While the front is seen from outside, its wall instead.
	float wallShare = WallShare();
	float foot = TESR_SandstormField.z;
	float rest = density * DustAlong(dir.z * marchEnd - foot, dir.z * distance - foot, MeanTop(), FrontLength(dir, marchEnd, distance));
	float tail = (1.0f - exp(-rest)) * (1.0f - wallShare);
	float endAbove = exp(-max(dir.z * marchEnd - foot, 0.0f) / MeanTop());
	scattered += transmittance * tail * InScatter(L, SunTau(0.7f, endAbove, L.sunDir), 1.0f, exp(-0.35f * density * MeanTop() * endAbove));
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
	[loop] for (int k = 0; k < 8; k++)
		reached *= OpenAbove(relative + float3(-wind * (50.0f + k * (50.0f + k * 10.0f)), (50.0f + k * (50.0f + k * 10.0f)) * 0.2f));	// LeeReach
	return reached;
}

// Sand creeping over open flat ground along the wind: thin wisps cut from the sand photo's own height, in the gust bands
// only, lit like the ground. xyz: its colour (linear), w: how much of the ground it covers.
float4 CreepingSand(float3 relative, float distance, float2 uv, SandLight L)
{
	float strength = TESR_SandstormLayers.x * TESR_SandstormData.x * TESR_SandstormFront.w;
	[branch] if (strength <= 0.0f || distance < 60.0f || distance > 1500.0f) return 0.0f;
	// flat ground at the dust layer's foot only: not roofs, not the weapon in hand, not water
	float flatness = smoothstep(0.75f, 0.85f, normalize(GetWorldNormalLod(uv)).z);
	flatness *= saturate(2.0f - abs(relative.z - GroundAt(relative)) / 40.0f);
	flatness *= step(TESR_WaterSettings.x + 5.0f, TESR_CameraPosition.z + relative.z);
	[branch] if (flatness <= 0.0f) return 0.0f;
	flatness *= OpenAbove(relative + float3(0.0f, 0.0f, 25.0f));
	[branch] if (flatness <= 0.0f) return 0.0f;

	float2 wind = TESR_SandstormWind.xy;
	float2 at = (TESR_CameraPosition.xy + relative.xy) / 140.0f - TESR_SandstormGust.yz;
	float lod = clamp(log2(distance / 230.0f), 0.0f, 6.0f);
	// four taps back along the wind with falling weights: the grain pattern is smeared into wisps
	float height = 0.0f;
	[unroll] for (int i = 0; i < 4; i++)
		height += tex2Dlod(TESR_SandGroundSampler, float4(at - wind * (i * 0.12f), 0.0f, lod)).a * (1.0f - 0.25f * i);
	height /= 2.5f;
	float wisp = smoothstep(0.52f, 0.68f, height) * (0.25f + 0.75f * FieldAt(relative.xy).a);
	float amount = saturate(wisp * strength * 0.35f) * flatness * saturate((1500.0f - distance) / 600.0f);
	[branch] if (amount <= 0.002f) return 0.0f;
	amount *= SheltersFrom(relative + float3(0.0f, 0.0f, 25.0f), wind);

	float3 albedo = pows(tex2Dlod(TESR_SandGroundSampler, float4(at, 0.0f, 6.0f)).rgb, 2.2f);
	float3 light = L.sun * saturate(L.sunDir.z) * SunVisibility(relative) * SunThrough(L.sunDir) + L.ambient;
	return float4(albedo * light, amount);
}

float4 CompositePS(VSOUT IN, float2 vpos : VPOS) : COLOR0
{
	float2 uv = IN.UVCoord;
	float4 color = linearize(tex2Dlod(TESR_RenderedBuffer, float4(uv, 0.0f, 0.0f)));

	float intensity = TESR_SandstormData.x;
	float density = TESR_SandstormData.y * intensity * TESR_SandstormFront.w;
	float visibility = TESR_SandstormData.z;
	float3 dir = normalize(toWorld(uv));
	float distance = ViewDistance(uv, visibility);
	bool skyBehind = readDepthLod(uv) / farZ >= 0.9961f;
	SandLight L = GetSandLight(dir);

	// dev builds only (the DLL passes 0 otherwise): 1 how much shows through the dust, 2 the field's density on the ground,
	// 3 the sunlight reaching the ground through the dust, 4 the piled sand's cover (drawn by SnowAccumulation: left as it is).
	// Bottom strip = 0..1 ramp.
	[branch] if (TESR_SandstormLights.w > 0.5f) {
		float mode = TESR_SandstormLights.w;
		if (mode > 3.5f) return delinearize(color);
		float v = UpsampleDust(vpos, distance, visibility).a;
		[branch] if (mode > 1.5f) {
			float4 field = FieldAt(RelativeAt(uv).xy);
			v = skyBehind ? 0.0f : mode < 2.5f ? field.r / FieldK : exp(-SunTau(field.b, 1.0f, L.sunDir));
		}
		if (uv.y > 0.97f) v = floor(uv.x * 11.0f) * 0.1f;
		return float4(v, v, v, 1.0f);
	}

	// under the dust in the air: the sand moving on the ground
	[branch] if (!skyBehind && distance < 1500.0f) {
		float4 creep = CreepingSand(RelativeAt(uv), distance, uv, L);
		color.rgb = lerp(color.rgb, creep.rgb, creep.a);
	}

	float4 dust = UpsampleDust(vpos, distance, visibility);
	dust.rgb = Guard(dust.rgb);
	float3 result = color.rgb * dust.a + dust.rgb;
	float3 dustLight = Guard(InScatter(L, SunTau(0.7f, 0.7f, L.sunDir), 1.0f, 0.6f));

	// the dust blowing past: soft thicker and thinner patches within a few metres, moving with the wind (two depths, so they
	// slide over each other)
	float near = density * min(distance, 250.0f);
	[branch] if (near > 0.0f) {
		float n = SandNoise(dir * (min(distance, 90.0f) / NearTile) + TESR_SandstormNear.xyz).r
			+ SandNoise(dir * (min(distance, 220.0f) / NearTile) + TESR_SandstormNear.xyz + 0.43f).r - 1.0f;
		float3 nearLight = lerp(dustLight, dust.rgb / max(1.0f - dust.a, 1e-3f), 0.5f);
		result = nearLight + (result - nearLight) * exp(-near * clamp(n * 0.9f, -0.3f, 0.3f));
	}

	// the sun shrinks to a small dim disc where the storm hides the sky around it
	[branch] if (skyBehind && TESR_SandstormTone.w > 0.0f) {
		float toSun = dot(dir, L.sunDir);
		float disk = smoothstep(0.99988f, 0.99995f, toSun);
		float halo = pow(saturate(toSun), 800.0f) * 0.2f;
		float shown = saturate((1.0f - dust.a) * 1.2f) * intensity * TESR_SandstormFront.w * (1.0f - WallShare()) * smoothstep(0.1f, 0.6f, TESR_SunAmount.x);
		float3 face = linearize(TESR_SunColor.rgb) * TESR_SandstormColor.rgb * SunThrough(L.sunDir) * 1.4f + dust.rgb * 0.5f;
		result = lerp(result, face, disk * shown * TESR_SandstormTone.w);
		result += face * halo * shown * TESR_SandstormTone.w * (1.0f - disk);
	}

	[branch] if (TESR_SandstormEmissive.x > 0.0f) {
		// glowing effects drawn without depth show through, against the lit dust; the sky is never see-through
		float lumaNeeded = max(dot(TESR_SandstormColor.rgb * (L.ambient + L.sun), ToLuma), 1e-4f) * TESR_SandstormEmissive.x;
		float emissive = skyBehind ? 0.0f : saturate((dot(color.rgb, ToLuma) - lumaNeeded) / lumaNeeded);
		float thick = density * exp(-120.0f / MeanTop());
		// only what is near glows through: past EmissiveDistance the see-through itself drowns in the dust
		emissive *= exp(-thick * max(distance - TESR_SandstormEmissive.y, 0.0f));
		// the dust just in front, lit half like the dust around it (lamps included), so a see-through glow or smoke does not turn
		// into a dark cut-out at night
		float nearT = exp(-thick * min(distance, TESR_SandstormEmissive.y));
		float3 nearLight = lerp(dustLight, dust.rgb / max(1.0f - dust.a, 1e-3f), 0.5f);
		result = lerp(result, color.rgb * nearT + nearLight * (1.0f - nearT), emissive);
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

technique SandstormField
{
	pass
	{
		VertexShader = compile vs_3_0 FieldVS();
		PixelShader = compile ps_3_0 FieldPS();
	}
}
