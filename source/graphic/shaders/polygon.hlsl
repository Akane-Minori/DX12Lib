// 頂点ごとの座標・UV・色を受け取って、三角形を描く( DrawPolygon 系 )。
// ルートシグネチャは、画像描画( image.hlsl )と同じものを使う。
//   b0：ScreenSize、b1：アルファテスト、t0：画像、s0〜s2：点・線形・異方性のサンプラー
cbuffer ScreenConstants : register(b0)
{
	float2 ScreenSize; // 現在の描画先サイズ(px)、NDC変換に使う
};

struct VSInput
{
	float3 pos   : POSITION;   // 画面の座標(px)と、Z 値
	float2 uv    : TEXCOORD0;  // テクスチャ座標( 0〜1 )
	float4 color : COLOR0;     // 頂点の色( 0〜1 )。明るさとαは、CPU 側で掛けてある
	float2 info  : TEXCOORD1;  // x：1 ならテクスチャのαを無視する( TransFlag 偽 )、y：描画モード( 0:NEAREST 1:BILINEAR 2:ANISOTROPIC )
};

struct PSInput
{
	float4 pos   : SV_POSITION;
	float2 uv    : TEXCOORD0;
	float4 color : COLOR0;
	nointerpolation float2 info : TEXCOORD1;
};

PSInput VSMain(VSInput input)
{
	PSInput output;
	output.pos.x = (input.pos.x / ScreenSize.x) * 2.0f - 1.0f;
	output.pos.y = 1.0f - (input.pos.y / ScreenSize.y) * 2.0f;
	output.pos.z = input.pos.z;
	output.pos.w = 1.0f;
	output.uv = input.uv;
	output.color = input.color;
	output.info = input.info;
	return output;
}

Texture2D g_Texture : register(t0);
SamplerState g_SamplerPoint : register(s0);  // DX_DRAWMODE_NEAREST
SamplerState g_SamplerLinear : register(s1); // DX_DRAWMODE_BILINEAR
SamplerState g_SamplerAniso : register(s2);  // DX_DRAWMODE_ANISOTROPIC

// アルファテスト( image.hlsl と同じ )
cbuffer AlphaTestConstants : register(b1)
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
	// 3つとも読んで、描画モードで選ぶ( 分岐の中で Sample を使わないため )
	float4 colorPoint = g_Texture.Sample(g_SamplerPoint, input.uv);
	float4 colorLinear = g_Texture.Sample(g_SamplerLinear, input.uv);
	float4 colorAniso = g_Texture.Sample(g_SamplerAniso, input.uv);
	float4 texColor = input.info.y < 0.5f ? colorPoint : (input.info.y < 1.5f ? colorLinear : colorAniso);

	if (input.info.x > 0.5f) texColor.a = 1.0f; // テクスチャのαを無視する( TransFlag 偽 )

	// テクスチャの色 × 頂点の色( 画像なしのときは、白い 1x1 の画像なので、頂点の色になる )
	float4 result = texColor * input.color;
	AlphaTest(result.a);
	return result;
}
