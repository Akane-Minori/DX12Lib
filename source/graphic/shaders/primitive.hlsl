
struct VSInput
{
	float2 pos : POSITION;
	float4 color : COLOR;
};
struct PSInput
{
	float4 pos : SV_POSITION;
	float4 color : COLOR;
};

// 2D描画のZ値( SetDrawZ )。1 回の描画( バッチ )では、同じ値
cbuffer DrawZConstants : register(b1)
{
	float g_DrawZ;
};

PSInput VSMain(VSInput input)
{
	PSInput output;
	output.pos = float4(input.pos, g_DrawZ, 1.0f);
	output.color = input.color;
	return output;
}

// アルファテスト：モードが 0 ならテストしない。そうでなければ、α( 0〜255 に丸める )を基準値と比べて、通らなければ捨てる
// モード：1 NEVER、2 LESS、3 EQUAL、4 LESSEQUAL、5 GREATER、6 NOTEQUAL、7 GREATEREQUAL、8 ALWAYS( DX_CMP_* と同じ )
cbuffer AlphaTestConstants : register(b0)
{
	uint g_AlphaTestMode;
	uint g_AlphaTestRef;
};

void AlphaTest(float a)
{
	if (g_AlphaTestMode == 0) return;
	const int v = (int)(saturate(a) * 255.0f + 0.5f);
	const int r = (int)g_AlphaTestRef;
	bool passed = true;
	if (g_AlphaTestMode == 1) passed = false;
	else if (g_AlphaTestMode == 2) passed = v < r;
	else if (g_AlphaTestMode == 3) passed = v == r;
	else if (g_AlphaTestMode == 4) passed = v <= r;
	else if (g_AlphaTestMode == 5) passed = v > r;
	else if (g_AlphaTestMode == 6) passed = v != r;
	else if (g_AlphaTestMode == 7) passed = v >= r;
	if (!passed) discard;
}

float4 PSMain(PSInput input) : SV_TARGET
{
	AlphaTest(input.color.a);
	return input.color;
}


