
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

// SetTransformTo2D の行列。座標は NDC で届くので、設定があるときは画面の座標に戻して掛ける
cbuffer Transform2DConstants : register(b2)
{
	row_major float4x4 g_Matrix2D;
	float2 g_ScreenSize;
	uint g_Use2DMatrix;
};

PSInput VSMain(VSInput input)
{
	PSInput output;
	output.pos = float4(input.pos, g_DrawZ, 1.0f);
	if (g_Use2DMatrix != 0)
	{
		const float2 screenPos = float2((input.pos.x + 1.0f) * 0.5f * g_ScreenSize.x, (1.0f - input.pos.y) * 0.5f * g_ScreenSize.y);
		const float4 q = mul(float4(screenPos, g_DrawZ, 1.0f), g_Matrix2D);
		output.pos = float4((q.x / g_ScreenSize.x) * 2.0f - q.w, q.w - (q.y / g_ScreenSize.y) * 2.0f, q.z, q.w);
	}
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

// 描画の種類( rt。本家の RENDER_BLEND_TYPE と同じ )：0 通常、1 乗算、2 反転、3 4 倍、4〜6 は 1〜3 の乗算済みα版。
// rt は、呼び出す側の定数なので、使わない分岐は、コンパイルのときに消える
float4 PrimitiveMain(PSInput input, uint rt)
{
	float4 c = input.color;
	if (rt == 2 || rt == 5) c.rgb = 1.0f - c.rgb;
	if (rt == 3 || rt == 6) c.rgb *= 4.0f;
	if (rt == 1) c = lerp(float4(1.0f, 1.0f, 1.0f, 1.0f), c, c.a);
	AlphaTest(c.a);
	if (rt >= 4) c.rgb *= input.color.a;
	return c;
}

float4 PSMain(PSInput input) : SV_TARGET { return PrimitiveMain(input, 0); }
float4 PSMain_1(PSInput input) : SV_TARGET { return PrimitiveMain(input, 1); }
float4 PSMain_2(PSInput input) : SV_TARGET { return PrimitiveMain(input, 2); }
float4 PSMain_3(PSInput input) : SV_TARGET { return PrimitiveMain(input, 3); }
float4 PSMain_4(PSInput input) : SV_TARGET { return PrimitiveMain(input, 4); }
float4 PSMain_5(PSInput input) : SV_TARGET { return PrimitiveMain(input, 5); }
float4 PSMain_6(PSInput input) : SV_TARGET { return PrimitiveMain(input, 6); }





