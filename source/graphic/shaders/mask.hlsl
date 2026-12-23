// マスクの合成のシェーダー( 本家の MaskBlend_PS、MaskBlend_ReverseEffect_PS に当たる )
// 画面全体を覆う三角形を 1 枚描く。ビューポートは描画先の大きさ、シザーは合成する範囲。
// SV_POSITION の整数部が、作業用テクスチャとマスク画像の座標と同じになる( どちらも、描画先と同じ座標系 )。

// 作業用テクスチャ( 描いた結果 )
Texture2D<float4> g_Work : register(t0);
// マスク画像( R8 )
Texture2D<float4> g_Mask : register(t1);

cbuffer MaskConstants : register(b0)
{
	// 0：マスク値が 0 の画素だけ描く  それ以外：マスク値が 255 の画素だけ描く
	int Reverse;
	// UseGraph のとき、使うチャンネル( 0：A  1：R  2：G  3：B )
	int Channel;
	// 0：t1 は、マスク画像( R8 )  それ以外：t1 は、マスク用のグラフィック( 本家の MaskBlend_UseGraphHandle_PS )
	int UseGraph;
	int Pad;
};

struct VSOut
{
	float4 pos : SV_POSITION;
};

VSOut VSMain(uint id : SV_VertexID)
{
	float2 uv = float2((id << 1) & 2, id & 2);
	VSOut o;
	o.pos = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
	return o;
}

float4 PSMain(VSOut In) : SV_TARGET0
{
	int3 p = int3((int)In.pos.x, (int)In.pos.y, 0);
	float4 mask = g_Mask.Load(p);

	// マスク用のグラフィック：捨てずに、描く側の割合( アルファ )を 1 − 値( 反転なら 値 )にする。描画先への重ねは、アルファブレンドに任せる
	// ( グラフィックが描画先より小さいと、範囲外は 0 として読まれる )
	if (UseGraph != 0)
	{
		float v = mask.a;
		if (Channel == 1) v = mask.r;
		else if (Channel == 2) v = mask.g;
		else if (Channel == 3) v = mask.b;

		float4 w = g_Work.Load(p);
		w.a = (Reverse != 0) ? v : 1.0f - v;
		return w;
	}

	float m = mask.r;

	// 本家と同じ閾値
	if (Reverse != 0)
	{
		if (m < 0.999f) discard;
	}
	else
	{
		if (m > 0.001f) discard;
	}
	return g_Work.Load(p);
}


