#pragma once

class SkinShaders : public ShaderCollection
{
public:
	SkinShaders() : ShaderCollection("Skin") {};

	// The game's skin pixel shaders, all built from SkinTemplate.hlsl (compiled ps_2_a to pair with the game's vs_2_0).
	// No vertex shader is replaced.
	std::map<std::string_view, ShaderTemplate> Templates() {
		return std::map<std::string_view, ShaderTemplate>{
			{ "SKIN2000.pso", ShaderTemplate{ "SkinTemplate", {{"FULL", ""}, {"SUN", ""}} } },
			{ "SKIN2001.pso", ShaderTemplate{ "SkinTemplate", {{"FULL", ""}, {"SUN", ""}, {"SHADOW", ""}} } },
			{ "SKIN2002.pso", ShaderTemplate{ "SkinTemplate", {{"FULL", ""}, {"SUN", ""}, {"POINTS", "1"}} } },
			{ "SKIN2003.pso", ShaderTemplate{ "SkinTemplate", {{"FULL", ""}, {"SUN", ""}, {"POINTS", "1"}, {"SHADOW", ""}} } },
			{ "SKIN2004.pso", ShaderTemplate{ "SkinTemplate", {{"LIGHTONLY", ""}, {"SUN", ""}, {"POINTS", "1"}} } },
			{ "SKIN2005.pso", ShaderTemplate{ "SkinTemplate", {{"LIGHTONLY", ""}, {"SUN", ""}, {"POINTS", "1"}, {"SHADOW", ""}} } },
			{ "SKIN2006.pso", ShaderTemplate{ "SkinTemplate", {{"LIGHTONLY", ""}, {"SUN", ""}, {"POINTS", "2"}} } },
			{ "SKIN2007.pso", ShaderTemplate{ "SkinTemplate", {{"LIGHTONLY", ""}, {"SUN", ""}, {"POINTS", "2"}, {"SHADOW", ""}} } },
			{ "SKIN2008.pso", ShaderTemplate{ "SkinTemplate", {{"ADDITIVE", ""}, {"POINTS", "2"}} } },
			{ "SKIN2009.pso", ShaderTemplate{ "SkinTemplate", {{"ADDITIVE", ""}, {"POINTS", "3"}} } },
			{ "SKIN2010.pso", ShaderTemplate{ "SkinTemplate", {{"FULL", ""}, {"SUN", ""}, {"POSLIGHTS", ""}, {"POINTS", "4"}} } },
			{ "SKIN2011.pso", ShaderTemplate{ "SkinTemplate", {{"FULL", ""}, {"SUN", ""}, {"POSLIGHTS", ""}, {"POINTS", "3"}} } },
			{ "SKIN2012.pso", ShaderTemplate{ "SkinTemplate", {{"FULL", ""}, {"SUN", ""}, {"POSLIGHTS", ""}, {"POINTS", "1"}, {"SPECFADE", ""}} } },
		};
	};

	struct SkinStruct {
		D3DXVECTOR4		SkinData;
		D3DXVECTOR4		SkinColor;
		D3DXVECTOR4		SkinTransmit;
	};
	SkinStruct Constants;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
};