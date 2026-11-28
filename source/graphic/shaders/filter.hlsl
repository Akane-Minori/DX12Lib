// フィルター( GraphFilter 系 )とブレンド( GraphBlend 系 )のシェーダー
// 画面全体を覆う三角形を1枚描き、ピクセルシェーダーが Mode( 種類 )で処理を選ぶ。
//   Mode   0〜30 ：フィルター( DX_GRAPH_FILTER_* と同じ番号 )
//   Mode 100〜135：ブレンド( 100 + DX_GRAPH_BLEND_* )
//   Mode 200     ：そのままコピー( 結果を、ブレンドして描画先へ貼るときに使う )

Texture2D g_Src : register(t0);   // 元画像
Texture2D g_Blend : register(t1); // ブレンド画像、UV 画像、グラデーションマップ
SamplerState g_Point : register(s0);
SamplerState g_Linear : register(s1);

cbuffer FilterConstants : register(b0)
{
	int Mode;
	int PassNo;       // 複数回に分けて描くものの、何回目か( ガウス：0 横、1 縦 )
	float Ratio;    // ブレンドの割合( 0〜1 )
	int Flags;      // bit0：ブレンド画像の拡大縮小にバイリニアを使う  bit1：乗算済みアルファ画像用  bit2：明るさクリップで、該当する画素を透明にする( 捨てない )
	int4 SrcRect;   // 元画像の使う範囲( テクスチャ内の座標 左、上、右、下 )
	int4 BlendRect; // ブレンド画像の使う範囲( 同上 )
	int4 TexSizes;  // t0 の大きさ( x, y )、t1 の大きさ( z, w )
	int4 Extra;     // 出力する範囲の左上( x, y )と大きさ( z, w )
	float4 P0;
	float4 P1;
	float4 P2;
	float4 P3;
	float4 W[4];    // ガウスの重み( 16個 )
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

static const float3 kLuma = float3(0.299f, 0.587f, 0.114f);

bool IsPMA() { return (Flags & 2) != 0; }

int2 SrcSize() { return SrcRect.zw - SrcRect.xy; }

// 元画像の1ピクセルを読む( 範囲の外は、端の色 )
float4 LoadSrc(int2 q)
{
	q = clamp(q, int2(0, 0), SrcSize() - 1);
	return g_Src.Load(int3(SrcRect.xy + q, 0));
}

float3 Unpremul(float4 c) { return c.a > 0.0f ? saturate(c.rgb / c.a) : float3(0, 0, 0); }

// 乗算済みアルファ用の画像なら、色を元に戻して取り出す
float3 StraightRgb(float4 c) { return IsPMA() ? Unpremul(c) : c.rgb; }
float4 Pack(float3 rgb, float a)
{
	rgb = saturate(rgb);
	a = saturate(a);
	return IsPMA() ? float4(rgb * a, a) : float4(rgb, a);
}

// ---- 色相・彩度・明度 ----
float3 RgbToHsl(float3 c)
{
	float mx = max(c.r, max(c.g, c.b));
	float mn = min(c.r, min(c.g, c.b));
	float d = mx - mn;
	float l = (mx + mn) * 0.5f;
	float s = 0.0f;
	float h = 0.0f;
	if (d > 0.0f)
	{
		s = d / (l > 0.5f ? (2.0f - mx - mn) : (mx + mn));
		if (mx == c.r)      h = (c.g - c.b) / d + (c.g < c.b ? 6.0f : 0.0f);
		else if (mx == c.g) h = (c.b - c.r) / d + 2.0f;
		else                h = (c.r - c.g) / d + 4.0f;
	}
	return float3(h, s, l); // h は 0〜6
}

float3 HueToRgb(float h)
{
	h = h - 6.0f * floor(h / 6.0f);
	float3 c;
	if (h < 1.0f)      c = float3(1.0f, h, 0.0f);
	else if (h < 2.0f) c = float3(2.0f - h, 1.0f, 0.0f);
	else if (h < 3.0f) c = float3(0.0f, 1.0f, h - 2.0f);
	else if (h < 4.0f) c = float3(0.0f, 4.0f - h, 1.0f);
	else if (h < 5.0f) c = float3(h - 4.0f, 0.0f, 1.0f);
	else               c = float3(1.0f, 0.0f, 6.0f - h);
	return c;
}

float3 HslToRgb(float3 hsl)
{
	float3 c = HueToRgb(hsl.x);
	c = c + (0.5f - c) * (1.0f - saturate(hsl.y));
	float l = saturate(hsl.z);
	return l <= 0.5f ? c * (l * 2.0f) : c + (1.0f - c) * ((l - 0.5f) * 2.0f);
}

// ---- 拡大縮小の重み ----
float CubicWeight(float x)
{
	// Catmull-Rom( a = -0.5 )
	x = abs(x);
	const float a = -0.5f;
	if (x < 1.0f) return (a + 2.0f) * x * x * x - (a + 3.0f) * x * x + 1.0f;
	if (x < 2.0f) return a * x * x * x - 5.0f * a * x * x + 8.0f * a * x - 4.0f * a;
	return 0.0f;
}

float Sinc(float x)
{
	x *= 3.14159265f;
	return abs(x) < 1e-5f ? 1.0f : sin(x) / x;
}

float Lanczos3Weight(float x)
{
	x = abs(x);
	return x < 3.0f ? Sinc(x) * Sinc(x / 3.0f) : 0.0f;
}

// 元画像を、出力のピクセル p に合わせて拡大縮小する( 範囲は、出力の大きさ P0.xy )
float4 ScaleFilter(int2 p, bool lanczos)
{
	float2 destSize = P0.xy;
	float2 scale = float2(SrcSize()) / destSize;
	float2 center = (float2(p) + 0.5f) * scale - 0.5f; // 元画像での、中心( ピクセル座標 )
	// 縮小のときは、重みの範囲を広げる
	float2 support = lanczos ? max(scale, 1.0f) * 3.0f : max(scale, 1.0f) * 2.0f;
	float2 invScale = 1.0f / max(scale, 1.0f);
	int2 start = (int2)floor(center - support + 0.5f);
	int2 count = (int2)ceil(support * 2.0f) + 1;
	count = min(count, int2(48, 48));
	float4 sum = 0.0f;
	float total = 0.0f;
	for (int y = 0; y < count.y; y++)
	{
		float wy = lanczos ? Lanczos3Weight((start.y + y - center.y) * invScale.y) : CubicWeight((start.y + y - center.y) * invScale.y);
		for (int x = 0; x < count.x; x++)
		{
			float wx = lanczos ? Lanczos3Weight((start.x + x - center.x) * invScale.x) : CubicWeight((start.x + x - center.x) * invScale.x);
			float w = wx * wy;
			sum += LoadSrc(int2(start.x + x, start.y + y)) * w;
			total += w;
		}
	}
	return total != 0.0f ? sum / total : LoadSrc(int2(center + 0.5f));
}

// ---- ブレンド ----
// ブレンド画像の、出力のピクセル p に当たる色
float4 SampleBlend(int2 p)
{
	float2 bsize = float2(BlendRect.zw - BlendRect.xy);
	float2 ssize = float2(SrcSize());
	float2 pos = (float2(p) + 0.5f) * (bsize / ssize); // ブレンド画像の範囲内の座標
	float2 uv = (float2(BlendRect.xy) + clamp(pos, float2(0.5f, 0.5f), bsize - 0.5f)) / float2(TexSizes.zw);
	int2 q = clamp((int2)floor(pos), int2(0, 0), (int2)bsize - 1);
	float4 linearColor = g_Blend.SampleLevel(g_Linear, uv, 0);
	float4 pointColor = g_Blend.Load(int3(BlendRect.xy + q, 0));
	bool useLinear = (Flags & 1) != 0 && any(bsize != ssize);
	return useLinear ? linearColor : pointColor;
}

float3 BlendFunc(int type, float3 s, float3 b)
{
	// type は、乗算済みアルファ用を通常用に直したあとの番号( DX_GRAPH_BLEND_* )
	if (type == 2) return s * b;                                  // 乗算
	if (type == 3) return max(s - b, 0.0f);                       // 減算
	if (type == 4) return min(s + b, 1.0f);                       // 加算
	if (type == 5) return 1.0f - (1.0f - s) * (1.0f - b);         // スクリーン
	if (type == 6)                                                // オーバーレイ
		return lerp(2.0f * s * b, 1.0f - 2.0f * (1.0f - s) * (1.0f - b), step(0.5f, s));
	if (type == 7)                                                // 覆い焼き( 本家：ブレンドが 0.999 以下のときだけ割る )
		return lerp(float3(1, 1, 1), saturate(s / max(1.0f - b, 1e-6f)), step(b, 0.999f));
	if (type == 8)                                                // 焼き込み( 本家：ブレンドが 0.0001 より大きいときだけ計算。ほかはブレンドの値 )
		return lerp(saturate(b), saturate(1.0f - (1.0f - s) / max(b, 1e-6f)), step(0.0001f + 1e-9f, b));
	if (type == 9)  return min(s, b);                             // 比較(暗)
	if (type == 10) return max(s, b);                             // 比較(明)
	if (type == 11)                                               // ソフトライト( 本家：pow )
		return lerp(pow(s, (1.0f - b) * 2.0f), pow(s, 0.5f / max(b, 1e-6f)), step(0.5f, b));
	if (type == 12)                                               // ハードライト
		return lerp(2.0f * s * b, 1.0f - 2.0f * (1.0f - s) * (1.0f - b), step(0.5f, b));
	if (type == 13) return s + b - 2.0f * s * b;                  // 除外
	return b;                                                     // 通常
}

float4 DoBlend(int2 p)
{
	int type = Mode - 100;
	if (type >= 17 && type <= 33) type -= 17; // 乗算済みアルファ用( 17〜33 ) → 通常用( 0〜16 )と同じ式
	if (type == 35) type = 34;                // PMA_MASK

	float4 sRaw = LoadSrc(p);
	float4 bRaw = SampleBlend(p);
	bool pma = IsPMA();
	float3 s = pma ? Unpremul(sRaw) : sRaw.rgb;
	float3 b = pma ? Unpremul(bRaw) : bRaw.rgb;
	float sa = sRaw.a;
	float ba = bRaw.a;

	if (type == 1) // RGBA の要素を選択して合成( P0 = 選択番号 R, G, B, A )。乗算済みアルファ画像は、色を戻してから選び、最後にαを掛ける
	{
		float4 sc = float4(s, sa);
		float4 bc = float4(b, ba);
		float v[16] =
		{
			sc.r, sc.g, sc.b, sc.a, bc.r, bc.g, bc.b, bc.a,
			1.0f - sc.r, 1.0f - sc.g, 1.0f - sc.b, 1.0f - sc.a,
			1.0f - bc.r, 1.0f - bc.g, 1.0f - bc.b, 1.0f - bc.a
		};
		int4 sel = clamp((int4)P0, int4(0, 0, 0, 0), int4(15, 15, 15, 15));
		float4 r = float4(v[sel.x], v[sel.y], v[sel.z], v[sel.w]);
		return pma ? float4(r.rgb * r.a, r.a) : r;
	}
	if (type == 14) // αチャンネル付き画像の通常合成( ブレンド画像のαで、元画像の上に重ねる )
	{
		float ab = ba * Ratio;
		float oa = ab + sa * (1.0f - ab);
		float3 rgb = oa > 0.0f ? (b * ab + s * sa * (1.0f - ab)) / oa : s;
		return Pack(rgb, oa);
	}
	if (type == 15) // αチャンネル付き画像の加算合成( 本家：( 元α x 元色 + ブレンドα x ブレンド色 ) / 合成α )
	{
		float ab = ba * Ratio;
		float ta = sa * (1.0f - ab) + ab;
		float3 rgb = ta > 0.0f ? (sa * s + ab * b) / ta : s;
		return Pack(rgb, ta);
	}
	if (type == 16) // アルファチャンネルのみの乗算
		return Pack(s, lerp(sa, sa * ba, Ratio));
	if (type == 34) // マスク( 元画像のαを優先 )
	{
		float ab = ba * Ratio;
		return Pack(lerp(s, b, ab), sa);
	}

	// 基本のブレンド：元画像と、ブレンド結果を、ブレンド画像のα x 割合で混ぜる。αは元画像のまま
	float mixRatio = Ratio * ba;
	float3 f = BlendFunc(type, s, b);
	return Pack(lerp(s, f, mixRatio), sa);
}

// レベル補正のガンマ表( 本家は 256 x 1 の画像。pow( i/255, 1/ガンマ ) x 255 を 8bit に切り捨てたもの )
float GammaEntry(float j, float gamma)
{
	j = clamp(j, 0.0f, 255.0f);
	float v = pow(j / 255.0f, 1.0f / gamma) * 255.0f;
	return v > 255.0f ? 1.0f : floor(v) / 255.0f;
}

// ---- フィルター ----
float4 DoFilter(int2 p)
{
	int type = Mode;
	if (type >= 22 && type <= 30) type -= 19; // 乗算済みアルファ用 → 通常用と同じ式( 色の取り出しと戻しは、StraightRgb、Pack が行う )

	float4 raw = LoadSrc(p);
	float3 rgb = StraightRgb(raw);
	float a = raw.a;

	if (type == 0) // モノトーン( P0 = Cb, Cr )
	{
		float y = dot(raw.rgb, kLuma);
		float3 c = float3(y + 1.40200f * P0.y, y + (0.34414f * P0.x - 0.71414f * P0.y), y + 1.77200f * P0.x);
		return float4(saturate(c), a);
	}
	if (type == 1) // ガウス( P0.x = 重みの数( 4、8、16 )。PassNo 0：横、1：縦 )
	{
		// 本家：中央を重み[0] で読み、k = 1〜( 重みの数 - 1 ) について、中央から 2k - 0.5 ピクセル離れた位置を、
		// バイリニアで1回読む( 隣り合う2ピクセル、中央から 2k - 1 と 2k の位置を半々に混ぜる )。左右に同じ重み[k] を掛ける
		int n = (int)P0.x;
		int2 dir = PassNo == 0 ? int2(1, 0) : int2(0, 1);
		float4 sum = LoadSrc(p) * W[0][0];
		for (int k = 1; k < n; k++)
		{
			float w = W[k >> 2][k & 3];
			float4 plus = (LoadSrc(p + dir * (2 * k - 1)) + LoadSrc(p + dir * (2 * k))) * 0.5f;
			float4 minus = (LoadSrc(p - dir * (2 * k - 1)) + LoadSrc(p - dir * (2 * k))) * 0.5f;
			sum += (plus + minus) * w;
		}
		return sum;
	}
	if (type == 2) // 縮小( P0.x = 縮小する割合 )
	{
		int d = (int)P0.x;
		float4 sum = 0.0f;
		for (int y = 0; y < d; y++)
			for (int x = 0; x < d; x++)
				sum += LoadSrc(p * d + int2(x, y));
		return sum / (float)(d * d);
	}
	if (type == 3) // 明るさクリップ( P0 = 基準、1:より大きい 0:より小さい、塗りつぶすか。P1 = 塗りつぶしの色 )
	{
		float y = dot(rgb, kLuma);
		bool hit = P0.y > 0.5f ? (y > P0.x) : (y < P0.x);
		if (!hit) return raw;
		if (P0.z > 0.5f) return Pack(P1.rgb, P1.a);
		// 塗りつぶさない：本家は clip( 描かない )。ALPHA で重ねるとき( Flags の bit2 )は、透明にして出力先を変えない
		if ((Flags & 4) != 0) return float4(0, 0, 0, 0);
		discard;
		return raw;
	}
	if (type == 4) // 指定の明るさ領域を拡大( P0.x = 下限、P0.y = 上限 )
	{
		float3 hsl = RgbToHsl(rgb);
		hsl.z = saturate((hsl.z - P0.x) / max(P0.y - P0.x, 1e-5f));
		return Pack(HslToRgb(hsl), a);
	}
	if (type == 5) // 色相・彩度・明度( P0 = 色相の種類、色相( 0〜6 )、彩度、明度 )
	{
		float3 c = rgb;
		c = P0.w > 0.0f ? c + (1.0f - c) * P0.w : c * (1.0f + P0.w);
		float3 hsl = RgbToHsl(c);
		float h = P0.x > 0.5f ? P0.y : hsl.x + P0.y;
		float s = saturate(hsl.y * (1.0f + (P0.z > 0.0f ? P0.z * 5.0f : P0.z)));
		return Pack(HslToRgb(float3(h, s, hsl.z)), a);
	}
	if (type == 6) // 階調の反転
		return Pack(1.0f - rgb, a);
	if (type == 7) // レベル補正( P0 = 下限、上限、ガンマ、補正後の下限。P1.x = 補正後の上限 )
	{
		// 本家：( 値 - 下限 ) / ( 上限 - 下限 ) を 0〜1 に収め、ガンマは 256 段階の表( 8bit に切り捨て )を線形補間で引く
		float len = P0.y - P0.x;
		float3 c = len > 0.0f ? saturate((rgb - P0.x) / len) : (float3)(rgb > P0.x);
		float3 pos = c * 256.0f - 0.5f;
		float3 j0 = floor(pos);
		float3 fr = pos - j0;
		float3 ratio;
		[unroll] for (int ch = 0; ch < 3; ch++)
			ratio[ch] = lerp(GammaEntry(j0[ch], P0.z), GammaEntry(j0[ch] + 1.0f, P0.z), fr[ch]);
		return Pack(lerp(P0.www, P1.xxx, ratio), a);
	}
	if (type == 8) // 2階調化( P0.x = しきい値。P1 = 暗い側の色、P2 = 明るい側の色 )
	{
		float y = dot(rgb, kLuma);
		float4 c = y > P0.x ? P2 : P1;  // 本家：しきい値より大きいときだけ明るい側の色
		return Pack(c.rgb, c.a);
	}
	if (type == 9) // グラデーションマップ( t1 = マップ画像。P0.x = 反転するか )
	{
		// 本家：マップの1行目を、明るさ( 0〜1 )で、横方向に線形補間して読む。結果のαには、元のαを掛ける
		float y = dot(rgb, kLuma);
		float u = P0.x > 0.5f ? 1.0f - y : y;
		float2 msize = float2(BlendRect.zw - BlendRect.xy);
		float2 uv = (float2(BlendRect.xy) + float2(u * msize.x, 0.5f)) / float2(TexSizes.zw);
		float4 c = g_Blend.SampleLevel(g_Linear, uv, 0);
		return Pack(StraightRgb(c), c.a * a);
	}
	if (type == 10) // 色の置換( P0 = 置き換える色( 0〜255 )、P1 = 置き換え後の色 )
	{
		float4 c8 = round(float4(rgb, a) * 255.0f);
		if (all(c8 == P0)) return Pack(P1.rgb / 255.0f, P1.a / 255.0f);
		return raw;
	}
	if (type == 11) // バイラテラルブラー( 7x7、距離の標準偏差 3、色の標準偏差 0.1 )
	{
		float4 sum = 0.0f;
		float total = 0.0f;
		for (int y = -3; y <= 3; y++)
			for (int x = -3; x <= 3; x++)
			{
				float4 c = LoadSrc(p + int2(x, y));
				float3 d = StraightRgb(c) - rgb;
				float w = exp(-(float)(x * x + y * y) / 18.0f) * exp(-dot(d, d) / 0.02f);
				sum += float4(StraightRgb(c), c.a) * w;
				total += w;
			}
		sum /= total;
		return Pack(sum.rgb, sum.a);
	}
	if (type == 12) // 通常のαチャンネル付き画像 → 乗算済みアルファ画像
		return float4(raw.rgb * raw.a, raw.a);
	if (type == 13) // 乗算済みアルファ画像 → 通常のαチャンネル付き画像
		return float4(Unpremul(raw), raw.a);
	if (type >= 14 && type <= 17) // YUV → RGB( 14、16：YUV が1枚。15、17：Y と UV が別の画像。16、17：右側半分がα用 )
	{
		// 本家：Y は 16〜235 用の係数( 1.164、1.596、0.391、0.813、2.018 )。
		// α用は、右半分の画素も同じ式で変換して R を取り出す
		bool rra = (type == 16 || type == 17);
		bool separate = (type == 15 || type == 17);
		int2 sz = SrcSize();
		int halfW = sz.x >> 1;
		float y;
		float u;
		float v;
		float ay = 0.0f;
		float av = 0.0f;
		if (!separate)
		{
			float3 yuv = LoadSrc(p).rgb;
			y = yuv.r; u = yuv.g; v = yuv.b;
			if (rra)
			{
				float3 ayuv = LoadSrc(int2(p.x + halfW, p.y)).rgb;
				ay = ayuv.r; av = ayuv.b;
			}
		}
		else
		{
			y = LoadSrc(p).r;
			float2 msize = float2(BlendRect.zw - BlendRect.xy);
			float2 rel = (float2(p) + 0.5f) / float2(sz);              // Y 画像全体での位置( 0〜1 )
			float2 pos = float2(BlendRect.xy) + rel * msize;
			float2 vu = g_Blend.SampleLevel(g_Linear, pos / float2(TexSizes.zw), 0).rg; // UV 画像：U = R、V = G
			u = vu.x; v = vu.y;
			if (rra)
			{
				ay = LoadSrc(int2(p.x + halfW, p.y)).r;
				float2 apos = pos + float2(msize.x * 0.5f, 0.0f);       // UV 画像の右半分
				av = g_Blend.SampleLevel(g_Linear, apos / float2(TexSizes.zw), 0).g;
			}
		}
		float yy = 1.164f * (y - 0.0625f);
		float3 c = float3(yy + 1.596f * (v - 0.5f),
		                  yy - 0.391f * (u - 0.5f) - 0.813f * (v - 0.5f),
		                  yy + 2.018f * (u - 0.5f));
		float alpha = rra ? 1.164f * (ay - 0.0625f) + 1.596f * (av - 0.5f) : 1.0f;
		return float4(saturate(c), saturate(alpha));
	}
	if (type == 18 || type == 19) // バイキュービック、Lanczos-3 の拡大縮小( P0.xy = 出力の大きさ )
		return ScaleFilter(p, type == 19);
	if (type == 21) // float 型の色のスケーリング( P0 = 掛ける値、P1 = 先に引く値 )
		return (raw - P1) * P0;

	return raw;
}

float4 PSMain(VSOut input) : SV_TARGET
{
	int2 p = (int2)floor(input.pos.xy) - Extra.xy;
	if (Mode == 200) return LoadSrc(p);
	if (Mode >= 100) return DoBlend(p);
	return DoFilter(p);
}

