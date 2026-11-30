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
    return linearize(color.rgb) * color.w * light.w * light.w * swept * through;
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

	float3 drift = float3(wind * speed * time, -speed * 0.05f * time);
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
	float haze = 1.0f - exp(-max(distance - marchEnd, 0.0f) * density * lerp(endHeight, 1.0f, 0.5f));
	scattered += transmittance * haze * dustLight;
	transmittance *= 1.0f - haze;
	float3 dustScattered = scattered;

	float3 streaks = 0.0f;
	float2 across = float2(-wind.y, wind.x);
	[branch] if (TESR_SandstormShape.z > 0.0f)
	[unroll] for (int s = 0; s < 3 && start <= 0.0f; s++) {
		float t = 50.0f + 120.0f * s + 30.0f * jitter;
		if (t < distance) {
			float3 p = camera + dir * t - float3(wind * speed * time * (2.5f + s), 0.0f);
			float3 q = float3(dot(p.xy, wind) / 240.0f, dot(p.xy, across) / 8.0f, p.z / 6.0f);
			float sheltered;
			[branch] if (TESR_SandstormQuality.w > 0.5f) sheltered = InTheWind(dir * t, wind);
			else sheltered = InTheWindCoarse(dir * t, wind);
			float visible = saturate((distance - t) / 60.0f) * sheltered;
			float grain = smoothstep(0.74f, 0.96f, valueNoise(q + s * 31.7f)) * (1.0f - s * 0.25f) * visible;
			[branch] if (grain > 0.0f) streaks += grain * (dustAmbient + dustSun * SunVisibility(dir * t));
		}
	}
	scattered += streaks * TESR_SandstormShape.z * intensity * 0.25f;

	[branch] if (TESR_SandstormLights.x > 0.0f && start <= 0.0f) {
		float3 glow = 0.0f;
		[loop] for (int l = 0; l < 12; l++) {
			glow += PointGlow(TESR_ShadowLightPosition[l], TESR_LightColor[l], camera, dir, distance, density);
			glow += PointGlow(TESR_LightPosition[l], TESR_LightColor[12 + l], camera, dir, distance, density);
		}
		scattered += glow * density * TESR_SandstormColor.rgb * TESR_SandstormLights.x * 0.01f;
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

technique Sandstorm
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 SandstormPS();
	}
}
