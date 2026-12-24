// 頂点ごとの座標・UV・色を受け取って、三角形を描く( DrawPolygon 系 )。
// ルートシグネチャは、画像描画( image.hlsl )と同じものを使う。
//   b0：ScreenSize、b1：アルファテスト、t0：画像、s0〜s2：点・線形・異方性のサンプラー
cbuffer ScreenConstants : register(b0)
{
	// 現在の描画先サイズ(px)、NDC変換に使う
	float2 ScreenSize;
};

// SetTransformTo2D の行列( 設定が無ければ単位行列 )。画面の座標に掛ける
cbuffer Transform2DConstants : register(b3)
{
	row_major float4x4 g_Matrix2D;
};

struct VSInput
{
	// 画面の座標(px)と、Z 値
	float3 pos   : POSITION;
	// テクスチャ座標( 0〜1 )
	float2 uv    : TEXCOORD0;
	// 頂点の色( 0〜1 )。明るさとαは、CPU 側で掛けてある
	float4 color : COLOR0;
	// x：1 ならテクスチャのαを無視する( TransFlag 偽 )、y：描画モード( 0:NEAREST 1:BILINEAR 2:ANISOTROPIC )
	float2 info  : TEXCOORD1;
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
	const float4 p = mul(float4(input.pos, 1.0f), g_Matrix2D);
	output.pos.x = (p.x / ScreenSize.x) * 2.0f - p.w;
	output.pos.y = p.w - (p.y / ScreenSize.y) * 2.0f;
	output.pos.z = p.z;
	output.pos.w = p.w;
	output.uv = input.uv;
	output.color = input.color;
	output.info = input.info;
	return output;
}

Texture2D g_Texture : register(t0);
// DX_DRAWMODE_NEAREST
SamplerState g_SamplerPoint : register(s0);
// DX_DRAWMODE_BILINEAR
SamplerState g_SamplerLinear : register(s1);
// DX_DRAWMODE_ANISOTROPIC
SamplerState g_SamplerAniso : register(s2);

// アルファテスト( image.hlsl と同じ )
cbuffer AlphaTestConstants : register(b1)
{
	uint g_AlphaTestMode;
	uint g_AlphaTestRef;
};

// g_AlphaTestMode：下位 8 ビットがアルファテストのモード、8 ビット目( 0x100 )が「画像の RGB を無視する」( SetIgnoreDrawGraphColor )
void AlphaTest(float a)
{
	const uint mode = g_AlphaTestMode & 0xFFu;
	if (mode == 0) return;
	const int v = (int)(saturate(a) * 255.0f + 0.5f);
	const int r = (int)g_AlphaTestRef;
	bool passed = true;
	if (mode == 1) passed = false;
	else if (mode == 2) passed = v < r;
	else if (mode == 3) passed = v == r;
	else if (mode == 4) passed = v <= r;
	else if (mode == 5) passed = v > r;
	else if (mode == 6) passed = v != r;
	else if (mode == 7) passed = v >= r;
	if (!passed) discard;
}

// 描画の種類( rt。本家の RENDER_BLEND_TYPE と同じ。image.hlsl と同じ )
float4 PolyMain(PSInput input, uint rt, float3 specular)
{
	// 3つとも読んで、描画モードで選ぶ( 分岐の中で Sample を使わないため )
	float4 colorPoint = g_Texture.Sample(g_SamplerPoint, input.uv);
	float4 colorLinear = g_Texture.Sample(g_SamplerLinear, input.uv);
	float4 colorAniso = g_Texture.Sample(g_SamplerAniso, input.uv);
	// 描画モード。画像なしのときは、4 が足してある( 画像なしの反転は、頂点の色を反転するため )
	const bool noTex = input.info.y > 3.5f;
	const float drawMode = noTex ? input.info.y - 4.0f : input.info.y;
	float4 texColor = drawMode < 0.5f ? colorPoint : (drawMode < 1.5f ? colorLinear : colorAniso);
	// 画像の RGB を無視する( SetIgnoreDrawGraphColor )
	if ((g_AlphaTestMode & 0x100u) != 0u) texColor.rgb = float3(1.0f, 1.0f, 1.0f);
	// 反転( 本家の INVERSE_COLOR )：画像ありは、画像の RGB を反転してから、頂点の色を掛ける。画像なしは、頂点の色を反転する
	float4 vertexColor = input.color;
	if (rt == 2 || rt == 5)
	{
		if (noTex) vertexColor.rgb = 1.0f - vertexColor.rgb;
		else texColor.rgb = 1.0f - texColor.rgb;
	}

	// テクスチャのαを無視する( TransFlag 偽 )
	if (input.info.x > 0.5f) texColor.a = 1.0f;

	// テクスチャの色 × 頂点の色( 画像なしのときは、白い 1x1 の画像なので、頂点の色になる )
	float4 result = texColor * vertexColor;
	// 3D の描画のスペキュラ( 2D は 0 )
	result.rgb += specular;
	if (rt == 3 || rt == 6) result.rgb *= 4.0f;
	if (rt == 1) result = lerp(float4(1.0f, 1.0f, 1.0f, 1.0f), result, result.a);
	AlphaTest(result.a);
	// 乗算済みα( PRE_MUL_ALPHA )：頂点のαを掛ける
	if (rt >= 4) result.rgb *= input.color.a;
	return result;
}

float4 PSMain(PSInput input) : SV_TARGET { return PolyMain(input, 0, 0.0f); }
float4 PSMain_1(PSInput input) : SV_TARGET { return PolyMain(input, 1, 0.0f); }
float4 PSMain_2(PSInput input) : SV_TARGET { return PolyMain(input, 2, 0.0f); }
float4 PSMain_3(PSInput input) : SV_TARGET { return PolyMain(input, 3, 0.0f); }
float4 PSMain_4(PSInput input) : SV_TARGET { return PolyMain(input, 4, 0.0f); }
float4 PSMain_5(PSInput input) : SV_TARGET { return PolyMain(input, 5, 0.0f); }
float4 PSMain_6(PSInput input) : SV_TARGET { return PolyMain(input, 6, 0.0f); }

// 3D の描画( polygon_3d.hlsl の VSLightTex と並びを合わせる )
struct PSInput3D
{
	float4 pos   : SV_POSITION;
	float2 uv    : TEXCOORD0;
	float4 color : COLOR0;
	nointerpolation float2 info : TEXCOORD1;
	float3 specular : TEXCOORD2;
};

float4 PolyMain3D(PSInput3D input, uint rt)
{
	PSInput base;
	base.pos = input.pos;
	base.uv = input.uv;
	base.color = input.color;
	base.info = input.info;
	return PolyMain(base, rt, input.specular);
}

float4 PS3D(PSInput3D input) : SV_TARGET { return PolyMain3D(input, 0); }
float4 PS3D_1(PSInput3D input) : SV_TARGET { return PolyMain3D(input, 1); }
float4 PS3D_2(PSInput3D input) : SV_TARGET { return PolyMain3D(input, 2); }
float4 PS3D_3(PSInput3D input) : SV_TARGET { return PolyMain3D(input, 3); }
float4 PS3D_4(PSInput3D input) : SV_TARGET { return PolyMain3D(input, 4); }
float4 PS3D_5(PSInput3D input) : SV_TARGET { return PolyMain3D(input, 5); }
float4 PS3D_6(PSInput3D input) : SV_TARGET { return PolyMain3D(input, 6); }
