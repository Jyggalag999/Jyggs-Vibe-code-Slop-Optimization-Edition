// Icy water: the frozen look water takes on after hours of snow. Looks only (swimming and wading are the game's).
// Included by the water surface shaders after Water.hlsl. They declare TESR_WaterIce, TESR_SunAmbient,
// TESR_CameraPosition and TESR_samplerWater; the water normal map doubles as the noise for patches, cracks and grain.
//   TESR_WaterIce: x freeze level 0..1 (0 = no ice), y strength, z snow dusting

struct IceSurface {
    float amount;   // how much of this pixel is ice
    float crack;    // 1 on a fracture line
    float grain;    // -1..1 fine frost grain
    float dust;     // how much loose snow lies on it
};

float2 iceNoise(float2 world, float2 dx, float2 dy, float size) {
    return expand(tex2Dgrad(TESR_samplerWater, world / size, dx / size, dy / size)).xy;
}

// world: world position of the surface; dx, dy: its screen derivatives (taken outside any branch);
// depth01: 0 at the shore, 1 in deep water (shallow water freezes first)
IceSurface getIceSurface(float2 world, float2 dx, float2 dy, float depth01, float distance) {
    IceSurface ice;
    float2 patchy = iceNoise(world, dx, dy, 4096);
    float2 crackNoise = iceNoise(world + patchy * 60, dx, dy, 900);
    float2 grain = iceNoise(world, dx, dy, 170);
    float nearFade = 1 - smoothstep(1500, 4000, distance);  // fine detail averages away far off

    float order = saturate(0.5 + patchy.x * 1.4 + crackNoise.y * 0.3) * 0.6 + depth01 * 0.4;  // low = freezes first
    ice.amount = smoothstep(0, 1, saturate(TESR_WaterIce.x * 1.8 - order * 0.8)) * TESR_WaterIce.y;
    ice.crack = (1 - smoothstep(0.0, 0.05, abs(crackNoise.x))) * nearFade;
    ice.grain = (grain.x + grain.y) * 0.5 * nearFade;
    ice.dust = saturate((TESR_WaterIce.x - 0.7) / 0.3) * TESR_WaterIce.z * smoothstep(-0.1, 0.3, patchy.y + crackNoise.y * 0.25 + ice.grain * 0.3);
    return ice;
}

// frozen water lies flat and still
float3 getIceNormal(float3 surfaceNormal, IceSurface ice) {
    return normalize(lerp(surfaceNormal, float3(0, 0, 1), ice.amount));
}

// rough ice: a smeared reflection in place of the mirror (tex2Dlod: usable inside a branch)
float3 getIceReflection(sampler2D reflectionMap, float4 reflectionPos, IceSurface ice) {
    float2 uv = reflectionPos.xy / reflectionPos.w + ice.grain * 0.012;
    float3 sum = 0;
    for (int i = 0; i < 8; i++) {
        float angle = i * 0.785398 + ice.grain * 3;
        float radius = (i % 2) ? 0.028 : 0.013;
        sum += tex2Dlod(reflectionMap, float4(uv + float2(cos(angle), sin(angle)) * radius, 0, 0)).rgb;
    }
    return linearize(sum / 8);
}

float3 getIceLight(float3 sunColor, float dayFactor) {
    return linearize(TESR_SunAmbient.rgb) + sunColor * 0.5 * dayFactor + 0.01;
}

// color: the unfrozen water (linear); below: what shows through it (linear); reflection: already blurred (linear)
float3 getIceColor(IceSurface ice, float3 color, float3 below, float3 reflection, float3 eyeDirection, float3 sunDirection, float3 sunColor, float dayFactor, float depth01) {
    float3 light = getIceLight(sunColor, dayFactor);
    float3 albedo = float3(0.48, 0.60, 0.73) * lerp(1.1, 0.82, depth01) * (1 + ice.grain * 0.22);
    albedo = lerp(albedo, float3(0.82, 0.87, 0.92), ice.crack * 0.55);
    float3 result = albedo * light;
    result = lerp(result, below, 0.3 * (1 - saturate(depth01 * 3)));    // thin ice at the shore is still a little clear

    float3 normal = normalize(float3(ice.grain * 0.08, ice.grain * 0.05, 1));
    float fresnel = 0.04 + 0.96 * pow(1 - shades(eyeDirection, normal), 5);
    result = lerp(result, reflection, saturate(0.05 + fresnel * 0.55));
    result += sunColor * dayFactor * 0.2 * pow(shades(normal, normalize(eyeDirection + sunDirection)), 60);  // broad dull glint

    float3 snow = float3(0.84, 0.87, 0.91) * (1 + ice.grain * 0.1) * light;
    result = lerp(result, snow, ice.dust);
    return lerp(color, result, ice.amount);
}
