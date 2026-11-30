// LUT color grading for NVR Unofficial Jyggs Vibecoded Slop.
// Two 3-D lookup textures (volume DDS, R = width, G = height, B = depth), crossfaded by Mix, then mixed with the
// original color by Strength. Values above 1 keep their excess, so a neutral LUT leaves the picture unchanged.

float4 TESR_LutData; // x = Strength, y = Mix (0 = A, 1 = B), z = size of B, w = size of A
float4 TESR_LutBlend; // x = day weight (exterior), y = interior, z = HDRCompat, w = night/interior slots in use (p84 style)
float4 TESR_LutSizes; // x = size of the night LUT, y = size of the interior LUT

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler3D TESR_LutA : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; ADDRESSW = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; SRGBTEXTURE = FALSE; };
sampler3D TESR_LutB : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; ADDRESSW = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; SRGBTEXTURE = FALSE; };
sampler3D TESR_LutN : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; ADDRESSW = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; SRGBTEXTURE = FALSE; };
sampler3D TESR_LutI : register(s4) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; ADDRESSW = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; SRGBTEXTURE = FALSE; };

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
	return (OUT);
}

// Texel centers: 0 maps to the middle of the first texel, 1 to the middle of the last one.
float3 LutCoord(float3 color, float size)
{
	return color * ((size - 1.0) / size) + 0.5 / size;
}

float4 Grade(VSOUT IN) : COLOR0
{
	float4 color = tex2D(TESR_RenderedBuffer, IN.UVCoord);
	// HDRCompat (p84 key): bright input is scaled down by its largest channel before the lookup and scaled back after. Off: scale = 1.
	float scale = lerp(1.0, max(max(color.r, max(color.g, color.b)), 1.0), TESR_LutBlend.z);
	float3 src = color.rgb / scale;
	float3 c = saturate(src);
	float3 a = tex3D(TESR_LutA, LutCoord(c, TESR_LutData.w)).rgb;
	float3 b = tex3D(TESR_LutB, LutCoord(c, TESR_LutData.z)).rgb;
	float3 day = lerp(a, b, TESR_LutData.y);
	float3 look = day;
	if (TESR_LutBlend.w > 0.5)
	{
		float3 night = tex3Dlod(TESR_LutN, float4(LutCoord(c, TESR_LutSizes.x), 0)).rgb;
		float3 interior = tex3Dlod(TESR_LutI, float4(LutCoord(c, TESR_LutSizes.y), 0)).rgb;
		look = lerp(lerp(night, day, TESR_LutBlend.x), interior, TESR_LutBlend.y);
	}
	float3 graded = (look + (src - c)) * scale;
	color.rgb = lerp(color.rgb, graded, clamp(TESR_LutData.x, 0.0, 2.0));
	return color;
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Grade();
	}
}
