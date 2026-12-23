// 裏画面( ゲーム画面の大きさ )を、ウィンドウに写すシェーダー
// 画面全体を覆う三角形を 1 枚描く。写す先の矩形は、ビューポートで指定する。

Texture2D<float4> g_Screen : register(t0);
SamplerState g_Linear : register(s0);
SamplerState g_Point : register(s1);

cbuffer PresentConstants : register(b0)
{
	// ( 0：バイリニア  それ以外：最近点 )
	int Nearest;
};

struct VSOut
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
};

VSOut VSMain(uint id : SV_VertexID)
{
	float2 uv = float2((id << 1) & 2, id & 2);
	VSOut o;
	o.pos = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
	o.uv = uv;
	return o;
}

float4 PSMain(VSOut In) : SV_TARGET0
{
	float3 color = Nearest != 0 ? g_Screen.Sample(g_Point, In.uv).rgb : g_Screen.Sample(g_Linear, In.uv).rgb;
	return float4(color, 1.0f);
}


