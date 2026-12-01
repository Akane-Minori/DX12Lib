cbuffer ScreenConstants : register(b0)
{
	float2 ScreenSize; // 現在の描画先サイズ(px)、NDC変換に使う
};

// 2D描画のZ値( SetDrawZ )。1 回の描画( バッチ )では、同じ値
cbuffer DrawZConstants : register(b2)
{
	float g_DrawZ;
};

struct VSInput
{
	uint vertexId : SV_VertexID;
	float4 instData0 : TEXCOORD0; // Position.xy, Size.xy
	float4 instData1 : TEXCOORD1; // Center.xy, ExRateX, Angle
	float4 instData2 : TEXCOORD2; // FlipX, FlipY, GlobalAlpha, ExRateY( FlipX が 2 なら自由変形。そのときの中身は VSMain の説明を参照 )
	float4 instData3 : TEXCOORD3; // UvRect( 左, 上, 幅, 高さ。テクスチャ全体を 0〜1 とした割合 )
	float4 instData4 : TEXCOORD4; // Bright.rgb( 0〜1 ), DrawMode( 0:NEAREST 1:BILINEAR 2:ANISOTROPIC )
	float4 instData5 : TEXCOORD5; // ブレンド画像：種類( 0:なし 1:通常 2:ワイプ 3:α ), パラメータ0, パラメータ1, 予備
	float4 instData6 : TEXCOORD6; // ブレンド画像：左上の画面座標(px), 大きさ(px)
	float4 instData7 : TEXCOORD7; // ブレンド画像：テクスチャ内の矩形( 左, 上, 幅, 高さ。0〜1 )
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
	float2 uvInRect; // 反転したあとの 0〜1( この後、テクスチャ内の矩形 UvRect に変換する )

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
	output.pos.x = (screenPos.x / ScreenSize.x) * 2.0f - 1.0f;
	output.pos.y = 1.0f - (screenPos.y / ScreenSize.y) * 2.0f;
	output.pos.z = g_DrawZ;
	output.pos.w = 1.0f;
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
Texture2D g_BlendTexture : register(t1); // ブレンド画像( SetBlendGraph )
SamplerState g_SamplerPoint : register(s0);  // DX_DRAWMODE_NEAREST
SamplerState g_SamplerLinear : register(s1); // DX_DRAWMODE_BILINEAR
SamplerState g_SamplerAniso : register(s2);  // DX_DRAWMODE_ANISOTROPIC

// アルファテスト：モードが 0 ならテストしない。そうでなければ、α( 0〜255 に丸める )を基準値と比べて、通らなければ捨てる
// モード：1 NEVER、2 LESS、3 EQUAL、4 LESSEQUAL、5 GREATER、6 NOTEQUAL、7 GREATEREQUAL、8 ALWAYS( DX_CMP_* と同じ )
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
	float4 texColor = input.drawMode < 0.5f ? colorPoint : (input.drawMode < 1.5f ? colorLinear : colorAniso);

	if (input.blendInfo.w > 0.5f) texColor.a = 1.0f; // テクスチャのαを無視する( TransFlag 偽 )
	texColor.rgb *= input.bright;
	texColor.a *= input.alpha;

	// ブレンド画像( SetBlendGraph )：画面上の位置に当たる、ブレンド画像のピクセルと合成する
	if (input.blendInfo.x > 0.5f)
	{
		float2 bsize = input.blendOrigin.zw;
		float2 bpos = clamp(input.pos.xy - input.blendOrigin.xy, float2(0.5f, 0.5f), bsize - 0.5f);
		float2 buv = input.blendUv.xy + bpos / bsize * input.blendUv.zw;
		float4 blend = g_BlendTexture.SampleLevel(g_SamplerPoint, buv, 0);
		if (input.blendInfo.x < 1.5f)
		{
			// 通常合成：割合( 0〜255 )で、色を混ぜる
			texColor.rgb = lerp(texColor.rgb, blend.rgb, input.blendInfo.y / 255.0f);
		}
		else if (input.blendInfo.x < 2.5f)
		{
			// ワイプ：ブレンド画像のα( 0〜255 )と、境界位置・境界幅で、描く画像のαを決める
			float range = input.blendInfo.z;
			float border = input.blendInfo.y / 255.0f * (255.0f + range);
			texColor.a *= saturate((border - blend.a * 255.0f) / max(range, 1.0f));
		}
		else
		{
			// α：ブレンド画像のαを、描く画像のαに掛ける
			texColor.a *= blend.a;
		}
	}
	AlphaTest(texColor.a);
	return texColor;
}



