cbuffer ScreenConstants : register(b0)
{
	float2 ScreenSize; // 現在の描画先サイズ(px)、NDC変換に使う
};

struct VSInput
{
	uint vertexId : SV_VertexID;
	float4 instData0 : TEXCOORD0; // Position.xy, Size.xy
	float4 instData1 : TEXCOORD1; // Center.xy, ExRate, Angle
	float4 instData2 : TEXCOORD2; // FlipX, FlipY, GlobalAlpha, (未使用)
};

struct PSInput
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
	float alpha : TEXCOORD1;
};

PSInput VSMain(VSInput input)
{
	static const float2 corners[4] = { float2(0, 0), float2(1, 0), float2(0, 1), float2(1, 1) };
	static const int order[6] = { 0, 1, 2, 2, 1, 3 };

	float2 position = input.instData0.xy;
	float2 size     = input.instData0.zw;
	float2 center   = input.instData1.xy;
	float  exRate   = input.instData1.z;
	float  angle    = input.instData1.w;
	float  flipX    = input.instData2.x;
	float  flipY    = input.instData2.y;
	float  alpha    = input.instData2.z;

	float2 uv = corners[order[input.vertexId]];
	float2 flippedUv = uv;
	if (flipX > 0.5f) flippedUv.x = 1.0f - flippedUv.x;
	if (flipY > 0.5f) flippedUv.y = 1.0f - flippedUv.y;

	// 1. 画像ローカル座標(px)に変換し、回転中心からの相対座標にする
	float2 localPos = uv * size - center;
	// 2. 拡大縮小
	localPos *= exRate;
	// 3. 回転(ラジアン、時計回り)
	float s = sin(angle);
	float c = cos(angle);
	float2 rotatedPos;
	rotatedPos.x = localPos.x * c - localPos.y * s;
	rotatedPos.y = localPos.x * s + localPos.y * c;
	// 4. 回転中心を画面上のPositionに配置
	float2 screenPos = position + rotatedPos;

	PSInput output;
	output.pos.x = (screenPos.x / ScreenSize.x) * 2.0f - 1.0f;
	output.pos.y = 1.0f - (screenPos.y / ScreenSize.y) * 2.0f;
	output.pos.z = 0.0f;
	output.pos.w = 1.0f;
	output.uv = flippedUv;
	output.alpha = alpha;
	return output;
}

Texture2D g_Texture : register(t0);
SamplerState g_Sampler : register(s0);

float4 PSMain(PSInput input) : SV_TARGET
{
	float4 texColor = g_Texture.Sample(g_Sampler, input.uv);
	texColor.a *= input.alpha;
	return texColor;
}
