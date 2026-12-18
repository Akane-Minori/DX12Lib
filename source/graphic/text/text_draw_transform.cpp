// text_draw_transform.cpp : 文字列の拡大描画( DrawExtend 系 32個 )と、回転描画( DrawRota 系 12個 )と、変形描画( DrawModi 系 12個 )、Zバッファへの文字列の描画( ToZBuffer 系 36個 )

// std::min / std::max を使うので、windows.h を読む前に、min / max のマクロを無効にしておく
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

#include "text_internal.h"
#include "../image/image.h"
#include "../screen/screen.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include "../image/image_internal.h"
#include "../graphic_internal.h"
#else
// Windows 以外( 文法の確認用 )
extern unsigned int g_GraphicFrameSerial;
#endif

// ------------------------------------------------------------------------------------------------
// 文字列の拡大描画
// ------------------------------------------------------------------------------------------------

static int DrawExtendStringToFont(float XF, float YF, bool PosInt, double ExRateX, double ExRateY, const char* String, size_t Length,
	unsigned int Color, unsigned int EdgeColor, FontHandleData* Font, bool Vertical,
	bool Rotate = false, double RotCenterX = 0.0, double RotCenterY = 0.0, double RotAngle = 0.0,
	const float* ModiX = nullptr, const float* ModiY = nullptr, float ModiW = 0.0f, float ModiH = 0.0f)
{
	// 文字列の拡大描画( 本家の FontCacheStringDrawToHandleST の、DrawFlag = TRUE、ExRateValidFlag = TRUE の枝 )
	//   text_draw.cpp の DrawStringToFont と同じ流れ( キャッシュへ入れる → テクスチャへ反映 → 1文字ずつ描く )で、拡大率を掛ける。
	//   文字送りの ExRate：横書きは ExRateX、縦書きは ExRateY。改行で下がる量：横書きは × ExRateY、縦書きは × ExRateX。
	//   FontAddHeight の補正：-( FontAddHeight / 2 * ExRateY )( 整数座標は、小数以下を切り捨て。縦書きも ExRateY )。
	//   文字 1 つ：キャッシュの矩形を、各辺 1 ドット広げて( SizeX + 2、SizeY + 2 )、四角形 1 枚( DrawRectModiGraphF )で描く。縁を先に、本体を後に。
	//     横書き：x1 = tmp_x + DrawPos + ( DrawX - 1 ) * ExRateX、y1 = tmp_y + DrawPosSub + ( DrawY - 1 ) * ExRateY、
	//             x2 = x1 + ( SizeX + 2 ) * ExRateX、y2 = y1 + ( SizeY + 2 ) * ExRateY
	//     縦書き：x1 = tmp_x - DrawPosSub + ( FontHeight - ( DrawY - 1 ) ) * ExRateX、y1 = tmp_y + DrawPos + ( DrawX - 1 ) * ExRateY、
	//             x2 = x1 - ( SizeY + 2 ) * ExRateX、y2 = y1 + ( SizeX + 2 ) * ExRateY。画像を 90° 回して貼る( 左上 = ( x1, y1 )、右上 = ( x1, y2 ) )
	//   差分：縦書きの整数座標は、本家は、描画可能領域を文字の矩形へ絞って描く。こちらは、広げた矩形だけを描くので、絞らない( 同じ絵になるはず )
	//   本家の動きのまま：縦書き・float 座標・拡大描画の x1 は、DrawPosSub を「足す」( 整数座標は「引く」。87412 行 )
	const int X = (int)XF;
	const int Y = (int)YF;
	// 文字列は、フォントの文字コード形式。長さはバイト数( 本家の CL_strlen )
	const int charCodeFormat = GetFontDataCharCodeFormat(Font);
	const size_t realLength = StrLenCharCode(charCodeFormat, String);
	if (Length > realLength) Length = realLength;

	std::vector<unsigned int> codes;
	codes.reserve(Length);
	DecodeCharCode(charCodeFormat, String, (int)Length, &codes);
	const int count = (int)codes.size();

	// 1. 文字を、元のフォントのキャッシュに入れる( 本家の FontCacheStringAddToHandle )。入れられない文字は、描くときに、代替フォントを探す
	for (int i = 0; i < count; i++)
	{
		if (codes[(size_t)i] == '\n') continue;
		// 画像に置き換えた文字は、キャッシュに入れない( 本家と同じ )
		if (TextGlyph_IsImageChar(Font, codes[(size_t)i])) continue;
		FontGlyph cached;
		if (TextGlyph_Get(Font, codes[(size_t)i], &cached)) TextGlyph_MarkUsed(Font->GlyphCache, cached);
	}

	// 2. テクスチャへ反映する
	TextGlyph_Flush(Font);

	// 3. 描く
	int brightRed = 255, brightGreen = 255, brightBlue = 255;
	DrawSetting_GetBright(&brightRed, &brightGreen, &brightBlue);

	const bool drawBody = g_OnlyDrawType == 0 || g_OnlyDrawType == 1;

	// 文字送りの拡大率
	const double exRate = Vertical ? ExRateY : ExRateX;
	// 改行で下がる量( 本家の DrawPosSubAdd )
	const double lineAdd = (double)(Font->LineSpaceValid ? Font->LineSpace : Font->FontHeight - Font->FontAddHeight) * (Vertical ? ExRateX : ExRateY);

	// 描画座標の基準( 文字ごとに、使うフォントに合わせた補正を足す。本家の FontAddHeightXI / YI / XF / YF と、代替フォントのずれ )
	const int baseXI = X;
	const int baseYI = Y;

	// 回転( 本家は float で sin / cos を求める )。縦書きは、横書きと同じに並べてから、全体を 90° 余分に回す
	float rotSin = 0.0f, rotCos = 1.0f;
	if (Rotate)
	{
		const double angle = Vertical ? RotAngle + 3.14159265358979323846 / 2.0 : RotAngle;
		rotSin = std::sin((float)angle);
		rotCos = std::cos((float)angle);
	}

	double drawPos = 0.0;
	double drawPosSub = 0.0;
	for (int i = 0; i < count; i++)
	{
		const unsigned int code = codes[(size_t)i];
		// \n を無視する設定のときは、完全に飛ばす
		if (code == '\n' && g_IgnoreLFFlag) continue;

		// 描くフォントと文字の情報( 元のフォントに無い文字は、代替フォント。本家の GetFontCacheChar_Inline )
		FontHandleData* use = Font;
		int drawOffsetX = 0, drawOffsetY = 0;
		FontGlyph glyph;
		const bool found = code != '\n' && TextGlyph_Resolve(Font, code, true, &use, &drawOffsetX, &drawOffsetY, &glyph);
		if (found)
		{
			TextGlyph_MarkUsed(use->GlyphCache, glyph);
			TextGlyph_Flush(use);
		}
		// 使うフォントのもの( 本家の UseManageData )
		const int graph = use->GlyphCache->Graph;
		// 縁の絵は、キャッシュの右半分( この分だけ右 )にある
		const int edgeHalf = use->GlyphCache->CacheHalf;
		const bool drawEdge = (use->FontType & DX_FONTTYPE_EDGE) != 0 && (g_OnlyDrawType == 0 || g_OnlyDrawType == 2);
		// 描画座標( 整数座標は整数のまま、float 座標は float で足す )
		double shiftX = 0.0, shiftY = 0.0;
		TextGlyph_CharShift(Font, use, drawOffsetX, drawOffsetY, Vertical, PosInt, ExRateX, ExRateY, &shiftX, &shiftY);
		const double tmpX = PosInt ? (double)(baseXI + (int)shiftX) : (double)(XF + (float)shiftX);
		const double tmpY = PosInt ? (double)(baseYI + (int)shiftY) : (double)(YF + (float)shiftY);

		if (code == '\n')
		{
			drawPos = 0.0;
			drawPosSub += lineAdd;
		}
		else if (found)
		{
			// 空白、絵の無い文字は描かない
			if (code != ' ' && code != 0x3000 && (glyph.SizeX != 0 || glyph.SizeY != 0) && (glyph.IsImage || graph >= 0))
			{
				// 各辺を 1 ドット広げた矩形( 絵はマスの 1 ドット右下から始まるので、マスの左上がそのまま広げた矩形の左上 )
				const int srcX = glyph.GraphIndexX * use->MaxWidth;
				const int srcY = glyph.GraphIndexY * use->MaxWidth;
				// 画像に置き換えた文字は、各辺を 1 ドット広げない( 本家は、GraphHandleFlag で、-1 と +2 の補正をしない )
				const int pad = glyph.IsImage ? 0 : 1;
				const int srcW = glyph.SizeX + 2 * pad;
				const int srcH = glyph.SizeY + 2 * pad;
				// 四角形の 4 頂点( 左上、右上、右下、左下の順。画像のこの 4 隅が、この 4 点に来る )
				float qx[4], qy[4];
				if (Rotate)
				{
					// 本家の Pos1X 〜 Pos2Y。縦書きは、x に ExRateY、y に ExRateX を掛ける( 全体を後で回すため )
					const float scaleX = (float)(Vertical ? ExRateY : ExRateX);
					const float scaleY = (float)(Vertical ? ExRateX : ExRateY);
					const float centerX = (float)RotCenterX;
					const float centerY = (float)RotCenterY;
					const float p1x = ((float)drawPos / scaleX + ((float)glyph.DrawX - (float)pad) - centerX) * scaleX;
					const float p1y = ((float)drawPosSub / scaleY + ((float)glyph.DrawY - (float)pad) - centerY) * scaleY;
					const float p2x = ((float)drawPos / scaleX + ((float)glyph.DrawX - (float)pad) + ((float)glyph.SizeX + 2.0f * (float)pad) - centerX) * scaleX;
					const float p2y = ((float)drawPosSub / scaleY + ((float)glyph.DrawY - (float)pad) + ((float)glyph.SizeY + 2.0f * (float)pad) - centerY) * scaleY;
					const float tx = (float)tmpX;
					const float ty = (float)tmpY;
					const float px[4] = { p1x, p2x, p2x, p1x };
					const float py[4] = { p1y, p1y, p2y, p2y };
					for (int k = 0; k < 4; k++)
					{
						qx[k] = px[k] * rotCos - py[k] * rotSin + tx;
						qy[k] = px[k] * rotSin + py[k] * rotCos + ty;
					}
				}
				else if (Vertical)
				{
					const double sub = PosInt ? -drawPosSub : drawPosSub;
					const float x1 = (float)(tmpX + sub + (double)(use->FontHeight - (glyph.DrawY - pad)) * ExRateX);
					const float y1 = (float)(tmpY + drawPos + (double)(glyph.DrawX - pad) * ExRateY);
					const float x2 = (float)((double)x1 - (double)srcH * ExRateX);
					const float y2 = (float)((double)y1 + (double)srcW * ExRateY);
					// 画像を 90° 回して貼る( 左上 = ( x1, y1 )、右上 = ( x1, y2 ) )
					qx[0] = x1; qy[0] = y1;
					qx[1] = x1; qy[1] = y2;
					qx[2] = x2; qy[2] = y2;
					qx[3] = x2; qy[3] = y1;
				}
				else
				{
					const float x1 = (float)(tmpX + drawPos + (double)(glyph.DrawX - pad) * ExRateX);
					const float y1 = (float)(tmpY + drawPosSub + (double)(glyph.DrawY - pad) * ExRateY);
					const float x2 = (float)((double)x1 + (double)srcW * ExRateX);
					const float y2 = (float)((double)y1 + (double)srcH * ExRateY);
					qx[0] = x1; qy[0] = y1;
					qx[1] = x2; qy[1] = y1;
					qx[2] = x2; qy[2] = y2;
					qx[3] = x1; qy[3] = y2;
				}

				// 変形描画：文字列全体の矩形( 0, 0 )-( ModiW, ModiH )を、指定の 4 点( 左上、右上、右下、左下 )へ写す( 双一次補間 )
				if (ModiX != nullptr)
				{
					for (int k = 0; k < 4; k++)
					{
						const float u = qx[k] / ModiW;
						const float v = qy[k] / ModiH;
						const float topX = ModiX[0] + (ModiX[1] - ModiX[0]) * u;
						const float topY = ModiY[0] + (ModiY[1] - ModiY[0]) * u;
						const float bottomX = ModiX[3] + (ModiX[2] - ModiX[3]) * u;
						const float bottomY = ModiY[3] + (ModiY[2] - ModiY[3]) * u;
						qx[k] = topX + (bottomX - topX) * v;
						qy[k] = topY + (bottomY - topY) * v;
					}
				}

				// 縁を先に、本体を後に描く
				for (int pass = 0; pass < 2; pass++)
				{
					const bool edgePass = pass == 0;
					if (edgePass ? !drawEdge : !drawBody) continue;
					const unsigned int color = edgePass ? EdgeColor : Color;
					SetDrawBright((int)((color >> 16) & 0xFF), (int)((color >> 8) & 0xFF), (int)(color & 0xFF));
					if (glyph.IsImage)
					{
						// 画像に置き換えた文字：縁は無し。画像全体を、4 点へ貼る
						if (!edgePass) DrawModiGraphF(qx[0], qy[0], qx[1], qy[1], qx[2], qy[2], qx[3], qy[3], glyph.GraphHandle, TRUE);
						continue;
					}
					const int left = edgePass ? srcX + edgeHalf : srcX;
					DrawRectModiGraphF(qx[0], qy[0], qx[1], qy[1], qx[2], qy[2], qx[3], qy[3], left, srcY, srcW, srcH, graph, TRUE);
				}
			}
			drawPos += (double)(glyph.AddX + use->Space) * exRate;
		}
		else
		{
			drawPos += (double)use->Space * exRate;
		}

		// カーニング( 次の文字があるときだけ )
		// 画像に置き換えた文字には、カーニングは無い
		if (use->KerningPairNum > 0 && !(found && glyph.IsImage) && i < count - 1)
		{
			drawPos += (double)FindKerning(use, code, codes[(size_t)i + 1]) * exRate;
		}
	}

	// 4. 描画輝度を戻す
	SetDrawBright(brightRed, brightGreen, brightBlue);
	return 0;
}

// 本家の DrawExtendStringToHandle_WCHAR_T：文字列が無い、空、長さ 0 なら 0( フォントの確認より前 )。フォントが無効なら -1
static int DrawExtendCoreF(float X, float Y, bool PosInt, double ExRateX, double ExRateY, const char* String, size_t Length,
	unsigned int Color, int FontHandle, unsigned int EdgeColor, bool Vertical,
	bool Rotate = false, double RotCenterX = 0.0, double RotCenterY = 0.0, double RotAngle = 0.0)
{
	if (String == nullptr || String[0] == '\0' || Length == 0) return 0;
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	return DrawExtendStringToFont(X, Y, PosInt, ExRateX, ExRateY, String, Length, Color, EdgeColor, font, Vertical, Rotate, RotCenterX, RotCenterY, RotAngle);
}

// 整数座標版
static int DrawExtendCore(int X, int Y, double ExRateX, double ExRateY, const char* String, size_t Length,
	unsigned int Color, int FontHandle, unsigned int EdgeColor, bool Vertical,
	bool Rotate = false, double RotCenterX = 0.0, double RotCenterY = 0.0, double RotAngle = 0.0)
{
	return DrawExtendCoreF((float)X, (float)Y, true, ExRateX, ExRateY, String, Length, Color, FontHandle, EdgeColor, Vertical, Rotate, RotCenterX, RotCenterY, RotAngle);
}

// 変形描画の中継：文字列の大きさ( 文字情報の、位置 + 大きさ の最大 )の矩形を、指定の 4 点へ写して描く
//   本家( DrawModiStringHardware )は、文字列を一時画面に普通に描いてから、その画像を DrawModiGraph で 4 点へ貼る。
//   差分：このライブラリには、一時画面に描くためのコピー合成( DX_BLENDMODE_SRCCOLOR )が無く、アンチエイリアスの縁が暗くなる。
//         そこで、一時画面を使わずに、文字 1 つの四角形の 4 頂点を、4 点へ写して、直接描く( 平行四辺形なら、同じ絵 )。
//         矩形の外にはみ出す縁は、本家は切るが、こちらは切らない。
static int DrawModiCoreF(float X1, float Y1, float X2, float Y2, float X3, float Y3, float X4, float Y4, const char* String, size_t Length,
	unsigned int Color, int FontHandle, unsigned int EdgeColor, bool Vertical)
{
	if (String == nullptr || String[0] == '\0' || Length == 0) return 0;
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;

	// 文字列の大きさ
	const int charNum = GetDrawStringCharInfoToHandle(nullptr, 0, String, (int)Length, FontHandle, Vertical ? TRUE : FALSE);
	if (charNum <= 0) return -1;
	std::vector<DRAWCHARINFO> info((size_t)charNum);
	GetDrawStringCharInfoToHandle(info.data(), info.size(), String, (int)Length, FontHandle, Vertical ? TRUE : FALSE);
	int width = 0, height = 0;
	for (int i = 0; i < charNum; i++)
	{
		const int right = (int)(info[(size_t)i].DrawX + info[(size_t)i].SizeX);
		const int bottom = (int)(info[(size_t)i].DrawY + info[(size_t)i].SizeY);
		if (width < right) width = right;
		if (height < bottom) height = bottom;
	}
	if (width <= 0 || height <= 0) return -1;

	const float px[4] = { X1, X2, X3, X4 };
	const float py[4] = { Y1, Y2, Y3, Y4 };
	return DrawExtendStringToFont(0.0f, 0.0f, true, 1.0, 1.0, String, Length, Color, EdgeColor, font, Vertical,
		false, 0.0, 0.0, 0.0, px, py, (float)width, (float)height);
}

// 書式を文字列にする( 本家は 2048 要素の配列に vsnprintf する )
#define EXTEND_FORMAT_TO_BUFFER(Buffer, FormatString) \
	char Buffer[2048]; \
	{ \
		va_list vaList; \
		va_start(vaList, FormatString); \
		FormatToBuffer(Buffer, sizeof(Buffer), FormatString, vaList); \
		va_end(vaList); \
	}

// ------------------------------------------------------------------------------------------------
// 既定のフォント、整数座標
// ------------------------------------------------------------------------------------------------
int DrawExtendString(int x, int y, double ExRateX, double ExRateY, const char* String, unsigned int Color, unsigned int EdgeColor)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawExtendVString(int x, int y, double ExRateX, double ExRateY, const char* String, unsigned int Color, unsigned int EdgeColor)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

int DrawExtendNString(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawExtendNVString(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

int DrawExtendFormatString(int x, int y, double ExRateX, double ExRateY, unsigned int Color, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCore(x, y, ExRateX, ExRateY, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, 0, false);
}

int DrawExtendFormatVString(int x, int y, double ExRateX, double ExRateY, unsigned int Color, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCore(x, y, ExRateX, ExRateY, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, 0, true);
}

int DrawExtendFormatString2(int x, int y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCore(x, y, ExRateX, ExRateY, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawExtendFormatVString2(int x, int y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCore(x, y, ExRateX, ExRateY, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

// ------------------------------------------------------------------------------------------------
// 既定のフォント、float 座標
// ------------------------------------------------------------------------------------------------
int DrawExtendStringF(float x, float y, double ExRateX, double ExRateY, const char* String, unsigned int Color, unsigned int EdgeColor)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawExtendVStringF(float x, float y, double ExRateX, double ExRateY, const char* String, unsigned int Color, unsigned int EdgeColor)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

int DrawExtendNStringF(float x, float y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawExtendNVStringF(float x, float y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

int DrawExtendFormatStringF(float x, float y, double ExRateX, double ExRateY, unsigned int Color, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, 0, false);
}

int DrawExtendFormatVStringF(float x, float y, double ExRateX, double ExRateY, unsigned int Color, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, 0, true);
}

int DrawExtendFormatString2F(float x, float y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawExtendFormatVString2F(float x, float y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

// ------------------------------------------------------------------------------------------------
// フォントハンドル指定、整数座標
// ------------------------------------------------------------------------------------------------
int DrawExtendStringToHandle(int x, int y, double ExRateX, double ExRateY, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawExtendVStringToHandle(int x, int y, double ExRateX, double ExRateY, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, (size_t)-1, Color, FontHandle, EdgeColor, true);
}

int DrawExtendNStringToHandle(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, StringLength, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawExtendNVStringToHandle(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, StringLength, Color, FontHandle, EdgeColor, true);
}

int DrawExtendFormatStringToHandle(int x, int y, double ExRateX, double ExRateY, unsigned int Color, int FontHandle, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCore(x, y, ExRateX, ExRateY, buffer, (size_t)-1, Color, FontHandle, 0, false);
}

int DrawExtendFormatVStringToHandle(int x, int y, double ExRateX, double ExRateY, unsigned int Color, int FontHandle, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCore(x, y, ExRateX, ExRateY, buffer, (size_t)-1, Color, FontHandle, 0, true);
}

int DrawExtendFormatString2ToHandle(int x, int y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCore(x, y, ExRateX, ExRateY, buffer, (size_t)-1, Color, FontHandle, EdgeColor, false);
}

int DrawExtendFormatVString2ToHandle(int x, int y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCore(x, y, ExRateX, ExRateY, buffer, (size_t)-1, Color, FontHandle, EdgeColor, true);
}

// ------------------------------------------------------------------------------------------------
// フォントハンドル指定、float 座標
// ------------------------------------------------------------------------------------------------
int DrawExtendStringFToHandle(float x, float y, double ExRateX, double ExRateY, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawExtendVStringFToHandle(float x, float y, double ExRateX, double ExRateY, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, (size_t)-1, Color, FontHandle, EdgeColor, true);
}

int DrawExtendNStringFToHandle(float x, float y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, StringLength, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawExtendNVStringFToHandle(float x, float y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, StringLength, Color, FontHandle, EdgeColor, true);
}

int DrawExtendFormatStringFToHandle(float x, float y, double ExRateX, double ExRateY, unsigned int Color, int FontHandle, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, buffer, (size_t)-1, Color, FontHandle, 0, false);
}

int DrawExtendFormatVStringFToHandle(float x, float y, double ExRateX, double ExRateY, unsigned int Color, int FontHandle, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, buffer, (size_t)-1, Color, FontHandle, 0, true);
}

int DrawExtendFormatString2FToHandle(float x, float y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, buffer, (size_t)-1, Color, FontHandle, EdgeColor, false);
}

int DrawExtendFormatVString2FToHandle(float x, float y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, buffer, (size_t)-1, Color, FontHandle, EdgeColor, true);
}

// ------------------------------------------------------------------------------------------------
// 回転描画( DrawRota 系 )
// ------------------------------------------------------------------------------------------------
int DrawRotaString(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* String)
{
	// 回転描画( DrawRota 系 12個 )：拡大率と、回転の中心( 文字列の左上からの、拡大前の位置 )、角度( ラジアン )を指定する
	//   縁の色、縦書きの指定を持つ。縦書きは、横書きと同じに並べてから、全体を、さらに 90° 回す( 本家の RotAngle += DX_PI / 2 )
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaNString(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaFormatString(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCore(x, y, ExRateX, ExRateY, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaStringToHandle(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaNStringToHandle(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength)
{
	return DrawExtendCore(x, y, ExRateX, ExRateY, String, StringLength, Color, FontHandle, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaFormatStringToHandle(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCore(x, y, ExRateX, ExRateY, buffer, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaStringF(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* String)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaNStringF(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaFormatStringF(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaStringFToHandle(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaNStringFToHandle(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength)
{
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, String, StringLength, Color, FontHandle, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

int DrawRotaFormatStringFToHandle(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawExtendCoreF(x, y, false, ExRateX, ExRateY, buffer, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0, true, RotCenterX, RotCenterY, RotAngle);
}

// ------------------------------------------------------------------------------------------------
// 変形描画( DrawModi 系 12個 )：文字列全体を、4 点( 左上、右上、右下、左下の順 )の四角形へ変形して描く
// ------------------------------------------------------------------------------------------------
int DrawModiString(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* String)
{
	return DrawModiCoreF((float)x1, (float)y1, (float)x2, (float)y2, (float)x3, (float)y3, (float)x4, (float)y4, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0);
}

int DrawModiNString(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength)
{
	return DrawModiCoreF((float)x1, (float)y1, (float)x2, (float)y2, (float)x3, (float)y3, (float)x4, (float)y4, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0);
}

int DrawModiFormatString(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawModiCoreF((float)x1, (float)y1, (float)x2, (float)y2, (float)x3, (float)y3, (float)x4, (float)y4, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0);
}

int DrawModiStringToHandle(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String)
{
	return DrawModiCoreF((float)x1, (float)y1, (float)x2, (float)y2, (float)x3, (float)y3, (float)x4, (float)y4, String, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawModiNStringToHandle(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength)
{
	return DrawModiCoreF((float)x1, (float)y1, (float)x2, (float)y2, (float)x3, (float)y3, (float)x4, (float)y4, String, StringLength, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawModiFormatStringToHandle(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawModiCoreF((float)x1, (float)y1, (float)x2, (float)y2, (float)x3, (float)y3, (float)x4, (float)y4, buffer, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawModiStringF(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* String)
{
	return DrawModiCoreF(x1, y1, x2, y2, x3, y3, x4, y4, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0);
}

int DrawModiNStringF(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength)
{
	return DrawModiCoreF(x1, y1, x2, y2, x3, y3, x4, y4, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0);
}

int DrawModiFormatStringF(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawModiCoreF(x1, y1, x2, y2, x3, y3, x4, y4, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, VerticalFlag != 0);
}

int DrawModiStringFToHandle(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String)
{
	return DrawModiCoreF(x1, y1, x2, y2, x3, y3, x4, y4, String, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawModiNStringFToHandle(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength)
{
	return DrawModiCoreF(x1, y1, x2, y2, x3, y3, x4, y4, String, StringLength, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawModiFormatStringFToHandle(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	return DrawModiCoreF(x1, y1, x2, y2, x3, y3, x4, y4, buffer, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

// ------------------------------------------------------------------------------------------------
// Zバッファへ文字列を描く( ToZBuffer 系 )
// ------------------------------------------------------------------------------------------------

int DrawStringToZBuffer(int x, int y, const char* String, int WriteZMode)
{
	// Zバッファへ文字列を描く( ToZBuffer 系 36 個 )。本家と同じ：設定を切り替えて( DrawZBuffer_Pre )、白( 縁は黒、書式指定版は 0 )で通常の文字描画を呼び、設定を戻す( DrawZBuffer_Post )。戻り値は常に 0
	//   設定の切り替えは、図形、画像の ToZBuffer と同じ( DrawSetting_ZBufferDrawBegin / End )
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawString(x, y, String, GetColor(255, 255, 255), GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawNStringToZBuffer(int x, int y, const char* String, size_t StringLength, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawNString(x, y, String, StringLength, GetColor(255, 255, 255), GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawVStringToZBuffer(int x, int y, const char* String, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawVString(x, y, String, GetColor(255, 255, 255), GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawNVStringToZBuffer(int x, int y, const char* String, size_t StringLength, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawNVString(x, y, String, StringLength, GetColor(255, 255, 255), GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawFormatStringToZBuffer(int x, int y, int WriteZMode, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawString(x, y, buffer, GetColor(255, 255, 255), 0);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawFormatVStringToZBuffer(int x, int y, int WriteZMode, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawVString(x, y, buffer, GetColor(255, 255, 255), 0);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendStringToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendString(x, y, ExRateX, ExRateY, String, GetColor(255, 255, 255), GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendNStringToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendNString(x, y, ExRateX, ExRateY, String, StringLength, GetColor(255, 255, 255), GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendVStringToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendVString(x, y, ExRateX, ExRateY, String, GetColor(255, 255, 255), GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendNVStringToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendNVString(x, y, ExRateX, ExRateY, String, StringLength, GetColor(255, 255, 255), GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendFormatStringToZBuffer(int x, int y, double ExRateX, double ExRateY, int WriteZMode, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendString(x, y, ExRateX, ExRateY, buffer, GetColor(255, 255, 255), 0);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendFormatVStringToZBuffer(int x, int y, double ExRateX, double ExRateY, int WriteZMode, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendVString(x, y, ExRateX, ExRateY, buffer, GetColor(255, 255, 255), 0);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaStringToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int WriteZMode, int VerticalFlag, const char* String)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaString(x, y, ExRateX, ExRateY, RotCenterX, RotCenterY, RotAngle, GetColor(255, 255, 255), GetColor(0, 0, 0), VerticalFlag, String);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaNStringToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int WriteZMode, int VerticalFlag, const char* String, size_t StringLength)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaNString(x, y, ExRateX, ExRateY, RotCenterX, RotCenterY, RotAngle, GetColor(255, 255, 255), GetColor(0, 0, 0), VerticalFlag, String, StringLength);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaFormatStringToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int WriteZMode, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaString(x, y, ExRateX, ExRateY, RotCenterX, RotCenterY, RotAngle, GetColor(255, 255, 255), GetColor(0, 0, 0), VerticalFlag, buffer);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawModiStringToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int WriteZMode, int VerticalFlag, const char* String)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawModiString(x1, y1, x2, y2, x3, y3, x4, y4, GetColor(255, 255, 255), GetColor(0, 0, 0), VerticalFlag, String);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawModiNStringToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int WriteZMode, int VerticalFlag, const char* String, size_t StringLength)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawModiNString(x1, y1, x2, y2, x3, y3, x4, y4, GetColor(255, 255, 255), GetColor(0, 0, 0), VerticalFlag, String, StringLength);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawModiFormatStringToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int WriteZMode, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawModiString(x1, y1, x2, y2, x3, y3, x4, y4, GetColor(255, 255, 255), GetColor(0, 0, 0), VerticalFlag, buffer);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawStringToHandleToZBuffer(int x, int y, const char* String, int FontHandle, int WriteZMode, int VerticalFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawStringToHandle(x, y, String, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0), VerticalFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawNStringToHandleToZBuffer(int x, int y, const char* String, size_t StringLength, int FontHandle, int WriteZMode, int VerticalFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawNStringToHandle(x, y, String, StringLength, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0), VerticalFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawVStringToHandleToZBuffer(int x, int y, const char* String, int FontHandle, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawVStringToHandle(x, y, String, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawNVStringToHandleToZBuffer(int x, int y, const char* String, size_t StringLength, int FontHandle, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawNVStringToHandle(x, y, String, StringLength, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawFormatStringToHandleToZBuffer(int x, int y, int FontHandle, int WriteZMode, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawStringToHandle(x, y, buffer, GetColor(255, 255, 255), FontHandle, 0, FALSE);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawFormatVStringToHandleToZBuffer(int x, int y, int FontHandle, int WriteZMode, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawVStringToHandle(x, y, buffer, GetColor(255, 255, 255), FontHandle, 0);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, int FontHandle, int WriteZMode, int VerticalFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendStringToHandle(x, y, ExRateX, ExRateY, String, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0), VerticalFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendNStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, int FontHandle, int WriteZMode, int VerticalFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendNStringToHandle(x, y, ExRateX, ExRateY, String, StringLength, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0), VerticalFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendVStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, int FontHandle, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendVStringToHandle(x, y, ExRateX, ExRateY, String, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendNVStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, int FontHandle, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendNVStringToHandle(x, y, ExRateX, ExRateY, String, StringLength, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0));
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendFormatStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, int FontHandle, int WriteZMode, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendStringToHandle(x, y, ExRateX, ExRateY, buffer, GetColor(255, 255, 255), FontHandle, 0, FALSE);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendFormatVStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, int FontHandle, int WriteZMode, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendVStringToHandle(x, y, ExRateX, ExRateY, buffer, GetColor(255, 255, 255), FontHandle, 0);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int FontHandle, int WriteZMode, int VerticalFlag, const char* String)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaStringToHandle(x, y, ExRateX, ExRateY, RotCenterX, RotCenterY, RotAngle, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0), VerticalFlag, String);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaNStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int FontHandle, int WriteZMode, int VerticalFlag, const char* String, size_t StringLength)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaNStringToHandle(x, y, ExRateX, ExRateY, RotCenterX, RotCenterY, RotAngle, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0), VerticalFlag, String, StringLength);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaFormatStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int FontHandle, int WriteZMode, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaStringToHandle(x, y, ExRateX, ExRateY, RotCenterX, RotCenterY, RotAngle, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0), VerticalFlag, buffer);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawModiStringToHandleToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int FontHandle, int WriteZMode, int VerticalFlag, const char* String)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawModiStringToHandle(x1, y1, x2, y2, x3, y3, x4, y4, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0), VerticalFlag, String);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawModiNStringToHandleToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int FontHandle, int WriteZMode, int VerticalFlag, const char* String, size_t StringLength)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawModiNStringToHandle(x1, y1, x2, y2, x3, y3, x4, y4, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0), VerticalFlag, String, StringLength);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawModiFormatStringToHandleToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int FontHandle, int WriteZMode, int VerticalFlag, const char* FormatString, ...)
{
	EXTEND_FORMAT_TO_BUFFER(buffer, FormatString)
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawModiStringToHandle(x1, y1, x2, y2, x3, y3, x4, y4, GetColor(255, 255, 255), FontHandle, GetColor(0, 0, 0), VerticalFlag, buffer);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

#undef EXTEND_FORMAT_TO_BUFFER

