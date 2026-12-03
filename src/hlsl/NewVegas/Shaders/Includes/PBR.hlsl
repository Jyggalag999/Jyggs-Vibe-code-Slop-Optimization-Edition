// PBR calculations.
#if defined(__INTELLISENSE__)
    #include "Helpers.hlsl"
#endif

// Geometric specular AA
// http://www.jp.square-enix.com/tech/library/pdf/ImprovedGeometricSpecularAA.pdf
// https://www.jcgt.org/published/0010/02/02/paper.pdf
float SpecularAA(float3 normal, float roughness, float sigma, float kappa) {
    float SIGMA2 = 0.15915494;
    float KAPPA = 0.18;
    float3 dndu = ddx(normal);
    float3 dndv = ddy(normal);
    float variance = SIGMA2 * (dot(dndu, dndu) + dot(dndv, dndv));
    float kernel_roughness = min(KAPPA, variance);
    return sqrt(saturate(roughness * roughness + kernel_roughness));
}

// Fresnel
// Schlick approximation
float3 Fresnel(float3 f0, float3 f90, float cosine) {
    return f0 + (f90 - f0) * pow(1 - cosine, 5.f);
}

// Grazing reflectance: full (1) only for shiny surfaces and metals, low for dull ones (F0 0.08 or more -> 1, the 0.02 floor -> 0.25),
// so matte rock, wood and sand don't light up toward the sun at low angles.
float3 FresnelF90(float3 f0) {
    return saturate(f0 * 12.5);
}

// Diffuse
// Lambert
// Takes F0 (not the view-dependent Fresnel): the diffuse share must not change with the camera angle.
float3 LambertianDiffuse(float3 albedo, float3 fresnel) {
    return (1 - fresnel) * albedo / PI;
}

float3 DisneyDiffuse(float3 albedo, float roughness, float NdotV, float NdotL, float LdotH) {
    const float linearRoughness = roughness * roughness;
    
    const float energyBias = lerp (0, 0.5 , linearRoughness);
    const float energyFactor = lerp (1.0, 1.0 / 1.51, linearRoughness);
    const float fd90 = energyBias + 2.0 * LdotH * LdotH * linearRoughness;
    const float3 f0 = float(1.0).xxx;
    const float lightScatter = Fresnel(f0, fd90, NdotL).r;
    const float viewScatter = Fresnel(f0, fd90, NdotV).r;

    return (albedo / PI) * lightScatter * viewScatter * energyFactor;
}

// Specular
// D (normal distribution function)
float GGX(float NdotH, float roughness) {
    float alpha = roughness * roughness;
    float a2 = pow(roughness, 4);
    float d = max((NdotH * a2 - NdotH) * NdotH + 1, 1e-5);
    return a2 / (PI * d * d);
}

// G1
float ShlickBeckmann(float NdotX, float roughness) {
    float k = pow(roughness + 1, 2) / 8.0;
    return NdotX/max(NdotX * (1 - k) + k, 0.00000001);
}

// Smith
float GeometryShadowing(float roughness, float NdotV, float NdotL) {
    return ShlickBeckmann(NdotV, roughness) * ShlickBeckmann(NdotL, roughness);
}

// F
float3 FresnelShlick(float3 reflectance, float3 halfway, float3 eyeDir) {
    return reflectance + (1 - reflectance) * pow(1 - shades(halfway, eyeDir), 5.0);
}

// BRDF
float3 BRDF(float roughness, float3 fresnel, float NdotV, float NdotL, float NdotH){
    float3 num = GGX(NdotH, roughness) * GeometryShadowing(roughness, NdotV, NdotL) * fresnel;
    float denom = 4.0 * NdotV * NdotL;
    return num/denom;
}

float3 PBRDiffuse(float metallicness, float roughness, float f0, float3 albedo, float3 normal, float3 eyeDir, float3 lightDir, float3 lightColor) {
    const float3 reflectance = lerp(f0.xxx, albedo, metallicness);
    
    normal = safeNormalize(normal);
    eyeDir = safeNormalize(eyeDir);
    lightDir = safeNormalize(lightDir);
    
    const float3 halfway = safeNormalize(eyeDir + lightDir);
    const float NdotL = shades(normal, lightDir);
    const float LdotH = shades(lightDir, halfway);
    
    const float3 fresnel = Fresnel(reflectance, FresnelF90(reflectance), LdotH);
    
    const float3 diffuse = (1 - metallicness) * LambertianDiffuse(albedo, reflectance);
    
    return diffuse * NdotL * lightColor * PI;
}

float3 PBRSpecular(float metallicness, float roughness, float f0, float3 albedo, float3 normal, float3 eyeDir, float3 lightDir, float3 lightColor) {
    const float3 reflectance = lerp(f0.xxx, albedo, metallicness);
    
    normal = safeNormalize(normal);
    eyeDir = safeNormalize(eyeDir);
    lightDir = safeNormalize(lightDir);
    
    const float3 halfway = safeNormalize(eyeDir + lightDir);
    const float NdotL = max(shades(normal, lightDir), 0.00001);
    const float NdotV = max(shades(normal, eyeDir), 0.00001);
    const float NdotH = shades(normal, halfway);
    const float LdotH = shades(lightDir, halfway);

    const float3 fresnel = Fresnel(reflectance, FresnelF90(reflectance), LdotH);
    
    const float3 spec = BRDF(roughness, fresnel, NdotV, NdotL, NdotH);

    return spec * NdotL * lightColor * PI;
}

float3 PBR(float metallicness, float roughness, float f0, float3 albedo, float3 normal, float3 eyeDir, float3 lightDir, float3 lightColor) {
    const float3 reflectance = lerp(f0.xxx, albedo, metallicness);
    
    normal = safeNormalize(normal);
    eyeDir = safeNormalize(eyeDir);
    lightDir = safeNormalize(lightDir);
    
    const float3 halfway = safeNormalize(eyeDir + lightDir);
    const float NdotL = max(shades(normal, lightDir), 0.00001);
    const float NdotV = max(shades(normal, eyeDir), 0.00001);
    const float NdotH = shades(normal, halfway);
    const float LdotH = shades(lightDir, halfway);

    const float3 fresnel = Fresnel(reflectance, FresnelF90(reflectance), LdotH);
    
    const float3 diffuse = (1 - metallicness) * LambertianDiffuse(albedo, reflectance);
    
    const float3 spec = BRDF(roughness, fresnel, NdotV, NdotL, NdotH);

    return (diffuse + spec) * NdotL * lightColor * PI;
}

#define SUN_RADIUS 0.00918043

float3 PBRSunSpecular(float metallicness, float roughness, float f0, float3 albedo, float3 normal, float3 eyeDir, float3 lightDir, float3 lightColor) {
    const float3 reflectance = lerp(f0.xxx, albedo, metallicness);
    
    normal = safeNormalize(normal);
    eyeDir = safeNormalize(eyeDir);
    lightDir = safeNormalize(lightDir);
    
    const float3 reflectDir = reflect(lightDir, normal);

    const float radius = sin(SUN_RADIUS);
    const float dist = cos(SUN_RADIUS);
    
    const float3 LdotR = dot(lightDir, reflectDir);
    const float3 closestPoint = reflectDir - LdotR * lightDir;
    const float3 sunDir = LdotR < dist ? safeNormalize(dist * lightDir + safeNormalize(closestPoint) * radius) : reflectDir;
    
    const float3 halfway = safeNormalize(eyeDir + sunDir);
    const float NdotS = max(shades(normal, sunDir), 0.00001);
    const float NdotV = max(shades(normal, eyeDir), 0.00001);
    const float NdotH = shades(normal, halfway);
    const float NdotL = shades(normal, lightDir);
    const float LdotH = shades(lightDir, halfway);

    const float3 fresnel = Fresnel(reflectance, FresnelF90(reflectance), LdotH);
    
    const float3 spec = BRDF(roughness, fresnel, NdotV, NdotS, NdotH);

    return spec * NdotS * lightColor * PI;
}

float3 PBRSun(float metallicness, float roughness, float f0, float3 albedo, float3 normal, float3 eyeDir, float3 lightDir, float3 lightColor) {
    const float3 reflectance = lerp(f0.xxx, albedo, metallicness);
    
    normal = safeNormalize(normal);
    eyeDir = safeNormalize(eyeDir);
    lightDir = safeNormalize(lightDir);
    
    const float3 reflectDir = reflect(lightDir, normal);

    const float radius = sin(SUN_RADIUS);
    const float dist = cos(SUN_RADIUS);
    
    const float3 LdotR = dot(lightDir, reflectDir);
    const float3 closestPoint = reflectDir - LdotR * lightDir;
    const float3 sunDir = LdotR < dist ? safeNormalize(dist * lightDir + safeNormalize(closestPoint) * radius) : reflectDir;
    
    const float3 halfway = safeNormalize(eyeDir + sunDir);
    const float NdotS = max(shades(normal, sunDir), 0.00001);
    const float NdotV = max(shades(normal, eyeDir), 0.00001);
    const float NdotH = shades(normal, halfway);
    const float NdotL = shades(normal, lightDir);
    const float LdotH = shades(lightDir, halfway);

    const float3 fresnel = Fresnel(reflectance, FresnelF90(reflectance), LdotH);
    
    const float3 diffuse = (1 - metallicness) * LambertianDiffuse(albedo, reflectance);
    
    const float3 spec = BRDF(roughness, fresnel, NdotV, NdotS, NdotH);

    return (diffuse * NdotL + spec * NdotS) * lightColor * PI;
}

// Overloads without an explicit dielectric F0 (terrain, parallax, water): the fixed 0.04.
float3 PBRDiffuse(float metallicness, float roughness, float3 albedo, float3 normal, float3 eyeDir, float3 lightDir, float3 lightColor) {
    return PBRDiffuse(metallicness, roughness, 0.04, albedo, normal, eyeDir, lightDir, lightColor);
}
float3 PBRSpecular(float metallicness, float roughness, float3 albedo, float3 normal, float3 eyeDir, float3 lightDir, float3 lightColor) {
    return PBRSpecular(metallicness, roughness, 0.04, albedo, normal, eyeDir, lightDir, lightColor);
}
float3 PBR(float metallicness, float roughness, float3 albedo, float3 normal, float3 eyeDir, float3 lightDir, float3 lightColor) {
    return PBR(metallicness, roughness, 0.04, albedo, normal, eyeDir, lightDir, lightColor);
}
float3 PBRSunSpecular(float metallicness, float roughness, float3 albedo, float3 normal, float3 eyeDir, float3 lightDir, float3 lightColor) {
    return PBRSunSpecular(metallicness, roughness, 0.04, albedo, normal, eyeDir, lightDir, lightColor);
}
float3 PBRSun(float metallicness, float roughness, float3 albedo, float3 normal, float3 eyeDir, float3 lightDir, float3 lightColor) {
    return PBRSun(metallicness, roughness, 0.04, albedo, normal, eyeDir, lightDir, lightColor);
}
