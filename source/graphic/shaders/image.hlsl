cbuffer ScreenConstants : register(b0)
{
	// 現在の描画先サイズ(px)、NDC変換に使う
	float2 ScreenSize;
};

// 2D描画のZ値( SetDrawZ )。1 回の描画( バッチ )では、同じ値
cbuffer DrawZConstants : register(b2)
{
	float g_DrawZ;
};

// SetTransformTo2D の行列( 設定が無ければ単位行列 )。画面の座標に掛ける
cbuffer Transform2DConstants : register(b3)
{
	row_major float4x4 g_Matrix2D;
};

struct VSInput
{
	uint vertexId : SV_VertexID;
	// Position.xy, Size.xy
	float4 instData0 : TEXCOORD0;
	// Center.xy, ExRateX, Angle
	float4 instData1 : TEXCOORD1;
	// FlipX, FlipY, GlobalAlpha, ExRateY( FlipX が 2 なら自由変形。そのときの中身は VSMain の説明を参照 )
	float4 instData2 : TEXCOORD2;
	// UvRect( 左, 上, 幅, 高さ。テクスチャ全体を 0〜1 とした割合 )
	float4 instData3 : TEXCOORD3;
	// Bright.rgb( 0〜1 ), DrawMode( 0:NEAREST 1:BILINEAR 2:ANISOTROPIC )
	float4 instData4 : TEXCOORD4;
	// ブレンド画像：種類( 0:なし 1:通常 2:ワイプ 3:α ), パラメータ0, パラメータ1, 予備
	float4 instData5 : TEXCOORD5;
	// ブレンド画像：左上の画面座標(px), 大きさ(px)
	float4 instData6 : TEXCOORD6;
	// ブレンド画像：テクスチャ内の矩形( 左, 上, 幅, 高さ。0〜1 )
	float4 instData7 : TEXCOORD7;
};

struct PSInput
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
	float alpha : TEXCOORD1;
	float3 bright : TEXCOORD2;
	nointerpolation float drawMode : TEXCOORD3;
	nointerpolation float4 blendInfo : TEXCOORD4;
	nointerpolation float4 blendOrigin : TEXCOORD5;
	nointerpolation float4 blendUv : TEXCOORD6;
};

PSInput VSMain(VSInput input)
{
	static const float2 corners[4] = { float2(0, 0), float2(1, 0), float2(0, 1), float2(1, 1) };
	static const int order[6] = { 0, 1, 2, 2, 1, 3 };

	float  flipX  = input.instData2.x;
	float  alpha  = input.instData2.z;
	float4 uvRect = input.instData3;

	float2 screenPos;
	// 反転したあとの 0〜1( この後、テクスチャ内の矩形 UvRect に変換する )
	float2 uvInRect;

	if (flipX > 1.5f)
	{
		// 自由変形( DrawModiGraph )：4頂点( 左上、右上、右下、左下 )から、n x n マスの格子を作る
		//   instData0 = 左上.xy, 右上.xy   instData1 = 右下.xy, 左下.xy   instData2.y = 1辺のマス数 n
		uint n = (uint)(input.instData2.y + 0.5f);
		uint cell = input.vertexId / 6;
		uint corner = order[input.vertexId % 6];
		float2 gridPos = float2((float)(cell % n), (float)(cell / n)) + corners[corner];
		uvInRect = gridPos / (float)n;

		float2 pTL = input.instData0.xy;
		float2 pTR = input.instData0.zw;
		float2 pBR = input.instData1.xy;
		float2 pBL = input.instData1.zw;
		screenPos = lerp(lerp(pTL, pTR, uvInRect.x), lerp(pBL, pBR, uvInRect.x), uvInRect.y);
	}
	else
	{
		float2 position = input.instData0.xy;
		float2 size     = input.instData0.zw;
		float2 center   = input.instData1.xy;
		float2 exRate   = float2(input.instData1.z, input.instData2.w);
		float  angle    = input.instData1.w;
		float  flipY    = input.instData2.y;

		float2 uv = corners[order[input.vertexId]];
		float2 flippedUv = uv;
		if (flipX > 0.5f) flippedUv.x = 1.0f - flippedUv.x;
		if (flipY > 0.5f) flippedUv.y = 1.0f - flippedUv.y;
		uvInRect = flippedUv;

		// 1. 画像ローカル座標(px)に変換し、回転中心からの相対座標にする
		float2 localPos = uv * size - center;
		// 2. 拡大縮小( 縦横別 )
		localPos *= exRate;
		// 3. 回転(ラジアン、時計回り)
		float s = sin(angle);
		float c = cos(angle);
		float2 rotatedPos;
		rotatedPos.x = localPos.x * c - localPos.y * s;
		rotatedPos.y = localPos.x * s + localPos.y * c;
		// 4. 回転中心を画面上のPositionに配置
		screenPos = position + rotatedPos;
	}

	PSInput output;
	const float4 p = mul(float4(screenPos, g_DrawZ, 1.0f), g_Matrix2D);
	output.pos.x = (p.x / ScreenSize.x) * 2.0f - p.w;
	output.pos.y = p.w - (p.y / ScreenSize.y) * 2.0f;
	output.pos.z = p.z;
	output.pos.w = p.w;
	// 反転したあとの 0〜1 を、テクスチャ内の矩形( UvRect )に変換する
	output.uv = uvRect.xy + uvInRect * uvRect.zw;
	output.alpha = alpha;
	output.bright = input.instData4.rgb;
	output.drawMode = input.instData4.a;
	output.blendInfo = input.instData5;
	output.blendOrigin = input.instData6;
	output.blendUv = input.instData7;
	return output;
}

Texture2D g_Texture : register(t0);
// ブレンド画像( SetBlendGraph )
Texture2D g_BlendTexture : register(t1);
// DX_DRAWMODE_NEAREST
SamplerState g_SamplerPoint : register(s0);
// DX_DRAWMODE_BILINEAR
SamplerState g_SamplerLinear : register(s1);
// DX_DRAWMODE_ANISOTROPIC
SamplerState g_SamplerAniso : register(s2);

// アルファテスト：モードが 0 ならテストしない。そうでなければ、α( 0〜255 に丸める )を基準値と比べて、通らなければ捨てる
// モード：1 NEVER、2 LESS、3 EQUAL、4 LESSEQUAL、5 GREATER、6 NOTEQUAL、7 GREATEREQUAL、8 ALWAYS( DX_CMP_* と同じ )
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

// 描画の種類( rt。本家の RENDER_BLEND_TYPE と同じ )：0 通常、1 乗算、2 反転、3 4 倍、4〜6 は 1〜3 の乗算済みα版。
// rt は、呼び出す側の定数なので、使わない分岐は、コンパイルのときに消える
float4 ImageMain(PSInput input, uint rt)
{
	// 描画モードのサンプラーで、1回だけ読む( 分岐の中で読めるように、UV の変化量は、分岐の前に求めて渡す )
	const float2 uvDx = ddx(input.uv);
	const float2 uvDy = ddy(input.uv);
	float4 texColor;
	// 最近点は、ミップマップが 1 段だけなので、変化量を渡さずに読んでも同じ結果になる
	[branch] if (input.drawMode < 0.5f) texColor = g_Texture.SampleLevel(g_SamplerPoint, input.uv, 0);
	else if (input.drawMode < 1.5f) texColor = g_Texture.SampleGrad(g_SamplerLinear, input.uv, uvDx, uvDy);
	else texColor = g_Texture.SampleGrad(g_SamplerAniso, input.uv, uvDx, uvDy);
	// 乗算済みα( PRE_MUL_ALPHA )でブレンド画像があるときは、本家と同じく、α で割って戻す( テクスチャは乗算済みの前提 )
	if (rt >= 4 && input.blendInfo.x > 0.5f) texColor.rgb /= texColor.a;
	// 画像の RGB を無視する( SetIgnoreDrawGraphColor )
	if ((g_AlphaTestMode & 0x100u) != 0u) texColor.rgb = float3(1.0f, 1.0f, 1.0f);
	// 反転( 本家の INVERSE_COLOR )：画像の RGB を反転してから、明るさを掛ける
	if (rt == 2 || rt == 5) texColor.rgb = 1.0f - texColor.rgb;

	// ブレンド画像( SetBlendGraph )：画面上の位置に当たる、ブレンド画像のピクセル
	float4 blend = float4(0.0f, 0.0f, 0.0f, 0.0f);
	if (input.blendInfo.x > 0.5f)
	{
		float2 bsize = input.blendOrigin.zw;
		float2 bpos = clamp(input.pos.xy - input.blendOrigin.xy, float2(0.5f, 0.5f), bsize - 0.5f);
		float2 buv = input.blendUv.xy + bpos / bsize * input.blendUv.zw;
		blend = g_BlendTexture.SampleLevel(g_SamplerPoint, buv, 0);
		if (rt >= 4) blend.rgb /= blend.a;
	}
	// 通常合成：本家と同じく、RGBA を混ぜてから、明るさと頂点のαを掛ける
	if (input.blendInfo.x > 0.5f && input.blendInfo.x < 1.5f) texColor = lerp(texColor, blend, input.blendInfo.y / 255.0f);

	// テクスチャのαを無視する( TransFlag 偽 )
	if (input.blendInfo.w > 0.5f) texColor.a = 1.0f;
	texColor.rgb *= input.bright;
	texColor.a *= input.alpha;

	// ワイプの境界幅が 1 以下のときは、αブレンドではなく、αテストで抜く
	bool wipeTest = false;
	if (input.blendInfo.x > 1.5f && input.blendInfo.x < 2.5f)
	{
		// 本家と同じ整数の計算で、倍率( rate )と加算値( offset )を出す
		const uint border = (uint)(input.blendInfo.y + 0.5f);
		const uint range = (uint)(input.blendInfo.z + 0.5f);
		float rate = 1.0f;
		float offset = 0.0f;
		if (range > 1)
		{
			const uint full = range <= 64 ? 1280u : (range <= 128 ? 768u : 512u);
			const uint mid = range <= 64 ? 1024u : (range <= 128 ? 512u : 256u);
			const uint scale = range <= 64 ? 64u : (range <= 128 ? 128u : 255u);
			const uint p = full - border * full / 255u;
			if (p < mid) offset = -(float)(255u - p * 255u / mid) / 255.0f;
			else offset = (float)(scale * (p - mid) / 256u) / 255.0f;
			rate = range <= 64 ? 4.0f : (range <= 128 ? 2.0f : 1.0f);
		}
		else wipeTest = true;
		texColor.a *= saturate((blend.a + offset) * rate);
	}
	// α：ブレンド画像のαを、描く画像のαに掛ける
	else if (input.blendInfo.x > 2.5f) texColor.a *= blend.a;

	// 4 倍( MUL_X_4 )、乗算( MUL_BLEND )
	if (rt == 3 || rt == 6) texColor.rgb *= 4.0f;
	if (rt == 1) texColor = lerp(float4(1.0f, 1.0f, 1.0f, 1.0f), texColor, texColor.a);
	// ワイプは、SetDrawAlphaTest を使わない( 本家と同じ )
	if (input.blendInfo.x > 1.5f && input.blendInfo.x < 2.5f)
	{
		if (wipeTest)
		{
			// 境界値が 255 なら何も描かない。αのある画像で境界値が 0 なら、基準値は 1
			const int border = (int)(input.blendInfo.y + 0.5f);
			const int ref = (border == 0 && input.blendInfo.w < 0.5f) ? 1 : border;
			if (border == 255 || (int)(saturate(texColor.a) * 255.0f + 0.5f) < ref) discard;
		}
	}
	else AlphaTest(texColor.a);
	// 乗算済みα( PRE_MUL_ALPHA )：ブレンド画像があるときは、最後のα。ないときは、頂点のα
	if (rt >= 4) texColor.rgb *= (input.blendInfo.x > 0.5f) ? texColor.a : input.alpha;
	return texColor;
}

float4 PSMain(PSInput input) : SV_TARGET { return ImageMain(input, 0); }
float4 PSMain_1(PSInput input) : SV_TARGET { return ImageMain(input, 1); }
float4 PSMain_2(PSInput input) : SV_TARGET { return ImageMain(input, 2); }
float4 PSMain_3(PSInput input) : SV_TARGET { return ImageMain(input, 3); }
float4 PSMain_4(PSInput input) : SV_TARGET { return ImageMain(input, 4); }
float4 PSMain_5(PSInput input) : SV_TARGET { return ImageMain(input, 5); }
float4 PSMain_6(PSInput input) : SV_TARGET { return ImageMain(input, 6); }

// 軽い版：最近点で、ブレンド画像、アルファテスト、RGB の無視がなく、Zバッファを使わない、アルファブレンドの描画に使う
// ( 入力は PSInput の先頭と同じ並び )
struct PSSimpleInput
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
	float alpha : TEXCOORD1;
	float3 bright : TEXCOORD2;
	nointerpolation float drawMode : TEXCOORD3;
	nointerpolation float4 blendInfo : TEXCOORD4;
};

float4 PSSimple(PSSimpleInput input) : SV_TARGET
{
	float4 texColor = g_Texture.SampleLevel(g_SamplerPoint, input.uv, 0);
	if (input.blendInfo.w > 0.5f) texColor.a = 1.0f;
	texColor.rgb *= input.bright;
	texColor.a *= input.alpha;
	// α が 0 の画素は、アルファブレンドでは描画先が変わらないので、捨てる
	if (texColor.a <= 0.0f) discard;
	return texColor;
}





