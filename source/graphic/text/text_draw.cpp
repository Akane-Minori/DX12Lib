// text_draw.cpp : 文字列の描画( 通常、float 座標版、長さ指定、縁の色つきの書式指定、描画可能領域で折り返す DrawObtains 系 )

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
#include "../primitive/primitive.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include "../image/image_internal.h"
#include "../graphic_internal.h"
#include "../mask/mask_internal.h"
#else
// Windows 以外( 文法の確認用 )
extern unsigned int g_GraphicFrameSerial;
const unsigned char* GraphicMask_GetBuffer(int* Pitch, int* SizeX, int* SizeY);
unsigned char* GraphicMask_BeginDirectWrite(int* Pitch, int* SizeX, int* SizeY);
void GraphicMask_EndDirectWrite(int Left, int Top, int Right, int Bottom);
#endif

// ------------------------------------------------------------------------------------------------
// 文字列の描画( 縁なし、横書き、等倍 )
// ------------------------------------------------------------------------------------------------

// DrawStringToFont で、元のフォントのキャッシュに入れた文字の情報( Got が偽なら、描くときに TextGlyph_Resolve で探す )
struct PreCachedGlyph
{
	bool Got;
	FontGlyph Glyph;
};

// PosInt が真なら整数座標( 本家の PosIntFlag = TRUE )、偽なら float 座標で描く
static int DrawStringToFont(float XF, float YF, bool PosInt, const char* String, size_t Length, unsigned int Color, unsigned int EdgeColor, FontHandleData* Font, bool Vertical)
{
	// 文字列の描画( 本家の FontCacheStringDrawToHandleST の、DrawFlag = TRUE の枝。縁なし、横書き、等倍 )
	//   1. 文字をキャッシュに入れる( 本家の FontCacheStringAddToHandle )。描く文字のマスは、「今のフレームで使った」印を付ける
	//   2. キャッシュの変更を、テクスチャへ反映する
	//   3. 描画輝度( SetDrawBright )を文字色にして、1文字ずつ、キャッシュの矩形を DrawRectGraph で描く( 本家と同じ )。
	//      キャッシュの絵は RGB が白( 乗算済みαでないとき )なので、輝度を掛けると文字色になる
	//   4. 描画輝度を元に戻す
	//   縁つき・縮小方式のフォントは、文字の絵がまだ無い( SizeX = SizeY = 0 )ので、何も描かれない
	//   縁つき( 通常 )は、縁を EdgeColor で先に、本体を Color で重ねて描く
	//   縦書き( 本家の VerticalFlag、整数座標、等倍 )：1文字ずつ、キャッシュのテクスチャ全体を 90° 回した四角形( DrawModiGraphF )で描き、
	//     SetDrawArea で、その文字の矩形( 左右に 1 ドット余分 )だけに絞る。矩形は、元の描画可能領域との共通部分。
	//     文字 ( i, j ) は、画面の ( DrawX - j - 1, DrawY + i ) へ行く( DrawX = x - DrawPosSub + FontHeight - 文字の DrawY、DrawY = y + DrawPos + 文字の DrawX )。
	//     縁は、本家は右半分の派生画像を使うが、こちらは、同じテクスチャを edgeHalf だけずらして描く( 絵は同じ。矩形で絞るため )。
	//     改行は DrawPosSub を進める( 画面では、左へ )。送り幅・カーニングは、横書きと同じ
	const int X = (int)XF;
	const int Y = (int)YF;
	// 文字列は、フォントの文字コード形式。長さはバイト数( 本家の CL_strlen )
	const int charCodeFormat = GetFontDataCharCodeFormat(Font);
	const size_t realLength = StrLenCharCode(charCodeFormat, String);
	if (Length > realLength) Length = realLength;

	// 呼ぶたびに確保しないよう、使い回す( この関数の中から、この関数は呼ばれない )
	static thread_local std::vector<unsigned int> codes;
	static thread_local std::vector<PreCachedGlyph> pre;
	codes.clear();
	DecodeCharCode(charCodeFormat, String, (int)Length, &codes);
	const int count = (int)codes.size();
	pre.resize((size_t)count);

	// 1. 文字を、元のフォントのキャッシュに入れる( 本家の FontCacheStringAddToHandle )。入れられない文字は、描くときに、代替フォントを探す
	//    入れられた文字の情報は pre に残し、描くときに、もう一度探さない( キャッシュのマスは、今のフレームで使った印が付くので、描くまで動かない )
	for (int i = 0; i < count; i++)
	{
		pre[(size_t)i].Got = false;
		if (codes[(size_t)i] == '\n') continue;
		// 画像に置き換えた文字は、キャッシュに入れない( 本家と同じ )
		if (TextGlyph_IsImageChar(Font, codes[(size_t)i])) continue;
		if (TextGlyph_Get(Font, codes[(size_t)i], &pre[(size_t)i].Glyph))
		{
			TextGlyph_MarkUsed(Font->GlyphCache, pre[(size_t)i].Glyph);
			pre[(size_t)i].Got = true;
		}
	}

	// 2. テクスチャへ反映する
	TextGlyph_Flush(Font);

	// 3. 描く。文字色を、描画輝度にする
	int brightRed = 255, brightGreen = 255, brightBlue = 255;
	DrawSetting_GetBright(&brightRed, &brightGreen, &brightBlue);
	// 縁なしのフォントは、最初に文字色にしておく。縁つきは、文字ごとに、縁の色、文字色の順に切り替える( 本家と同じ )
	const bool edgeFont = (Font->FontType & DX_FONTTYPE_EDGE) != 0;
	if (!edgeFont) SetDrawBright((int)((Color >> 16) & 0xFF), (int)((Color >> 8) & 0xFF), (int)(Color & 0xFF));

	// 改行で下がる量( 本家の DrawPosSubAdd )
	const int lineAdd = Font->LineSpaceValid ? Font->LineSpace : Font->FontHeight - Font->FontAddHeight;
	// 本体を描くか( 本家の OnlyType )
	const bool drawBody = g_OnlyDrawType == 0 || g_OnlyDrawType == 1;
	// 縦書き：元の描画可能領域( 描画先全体のままなら areaFull )
	RECT origArea = { 0, 0, 0, 0 };
	bool areaFull = true;
	if (Vertical) areaFull = !DrawSetting_GetDrawArea(&origArea);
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
		bool found;
		if (pre[(size_t)i].Got)
		{
			// 1 で、元のフォントのキャッシュに入れた文字( TextGlyph_Resolve が最初に試す結果と同じ。印も、反映も、済んでいる )
			glyph = pre[(size_t)i].Glyph;
			found = true;
		}
		else
		{
			found = code != '\n' && TextGlyph_Resolve(Font, code, true, &use, &drawOffsetX, &drawOffsetY, &glyph);
			if (found)
			{
				TextGlyph_MarkUsed(use->GlyphCache, glyph);
				TextGlyph_Flush(use);
			}
		}
		// 使うフォントのもの( 本家の UseManageData )
		const int graph = use->GlyphCache->Graph;
		// 縁の絵は、キャッシュの右半分( この分だけ右 )にある
		const int edgeHalf = use->GlyphCache->CacheHalf;
		const bool drawEdge = (use->FontType & DX_FONTTYPE_EDGE) != 0 && (g_OnlyDrawType == 0 || g_OnlyDrawType == 2);
		double shiftX = 0.0, shiftY = 0.0;
		TextGlyph_CharShift(Font, use, drawOffsetX, drawOffsetY, Vertical, PosInt, 1.0, 1.0, &shiftX, &shiftY);
		const int offsetX = (int)shiftX;
		const int offsetY = (int)shiftY;
		// 縦書き：キャッシュのテクスチャの大きさ
		int graphW = 0, graphH = 0;
		if (Vertical && found && graph >= 0) GetGraphSize(graph, &graphW, &graphH);

		if (code == '\n')
		{
			drawPos = 0.0;
			drawPosSub += lineAdd;
		}
		else if (found)
		{
			// 空白、絵の無い文字は描かない
			// 画像に置き換えた文字の、整数座標
			const int destXImg = X + offsetX + (int)drawPos + glyph.DrawX;
			const int destYImg = Y + offsetY + (int)drawPosSub + glyph.DrawY;
			const bool drawable = code != ' ' && code != 0x3000 && (glyph.SizeX != 0 || glyph.SizeY != 0);
			if (drawable && glyph.IsImage)
			{
				// 画像に置き換えた文字：画像全体を、そのまま描く( 本家の GraphHandleFlag。縁は描かない。キャッシュのような 1 ドットの余白も無い )
				if (drawBody)
				{
					SetDrawBright((int)((Color >> 16) & 0xFF), (int)((Color >> 8) & 0xFF), (int)(Color & 0xFF));
					if (Vertical)
					{
						// 縦書き：画像を 90° 回して貼る
						const float posSub = PosInt ? (float)(int)drawPosSub : (float)drawPosSub;
						const float posAdv = PosInt ? (float)(int)drawPos : (float)drawPos;
						const float x1 = XF + (float)offsetX - posSub + (float)use->FontHeight - (float)glyph.DrawY;
						const float y1 = YF + (float)offsetY + posAdv + (float)glyph.DrawX;
						const float x2 = x1 - (float)glyph.SizeY;
						const float y2 = y1 + (float)glyph.SizeX;
						DrawModiGraphF(x1, y1, x1, y2, x2, y2, x2, y1, glyph.GraphHandle, TRUE);
					}
					else if (!PosInt)
					{
						DrawGraphF(XF + (float)offsetX + (float)drawPos + (float)glyph.DrawX, YF + (float)offsetY + (float)drawPosSub + (float)glyph.DrawY, glyph.GraphHandle, TRUE);
					}
					else
					{
						DrawGraph(destXImg, destYImg, glyph.GraphHandle, TRUE);
					}
				}
			}
			else if (drawable && graph >= 0)
			{
				const int srcX = glyph.GraphIndexX * use->MaxWidth + 1;
				const int srcY = glyph.GraphIndexY * use->MaxWidth + 1;
				const int destX = X + offsetX + (int)drawPos + glyph.DrawX;
				const int destY = Y + offsetY + (int)drawPosSub + glyph.DrawY;
				if (Vertical)
				{
					// 縦書き( 整数座標でも float 座標でも同じ式。整数座標のときは、整数版と同じ値になる )
					const float posSub = PosInt ? (float)(int)drawPosSub : (float)drawPosSub;
					const float posAdv = PosInt ? (float)(int)drawPos : (float)drawPos;
					const float drawX = XF + (float)offsetX - posSub + (float)use->FontHeight - (float)glyph.DrawY;
					const float drawY = YF + (float)offsetY + posAdv + (float)glyph.DrawX;
					const float x1 = drawX + (float)srcY;
					const float y1 = drawY - (float)srcX;
					const float x2 = drawX + (float)srcY - (float)graphH;
					const float y2 = drawY - (float)srcX + (float)graphW;

					// 描く矩形( 元の描画可能領域との共通部分 )。float 座標のときは、小数部が入る分だけ外側へ広げる
					RECT area = { (LONG)std::floor(drawX - (float)glyph.SizeY - 1.0f), (LONG)std::floor(drawY),
						(LONG)std::ceil(drawX + 1.0f), (LONG)std::ceil(drawY + (float)glyph.SizeX) };
					if (!areaFull)
					{
						area.left = (std::max)(area.left, origArea.left);
						area.top = (std::max)(area.top, origArea.top);
						area.right = (std::min)(area.right, origArea.right);
						area.bottom = (std::min)(area.bottom, origArea.bottom);
					}
					if (area.right > area.left && area.bottom > area.top)
					{
						SetDrawArea((int)area.left, (int)area.top, (int)area.right, (int)area.bottom);
						if (drawEdge)
						{
							// 縁を先に描く( 右半分の絵が矩形に来るように、edgeHalf だけずらす )
							SetDrawBright((int)((EdgeColor >> 16) & 0xFF), (int)((EdgeColor >> 8) & 0xFF), (int)(EdgeColor & 0xFF));
							DrawModiGraphF(x1, y1 - (float)edgeHalf, x1, y2 - (float)edgeHalf, x2, y2 - (float)edgeHalf, x2, y1 - (float)edgeHalf, graph, TRUE);
							SetDrawBright((int)((Color >> 16) & 0xFF), (int)((Color >> 8) & 0xFF), (int)(Color & 0xFF));
						}
						if (drawBody) DrawModiGraphF(x1, y1, x1, y2, x2, y2, x2, y1, graph, TRUE);
						if (areaFull) DrawSetting_ResetDrawArea();
						else SetDrawArea((int)origArea.left, (int)origArea.top, (int)origArea.right, (int)origArea.bottom);
					}
				}
				else if (!PosInt)
				{
					// 横書き( float 座標 )。位置は切り捨てず、float のまま描く
					const float destXf = XF + (float)offsetX + (float)drawPos + (float)glyph.DrawX;
					const float destYf = YF + (float)offsetY + (float)drawPosSub + (float)glyph.DrawY;
					if (drawEdge)
					{
						// 縁を先に描く
						SetDrawBright((int)((EdgeColor >> 16) & 0xFF), (int)((EdgeColor >> 8) & 0xFF), (int)(EdgeColor & 0xFF));
						DrawRectGraphF(destXf, destYf, srcX + edgeHalf, srcY, glyph.SizeX, glyph.SizeY, graph, TRUE, FALSE, FALSE);
						SetDrawBright((int)((Color >> 16) & 0xFF), (int)((Color >> 8) & 0xFF), (int)(Color & 0xFF));
					}
					if (drawBody) DrawRectGraphF(destXf, destYf, srcX, srcY, glyph.SizeX, glyph.SizeY, graph, TRUE, FALSE, FALSE);
				}
				else
				{
					if (drawEdge)
					{
						// 縁を先に描く
						SetDrawBright((int)((EdgeColor >> 16) & 0xFF), (int)((EdgeColor >> 8) & 0xFF), (int)(EdgeColor & 0xFF));
						DrawRectGraph(destX, destY, srcX + edgeHalf, srcY, glyph.SizeX, glyph.SizeY, graph, TRUE, FALSE, FALSE);
						SetDrawBright((int)((Color >> 16) & 0xFF), (int)((Color >> 8) & 0xFF), (int)(Color & 0xFF));
					}
					if (drawBody) DrawRectGraph(destX, destY, srcX, srcY, glyph.SizeX, glyph.SizeY, graph, TRUE, FALSE, FALSE);
				}
			}
			drawPos += glyph.AddX + use->Space;
		}
		else
		{
			drawPos += use->Space;
		}

		// カーニング( 次の文字があるときだけ )
		// 画像に置き換えた文字には、カーニングは無い
		if (use->KerningPairNum > 0 && !(found && glyph.IsImage) && i < count - 1)
		{
			drawPos += FindKerning(use, code, codes[(size_t)i + 1]);
		}
	}

	// 4. 描画輝度を戻す
	SetDrawBright(brightRed, brightGreen, brightBlue);
	return 0;
}

// 本家の DrawStringToHandle_WCHAR_T：文字列が無い、空、長さ 0 なら 0。フォントが無効なら -1
static int DrawStringToHandleCoreF(float X, float Y, bool PosInt, const char* String, size_t Length, unsigned int Color, int FontHandle, unsigned int EdgeColor, bool Vertical)
{
	if (String == nullptr || String[0] == '\0' || Length == 0) return 0;
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	return DrawStringToFont(X, Y, PosInt, String, Length, Color, EdgeColor, font, Vertical);
}

// 整数座標版
static int DrawStringToHandleCore(int X, int Y, const char* String, size_t Length, unsigned int Color, int FontHandle, unsigned int EdgeColor, bool Vertical)
{
	return DrawStringToHandleCoreF((float)X, (float)Y, true, String, Length, Color, FontHandle, EdgeColor, Vertical);
}

// 書式を文字列にする( 本家は 2048 要素の配列に vsnprintf する。あふれた分は切り捨てる )
void FormatToBuffer(char* Buffer, size_t BufferSize, const char* FormatString, va_list VaList)
{
	std::vsnprintf(Buffer, BufferSize, FormatString, VaList);
	Buffer[BufferSize - 1] = '\0';
}

int DrawString(int x, int y, const char* String, unsigned int Color, unsigned int EdgeColor)
{
	return DrawStringToHandleCore(x, y, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawFormatString(int x, int y, unsigned int Color, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCore(x, y, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, 0, false);
}

int DrawStringToHandle(int x, int y, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag)
{
	return DrawStringToHandleCore(x, y, String, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawFormatStringToHandle(int x, int y, unsigned int Color, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCore(x, y, buffer, (size_t)-1, Color, FontHandle, 0, false);
}

// 縦書き( 本家は、DrawStringToHandle の VerticalFlag を真にしたもの。DrawFormatVString 系は EdgeColor = 0 )
int DrawVString(int x, int y, const char* String, unsigned int Color, unsigned int EdgeColor)
{
	return DrawStringToHandleCore(x, y, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

int DrawVStringToHandle(int x, int y, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	return DrawStringToHandleCore(x, y, String, (size_t)-1, Color, FontHandle, EdgeColor, true);
}

int DrawFormatVString(int x, int y, unsigned int Color, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCore(x, y, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, 0, true);
}

int DrawFormatVStringToHandle(int x, int y, unsigned int Color, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCore(x, y, buffer, (size_t)-1, Color, FontHandle, 0, true);
}

// ------------------------------------------------------------------------------------------------
// float 座標版( 本家の DrawStringFToHandle_WCHAR_T。位置を切り捨てずに、float のまま描く )
// ------------------------------------------------------------------------------------------------
int DrawStringF(float x, float y, const char* String, unsigned int Color, unsigned int EdgeColor)
{
	return DrawStringToHandleCoreF(x, y, false, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawVStringF(float x, float y, const char* String, unsigned int Color, unsigned int EdgeColor)
{
	return DrawStringToHandleCoreF(x, y, false, String, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

int DrawFormatStringF(float x, float y, unsigned int Color, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCoreF(x, y, false, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, 0, false);
}

int DrawFormatVStringF(float x, float y, unsigned int Color, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCoreF(x, y, false, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, 0, true);
}

int DrawStringFToHandle(float x, float y, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag)
{
	return DrawStringToHandleCoreF(x, y, false, String, (size_t)-1, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawVStringFToHandle(float x, float y, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	return DrawStringToHandleCoreF(x, y, false, String, (size_t)-1, Color, FontHandle, EdgeColor, true);
}

int DrawFormatStringFToHandle(float x, float y, unsigned int Color, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCoreF(x, y, false, buffer, (size_t)-1, Color, FontHandle, 0, false);
}

int DrawFormatVStringFToHandle(float x, float y, unsigned int Color, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCoreF(x, y, false, buffer, (size_t)-1, Color, FontHandle, 0, true);
}

// ------------------------------------------------------------------------------------------------
// 文字列の長さ指定版( DrawNString 系 )と、縁の色引数つきの書式指定版( DrawFormatString2 系 )
// ------------------------------------------------------------------------------------------------
int DrawNString(int x, int y, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor)
{
	// 長さ指定版は、長さの手前に \0 があれば、そこまでを描く。長さが 0 なら何も描かない
	return DrawStringToHandleCore(x, y, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawNVString(int x, int y, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor)
{
	return DrawStringToHandleCore(x, y, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

int DrawNStringToHandle(int x, int y, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag)
{
	return DrawStringToHandleCore(x, y, String, StringLength, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawNVStringToHandle(int x, int y, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	return DrawStringToHandleCore(x, y, String, StringLength, Color, FontHandle, EdgeColor, true);
}

int DrawNStringF(float x, float y, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor)
{
	return DrawStringToHandleCoreF(x, y, false, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawNVStringF(float x, float y, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor)
{
	return DrawStringToHandleCoreF(x, y, false, String, StringLength, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

int DrawNStringFToHandle(float x, float y, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag)
{
	return DrawStringToHandleCoreF(x, y, false, String, StringLength, Color, FontHandle, EdgeColor, VerticalFlag != 0);
}

int DrawNVStringFToHandle(float x, float y, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	return DrawStringToHandleCoreF(x, y, false, String, StringLength, Color, FontHandle, EdgeColor, true);
}

int DrawFormatString2(int x, int y, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCore(x, y, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawFormatVString2(int x, int y, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCore(x, y, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

int DrawFormatString2ToHandle(int x, int y, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCore(x, y, buffer, (size_t)-1, Color, FontHandle, EdgeColor, false);
}

int DrawFormatVString2ToHandle(int x, int y, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCore(x, y, buffer, (size_t)-1, Color, FontHandle, EdgeColor, true);
}

int DrawFormatString2F(float x, float y, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCoreF(x, y, false, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, false);
}

int DrawFormatVString2F(float x, float y, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCoreF(x, y, false, buffer, (size_t)-1, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor, true);
}

int DrawFormatString2FToHandle(float x, float y, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCoreF(x, y, false, buffer, (size_t)-1, Color, FontHandle, EdgeColor, false);
}

int DrawFormatVString2FToHandle(float x, float y, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringToHandleCoreF(x, y, false, buffer, (size_t)-1, Color, FontHandle, EdgeColor, true);
}

// ------------------------------------------------------------------------------------------------
// 描画可能領域に収まるように、折り返しながら文字列を描画( 本家の DrawObtainsString 系 )
// ------------------------------------------------------------------------------------------------

// 描画可能領域( 本家の NS_GetDrawArea )。領域を設定していないときは、描画先全体
static void GetDrawAreaOrFull(RECT* Rect)
{
	// 通常           ：1文字ずつ描き、描いたあとで右端を超えていたら、左端へ戻って( 超えた分だけ左へはみ出して )、同じ文字をもう一度描く。
	//                  1文字が行をまたぐときは、2行に分かれて描かれる( はみ出した分は、描画可能領域で切れる )
	// CharClip       ：文字単位。右端を超える文字は、描く前に、次の行( 先頭の x )へ送る
	// WordClip       ：単語単位。空白・タブ・CR・LF、または 0x1000 より大きい文字( 日本語など )で区切る。
	//                  単語が入らず、行の途中( PointX != x )なら、次の行へ送る。送った先の先頭が空白なら、その1文字は飛ばす
	// 共通           ：x、y を描画可能領域の中へ寄せる。x が右端を超えていれば、領域の幅ずつ戻して、AddY ずつ下げる。
	//                  \n は、x へ戻って AddY 下げる。LineCount は行数( 1 から )。PosX、PosY は、最後の文字の次の位置
	// 選択範囲       ：SelectStart <= 文字の位置 < SelectEnd( 逆なら入れ替える。-1 なら無し )の文字は、背景を SelectBackColor で塗り、選択色で描く
	// 単位           ：StrLen、SelectStart、SelectEnd、文字の位置は、本家と同じく UTF-16 の位置( ASCII ならバイトと同じ )。
	//                  N 付きの長さ( StringLength )は、これまでと同じバイト数
	// 描かずに位置だけ得る GetObtainsStringCharPosition 系は、同じ処理を DrawFlag = 偽で行う
	// 本家との差分：Use3DFlag の出し入れは省く / 通常版も、領域の幅が 0 なら 0 を返す( 本家は止まらなくなる )/
	//               WordClip の単語の長さ( 文字数 )を数えるとき、本家は文字列の終わりを見ずに読み進めるが、こちらは終わりで止める /
	//               StrLen が文字列より長いときは、文字列の終わりまで( 本家は終わりの先を読む )/ ExRate( 拡大率 )の引数は、DrawExtend 系を作るときに足す
	if (DrawSetting_GetDrawArea(Rect)) return;
	int sizeX = 0, sizeY = 0;
	if (GetDrawScreenSize(&sizeX, &sizeY) != 0)
	{
		sizeX = 0;
		sizeY = 0;
	}
	Rect->left = 0;
	Rect->top = 0;
	Rect->right = (LONG)sizeX;
	Rect->bottom = (LONG)sizeY;
}

// 矩形を領域の中へ押し込む( 本家の RectClipping_Inline。式も順序も、そのまま )
static void RectClippingInline(RECT* Rect, const RECT* Clip)
{
	if (Rect->left > Rect->right) Rect->right = Rect->left;
	else if (Rect->right < Rect->left) Rect->left = Rect->right;

	if (Rect->top > Rect->bottom) Rect->bottom = Rect->top;
	else if (Rect->bottom < Rect->top) Rect->top = Rect->bottom;

	if (Rect->bottom > Clip->bottom) Rect->bottom = Clip->bottom;
	else if (Rect->bottom < Clip->top) Rect->bottom = Clip->top;

	if (Rect->top > Clip->bottom) Rect->top = Clip->bottom;
	else if (Rect->top < Clip->top) Rect->top = Clip->top;

	if (Rect->right > Clip->right) Rect->right = Clip->right;
	else if (Rect->right < Clip->left) Rect->right = Clip->left;

	if (Rect->left > Clip->right) Rect->left = Clip->right;
	else if (Rect->left < Clip->left) Rect->left = Clip->left;
}

// 描画可能領域に収まるように補正を加えながら矩形を描画( 本家の NS_DrawObtainsBox )
//   x1 が右端を超えていれば、領域の幅ずつ戻して、AddY ずつ下げる。矩形が右端を超える分は、次の行の左端から続きを描く
//   領域の幅が 0 なら、何もせず 0 を返す( 本家は止まらなくなる )
int DrawObtainsBox(int x1, int y1, int x2, int y2, int AddY, unsigned int Color, int FillFlag)
{
	RECT drawRect;
	GetDrawAreaOrFull(&drawRect);
	if (drawRect.right <= drawRect.left) return 0;

	const int allWidth = x2 - x1;
	const int height = y2 - y1;

	if (x1 < drawRect.left)
	{
		x2 += (int)drawRect.left - x1;
		x1 = (int)drawRect.left;
	}
	if (y1 < drawRect.top)
	{
		y2 += (int)drawRect.top - y1;
		y1 = (int)drawRect.top;
	}
	while (x1 > drawRect.right)
	{
		x1 -= (int)(drawRect.right - drawRect.left);
		y1 += AddY;
	}

	int width = allWidth;
	int pointX = x1;
	int pointY = y1;
	for (;;)
	{
		DrawBox(pointX, pointY, pointX + allWidth, pointY + height, Color, FillFlag, 1);

		RECT rect = { (LONG)pointX, (LONG)pointY, (LONG)(pointX + allWidth), (LONG)(pointY + AddY) };
		RectClippingInline(&rect, &drawRect);

		width -= (int)(rect.right - rect.left);
		if (width > 0)
		{
			pointX = (int)drawRect.left - (allWidth - width);
			pointY += AddY;
		}
		else break;
	}
	return 0;
}

// 文字1つ( UTF-8 の1文字。本家の wchar_t 1〜2個 )
struct ObtainsChar
{
	// 文字コード
	unsigned int Code;
	// 文字列の先頭からのバイト位置
	int ByteOffset;
	// バイト数
	int ByteLength;
	// UTF-16 で何個分か( 1 か 2 )
	int Units;
	// 文字列の先頭からの UTF-16 の位置( 本家の i )
	int UnitPos;
};

// 通常
static const int ObtainsClipNone = 0;
// 文字単位
static const int ObtainsClipChar = 1;
// 単語単位
static const int ObtainsClipWord = 2;

static bool IsObtainsSpace(unsigned int Code)
{
	return Code == ' ' || Code == '\t' || Code == '\r' || Code == '\n';
}

// 本家の DrawObtainsString_WCHAR_T( 通常、CharClip、WordClip を、Clip で切り替える )
//   String は、フォントの文字コード形式。ByteLength は、文字列をバイト数で切る( (size_t)-1 なら、ヌル文字まで )。StrLen は UTF-16 の位置( 負なら、最後まで )
//   String が NULL なら -1。それ以外は 0
static int DrawObtainsStringCore(int Clip, int x, int y, int AddY, const char* String, size_t ByteLength, int StrLen,
	unsigned int StrColor, unsigned int StrEdgeColor, int FontHandle,
	unsigned int SelectBackColor, unsigned int SelectStrColor, unsigned int SelectStrEdgeColor, int SelectStart, int SelectEnd,
	bool DrawFlag, int* PosX, int* PosY, int* LineCount)
{
	if (String == nullptr) return -1;
	if (FontHandle == -1) FontHandle = GetDefaultFontHandle();

	if (LineCount != nullptr) *LineCount = 1;
	if (PosX != nullptr) *PosX = 0;
	if (PosY != nullptr) *PosY = 0;

	RECT drawRect;
	GetDrawAreaOrFull(&drawRect);
	if (Clip == ObtainsClipNone)
	{
		if (drawRect.right <= drawRect.left) return 0;
	}
	else if (drawRect.left == drawRect.right || drawRect.top == drawRect.bottom)
	{
		return 0;
	}

	// 描画位置を補正
	if (x < drawRect.left) x = (int)drawRect.left;
	if (y < drawRect.top) y = (int)drawRect.top;
	while (x > drawRect.right)
	{
		x -= (int)(drawRect.right - drawRect.left);
		y += AddY;
		if (LineCount != nullptr) *LineCount += 1;
	}

	// 文字列を1文字ずつにする( 文字列は、フォントの文字コード形式 )
	int charCodeFormat = GetFontHandleCharCodeFormat(FontHandle);
	if (charCodeFormat < 0) charCodeFormat = GetUseCharCodeFormat();
	const size_t byteLength = StrLenCharCode(charCodeFormat, String, ByteLength);
	std::vector<unsigned int> codes;
	std::vector<int> byteLengths;
	DecodeCharCode(charCodeFormat, String, (int)byteLength, &codes, &byteLengths);
	const size_t n = codes.size();
	std::vector<ObtainsChar> chars(n);
	int offset = 0;
	int units = 0;
	for (size_t i = 0; i < n; i++)
	{
		chars[i].Code = codes[i];
		chars[i].ByteOffset = offset;
		chars[i].ByteLength = byteLengths[i];
		chars[i].Units = codes[i] >= 0x10000 ? 2 : 1;
		chars[i].UnitPos = units;
		offset += byteLengths[i];
		units += chars[i].Units;
	}
	if (StrLen < 0) StrLen = units;

	int smin = 0, smax = 0;
	if (SelectStart != -1)
	{
		if (SelectStart < SelectEnd)
		{
			smax = SelectEnd;
			smin = SelectStart;
		}
		else
		{
			smax = SelectStart;
			smin = SelectEnd;
		}
	}
	const int fontSize = DrawFlag ? GetFontSizeToHandle(FontHandle) : 0;

	// 文字 first から count 個の幅
	auto measure = [&](size_t first, size_t count) -> int
	{
		const int begin = chars[first].ByteOffset;
		const int end = chars[first + count - 1].ByteOffset + chars[first + count - 1].ByteLength;
		return GetDrawStringWidthToHandle(String + begin, end - begin, FontHandle, FALSE);
	};
	// 文字 k を描く( 選択範囲の文字は、背景を塗って、選択色で描く )
	auto drawChar = [&](size_t k, int pointX, int pointY, int strWidth)
	{
		const ObtainsChar& c = chars[k];
		const char* str = String + c.ByteOffset;
		if (SelectStart != -1 && c.UnitPos >= smin && c.UnitPos < smax)
		{
			DrawBox(pointX, pointY, pointX + strWidth, pointY + fontSize, SelectBackColor, TRUE, 1);
			DrawStringToHandleCore(pointX, pointY, str, (size_t)c.ByteLength, SelectStrColor, FontHandle, SelectStrEdgeColor, false);
		}
		else
		{
			DrawStringToHandleCore(pointX, pointY, str, (size_t)c.ByteLength, StrColor, FontHandle, StrEdgeColor, false);
		}
	};

	int pointX = x;
	int pointY = y;
	size_t k = 0;
	if (Clip == ObtainsClipNone)
	{
		while (k < n && chars[k].UnitPos < StrLen)
		{
			if (chars[k].Code == '\n')
			{
				pointX = x;
				pointY += AddY;
				k++;
				if (LineCount != nullptr) *LineCount += 1;
				continue;
			}

			const int strWidth = measure(k, 1);
			if (DrawFlag) drawChar(k, pointX, pointY, strWidth);

			if (pointX + strWidth > drawRect.right)
			{
				// 超えた分だけ左へはみ出して、同じ文字を、次の行でもう一度描く
				pointX = (int)drawRect.left - (int)(drawRect.right - pointX);
				pointY += AddY;
				if (LineCount != nullptr) *LineCount += 1;
			}
			else
			{
				pointX += strWidth;
				k++;
			}
		}
	}
	else if (Clip == ObtainsClipChar)
	{
		while (k < n && chars[k].UnitPos < StrLen)
		{
			if (chars[k].Code == '\n')
			{
				pointX = x;
				pointY += AddY;
				k++;
				if (LineCount != nullptr) *LineCount += 1;
				continue;
			}

			const int strWidth = measure(k, 1);
			if (pointX + strWidth > drawRect.right)
			{
				pointX = x;
				pointY += AddY;
				if (LineCount != nullptr) *LineCount += 1;
			}
			if (DrawFlag) drawChar(k, pointX, pointY, strWidth);

			pointX += strWidth;
			k++;
		}
	}
	else
	{
		while (k < n && chars[k].UnitPos < StrLen)
		{
			// 単語の長さ( 文字数 count、UTF-16 の数 wordUnits )を数える
			//   空白類、0x1000 より大きい文字は、それだけで1単語。それ以外は、次の区切りの手前まで
			size_t count = 0;
			int wordUnits = 0;
			for (;;)
			{
				const size_t index = k + count;
				if (index >= n) break;
				const ObtainsChar& ch = chars[index];
				if (IsObtainsSpace(ch.Code) || ch.Code > 0x1000)
				{
					if (count == 0)
					{
						count = 1;
						wordUnits = ch.Units;
					}
					break;
				}
				count++;
				wordUnits++;
			}

			const int wordWidth = measure(k, count);
			if (pointX + wordWidth > drawRect.right && pointX != x)
			{
				pointX = x;
				pointY += AddY;
				if (LineCount != nullptr) *LineCount += 1;

				// 送った先の先頭が空白類なら、その1文字は飛ばす
				if (wordUnits == 1 && IsObtainsSpace(chars[k].Code))
				{
					k++;
					continue;
				}
			}

			// 単語を、1文字ずつ描く( 本家と同じく、\n では wordUnits を進めない )
			int j = 0;
			while (j < wordUnits && k < n && chars[k].UnitPos < StrLen)
			{
				if (chars[k].Code == '\n')
				{
					pointX = x;
					pointY += AddY;
					k++;
					if (LineCount != nullptr) *LineCount += 1;
					continue;
				}

				const int charUnits = chars[k].Units;
				const int strWidth = measure(k, 1);
				if (DrawFlag) drawChar(k, pointX, pointY, strWidth);

				pointX += strWidth;
				k++;
				j += charUnits;
			}
		}
	}

	if (PosX != nullptr) *PosX = pointX;
	if (PosY != nullptr) *PosY = pointY;
	return 0;
}

// 描画
int DrawObtainsString(int x, int y, int AddY, const char* String, unsigned int StrColor, unsigned int StrEdgeColor, int FontHandle, unsigned int SelectBackColor, unsigned int SelectStrColor, unsigned int SelectStrEdgeColor, int SelectStart, int SelectEnd, int* LineCount)
{
	return DrawObtainsStringCore(ObtainsClipNone, x, y, AddY, String, (size_t)-1, -1, StrColor, StrEdgeColor, FontHandle, SelectBackColor, SelectStrColor, SelectStrEdgeColor, SelectStart, SelectEnd, true, nullptr, nullptr, LineCount);
}

int DrawObtainsNString(int x, int y, int AddY, const char* String, size_t StringLength, unsigned int StrColor, unsigned int StrEdgeColor, int FontHandle, unsigned int SelectBackColor, unsigned int SelectStrColor, unsigned int SelectStrEdgeColor, int SelectStart, int SelectEnd, int* LineCount)
{
	return DrawObtainsStringCore(ObtainsClipNone, x, y, AddY, String, StringLength, -1, StrColor, StrEdgeColor, FontHandle, SelectBackColor, SelectStrColor, SelectStrEdgeColor, SelectStart, SelectEnd, true, nullptr, nullptr, LineCount);
}

int DrawObtainsString_CharClip(int x, int y, int AddY, const char* String, unsigned int StrColor, unsigned int StrEdgeColor, int FontHandle, unsigned int SelectBackColor, unsigned int SelectStrColor, unsigned int SelectStrEdgeColor, int SelectStart, int SelectEnd, int* LineCount)
{
	return DrawObtainsStringCore(ObtainsClipChar, x, y, AddY, String, (size_t)-1, -1, StrColor, StrEdgeColor, FontHandle, SelectBackColor, SelectStrColor, SelectStrEdgeColor, SelectStart, SelectEnd, true, nullptr, nullptr, LineCount);
}

int DrawObtainsNString_CharClip(int x, int y, int AddY, const char* String, size_t StringLength, unsigned int StrColor, unsigned int StrEdgeColor, int FontHandle, unsigned int SelectBackColor, unsigned int SelectStrColor, unsigned int SelectStrEdgeColor, int SelectStart, int SelectEnd, int* LineCount)
{
	return DrawObtainsStringCore(ObtainsClipChar, x, y, AddY, String, StringLength, -1, StrColor, StrEdgeColor, FontHandle, SelectBackColor, SelectStrColor, SelectStrEdgeColor, SelectStart, SelectEnd, true, nullptr, nullptr, LineCount);
}

int DrawObtainsString_WordClip(int x, int y, int AddY, const char* String, unsigned int StrColor, unsigned int StrEdgeColor, int FontHandle, unsigned int SelectBackColor, unsigned int SelectStrColor, unsigned int SelectStrEdgeColor, int SelectStart, int SelectEnd, int* LineCount)
{
	return DrawObtainsStringCore(ObtainsClipWord, x, y, AddY, String, (size_t)-1, -1, StrColor, StrEdgeColor, FontHandle, SelectBackColor, SelectStrColor, SelectStrEdgeColor, SelectStart, SelectEnd, true, nullptr, nullptr, LineCount);
}

int DrawObtainsNString_WordClip(int x, int y, int AddY, const char* String, size_t StringLength, unsigned int StrColor, unsigned int StrEdgeColor, int FontHandle, unsigned int SelectBackColor, unsigned int SelectStrColor, unsigned int SelectStrEdgeColor, int SelectStart, int SelectEnd, int* LineCount)
{
	return DrawObtainsStringCore(ObtainsClipWord, x, y, AddY, String, StringLength, -1, StrColor, StrEdgeColor, FontHandle, SelectBackColor, SelectStrColor, SelectStrEdgeColor, SelectStart, SelectEnd, true, nullptr, nullptr, LineCount);
}

// 描かずに、文字列の末尾( 最後の文字の次 )の位置を得る
int GetObtainsStringCharPosition(int x, int y, int AddY, const char* String, int StrLen, int* PosX, int* PosY, int FontHandle, int* LineCount)
{
	return DrawObtainsStringCore(ObtainsClipNone, x, y, AddY, String, (size_t)-1, StrLen, 0, 0, FontHandle, 0, 0, 0, 0, 0, false, PosX, PosY, LineCount);
}

int GetObtainsStringCharPosition_CharClip(int x, int y, int AddY, const char* String, int StrLen, int* PosX, int* PosY, int FontHandle, int* LineCount)
{
	return DrawObtainsStringCore(ObtainsClipChar, x, y, AddY, String, (size_t)-1, StrLen, 0, 0, FontHandle, 0, 0, 0, 0, 0, false, PosX, PosY, LineCount);
}

int GetObtainsStringCharPosition_WordClip(int x, int y, int AddY, const char* String, int StrLen, int* PosX, int* PosY, int FontHandle, int* LineCount)
{
	return DrawObtainsStringCore(ObtainsClipWord, x, y, AddY, String, (size_t)-1, StrLen, 0, 0, FontHandle, 0, 0, 0, 0, 0, false, PosX, PosY, LineCount);
}

// ------------------------------------------------------------------------------------------------
// 数値の描画( 本家の DrawNumber 系 )
// ------------------------------------------------------------------------------------------------
static bool IntToString(int Value, int Radix, std::string* Out)
{
	// 整数：本家の _ITOAW_S で文字列にする( 負数は '-' を付けて、絶対値を Radix 進数に。10 以上の桁は a から )
	//       Radix が 2 未満や 41 以上のとき、本家は止まる( 0 割り、または桁が文字にならない )ので、こちらは -1 を返す
	// 小数：書式 "%." + Length + "f" で文字列にする( 255 文字で切る )
	// Plus：NoteString + "=" + 数値。NoteString が 1792 文字( UTF-16 )を超えると -1( 本家の 2048 - 256 )。NULL も -1( 本家は止まる )
	// 描画は、本家と同じく、縦書きなし( DrawStringToHandle )
	if (Radix < 2 || Radix > 40) return false;
	unsigned long long magnitude = Value < 0 ? (unsigned long long)(-(long long)Value) : (unsigned long long)Value;
	std::string digits;
	if (magnitude == 0) digits = "0";
	while (magnitude != 0)
	{
		const int digit = (int)(magnitude % (unsigned long long)Radix);
		digits.insert(digits.begin(), (char)(digit <= 9 ? '0' + digit : 'a' + digit - 10));
		magnitude /= (unsigned long long)Radix;
	}
	*Out = Value < 0 ? "-" + digits : digits;
	return true;
}

static void DoubleToString(double Num, int Length, std::string* Out)
{
	std::string length;
	IntToString(Length, 10, &length);
	const std::string format = "%." + length + "f";
	char buffer[256];
	std::snprintf(buffer, sizeof(buffer), format.c_str(), Num);
	buffer[sizeof(buffer) - 1] = '\0';
	*Out = buffer;
}

// UTF-8 の文字列の、UTF-16 での長さ( 本家の wchar_t の数 )
static int CountUtf16Units(const char* String)
{
	int count = 0;
	for (const unsigned char* p = (const unsigned char*)String; *p != 0; p++)
	{
		// 続きのバイト
		if ((*p & 0xC0) == 0x80) continue;
		count += *p >= 0xF0 ? 2 : 1;
	}
	return count;
}

static int DrawNumberStringToHandle(int X, int Y, const char* NoteString, const std::string& Number, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	std::string text;
	if (NoteString != nullptr)
	{
		if (CountUtf16Units(NoteString) > 2048 - 256) return -1;
		text = std::string(NoteString) + "=";
	}
	text += Number;
	return DrawStringToHandleCore(X, Y, text.c_str(), (size_t)-1, Color, FontHandle, EdgeColor, false);
}

int DrawNumberToIToHandle(int x, int y, int Num, int RisesNum, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	std::string number;
	if (!IntToString(Num, RisesNum, &number)) return -1;
	return DrawNumberStringToHandle(x, y, nullptr, number, Color, FontHandle, EdgeColor);
}

int DrawNumberToFToHandle(int x, int y, double Num, int Length, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	std::string number;
	DoubleToString(Num, Length, &number);
	return DrawNumberStringToHandle(x, y, nullptr, number, Color, FontHandle, EdgeColor);
}

int DrawNumberPlusToIToHandle(int x, int y, const char* NoteString, int Num, int RisesNum, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	if (NoteString == nullptr) return -1;
	std::string number;
	if (!IntToString(Num, RisesNum, &number)) return -1;
	return DrawNumberStringToHandle(x, y, NoteString, number, Color, FontHandle, EdgeColor);
}

int DrawNumberPlusToFToHandle(int x, int y, const char* NoteString, double Num, int Length, unsigned int Color, int FontHandle, unsigned int EdgeColor)
{
	if (NoteString == nullptr) return -1;
	std::string number;
	DoubleToString(Num, Length, &number);
	return DrawNumberStringToHandle(x, y, NoteString, number, Color, FontHandle, EdgeColor);
}

int DrawNumberToI(int x, int y, int Num, int RisesNum, unsigned int Color, unsigned int EdgeColor)
{
	return DrawNumberToIToHandle(x, y, Num, RisesNum, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor);
}

int DrawNumberToF(int x, int y, double Num, int Length, unsigned int Color, unsigned int EdgeColor)
{
	return DrawNumberToFToHandle(x, y, Num, Length, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor);
}

int DrawNumberPlusToI(int x, int y, const char* NoteString, int Num, int RisesNum, unsigned int Color, unsigned int EdgeColor)
{
	return DrawNumberPlusToIToHandle(x, y, NoteString, Num, RisesNum, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor);
}

int DrawNumberPlusToF(int x, int y, const char* NoteString, double Num, int Length, unsigned int Color, unsigned int EdgeColor)
{
	return DrawNumberPlusToFToHandle(x, y, NoteString, Num, Length, Color, DX_DEFAULT_FONT_HANDLE, EdgeColor);
}

// ------------------------------------------------------------------------------------------------
// 文字列をマスク画面へ描く
// ------------------------------------------------------------------------------------------------
static int DrawStringMaskCore(int X, int Y, int Flag, int FontHandle, const char* String, size_t Length)
{
	// 文字列をマスク画面へ描く( 本家の DrawStringMaskToHandle_WCHAR_T。FontCacheStringDrawToHandle_WCHAR_T の、8 ビットの枝 )
	//   マスク画面が無ければ -1。フォントが無効、または、文字のキャッシュをテクスチャにしているフォント( SetFontCacheToTextureFlag の既定 )も -1
	//   文字列が空なら 0。描画先は、マスク画面のバッファ( 1 画素 1 バイト )。値は、Flag が 0 なら 0、それ以外なら 0xff( 縁も同じ )
	//   書く範囲は、描画可能領域( SetDrawArea )で切る。本家はバッファの外へも書くが、こちらはバッファの内側に収める
	//   書く文字：縁なし( DX_FONTTYPE_NORMAL )は、文字の画素。縁つき( DX_FONTTYPE_EDGE )は、本体か縁の画素。アンチエイリアスのフォントは、何も書かない( 本家と同じ )
	//   位置、送り幅、字間、カーニング、改行、代替フォントは、通常の描画と同じ。文字が見つからなければ、そこで -1
	//   戻り値は、最後の行の幅( 本家の TotalWidth )
	//   本家との差分：N 付きの長さは、本家( UNICODE 版 )は無視して、文字列の終わりまで描くが、こちらは長さで切る / 絵が無い文字を飛ばす前に、位置の準備をする点は同じ
	if (GraphicMask_GetBuffer(nullptr, nullptr, nullptr) == nullptr) return -1;
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	if (font->TextureCacheFlag != 0) return -1;
	if (String == nullptr || String[0] == '\0' || Length == 0) return 0;

	int pitch = 0, sizeX = 0, sizeY = 0;
	unsigned char* buffer = GraphicMask_BeginDirectWrite(&pitch, &sizeX, &sizeY);
	if (buffer == nullptr) return -1;
	const unsigned char value = (unsigned char)(Flag == 0 ? 0 : 0xff);

	// 書ける範囲( 描画可能領域と、バッファの共通部分 )
	RECT clip;
	GetDrawAreaOrFull(&clip);
	clip.left = (std::max)((int)clip.left, 0);
	clip.top = (std::max)((int)clip.top, 0);
	clip.right = (std::min)((int)clip.right, sizeX);
	clip.bottom = (std::min)((int)clip.bottom, sizeY);

	const int charCodeFormat = GetFontDataCharCodeFormat(font);
	const size_t realLength = StrLenCharCode(charCodeFormat, String);
	if (Length > realLength) Length = realLength;
	std::vector<unsigned int> codes;
	codes.reserve(Length);
	DecodeCharCode(charCodeFormat, String, (int)Length, &codes);
	const int count = (int)codes.size();

	// 文字を、元のフォントのキャッシュに入れる
	for (int i = 0; i < count; i++)
	{
		if (codes[(size_t)i] == '\n') continue;
		FontGlyph cached;
		if (TextGlyph_Get(font, codes[(size_t)i], &cached)) TextGlyph_MarkUsed(font->GlyphCache, cached);
	}

	const int lineAdd = font->LineSpaceValid ? font->LineSpace : font->FontHeight - font->FontAddHeight;
	int x = X, y = Y;
	int totalWidth = 0, totalHeight = 0, result = 0;
	RECT written = { 0x7fffffff, 0x7fffffff, -1, -1 };
	for (int i = 0; i < count; i++)
	{
		const unsigned int code = codes[(size_t)i];
		if (code == '\n' && g_IgnoreLFFlag) continue;

		FontHandleData* use = font;
		FontGlyph glyph;
		if (code != '\n')
		{
			int offsetX = 0, offsetY = 0;
			if (!TextGlyph_Resolve(font, code, false, &use, &offsetX, &offsetY, &glyph))
			{
				result = -1;
				break;
			}
			TextGlyph_MarkUsed(use->GlyphCache, glyph);

			if (code != ' ' && code != 0x3000 && (glyph.SizeX != 0 || glyph.SizeY != 0) &&
				(use->FontType == DX_FONTTYPE_NORMAL || use->FontType == DX_FONTTYPE_EDGE))
			{
				double shiftX = 0.0, shiftY = 0.0;
				TextGlyph_CharShift(font, use, offsetX, offsetY, false, true, 1.0, 1.0, &shiftX, &shiftY);
				const int baseX = x + (int)shiftX + glyph.DrawX;
				const int baseY = y + (int)shiftY + glyph.DrawY;
				RECT dest = { baseX, baseY, baseX + glyph.SizeX, baseY + glyph.SizeY };
				RectClippingInline(&dest, &clip);
				if (dest.right > dest.left && dest.bottom > dest.top)
				{
					// 文字のキャッシュの画素( RGBA。αが、文字の濃さ )。縁つきは、右半分が縁
					const FontGlyphCache* cache = use->GlyphCache;
					const int srcLeft = glyph.GraphIndexX * use->MaxWidth + 1 + (dest.left - baseX);
					const int srcTop = glyph.GraphIndexY * use->MaxWidth + 1 + (dest.top - baseY);
					const bool edge = use->FontType == DX_FONTTYPE_EDGE;
					for (int py = dest.top; py < dest.bottom; py++)
					{
						const unsigned char* srcRow = &cache->Pixels[((size_t)(srcTop + py - dest.top) * (size_t)cache->CacheWidth + (size_t)srcLeft) * 4];
						unsigned char* destRow = buffer + (size_t)py * (size_t)pitch;
						for (int px = dest.left; px < dest.right; px++)
						{
							const unsigned char* pixel = srcRow + (size_t)(px - dest.left) * 4;
							const bool on = pixel[3] != 0 || (edge && pixel[(size_t)cache->CacheHalf * 4 + 3] != 0);
							if (on) destRow[px] = value;
						}
					}
					written.left = (std::min)((int)written.left, (int)dest.left);
					written.top = (std::min)((int)written.top, (int)dest.top);
					written.right = (std::max)((int)written.right, (int)dest.right);
					written.bottom = (std::max)((int)written.bottom, (int)dest.bottom);
				}
			}
		}

		// 送り幅、改行
		if (code == '\n')
		{
			y += lineAdd;
			totalHeight += lineAdd;
			x = X;
			totalWidth = 0;
		}
		else
		{
			totalWidth += glyph.AddX + use->Space;
			if (totalHeight < glyph.DrawY + glyph.SizeY) totalHeight = glyph.DrawY + glyph.SizeY;
			x += glyph.AddX + use->Space;
		}

		// カーニング
		if (use->KerningPairNum > 0 && i < count - 1)
		{
			const int kern = FindKerning(use, code, codes[(size_t)i + 1]);
			totalWidth += kern;
			x += kern;
		}
	}
	(void)totalHeight;

	if (written.right > written.left && written.bottom > written.top)
		GraphicMask_EndDirectWrite((int)written.left, (int)written.top, (int)written.right, (int)written.bottom);
	return result < 0 ? result : totalWidth;
}

int DrawStringMask(int x, int y, int Flag, const char* String)
{
	return DrawStringMaskCore(x, y, Flag, DX_DEFAULT_FONT_HANDLE, String, (size_t)-1);
}

int DrawNStringMask(int x, int y, int Flag, const char* String, size_t StringLength)
{
	return DrawStringMaskCore(x, y, Flag, DX_DEFAULT_FONT_HANDLE, String, StringLength);
}

int DrawStringMaskToHandle(int x, int y, int Flag, int FontHandle, const char* String)
{
	return DrawStringMaskCore(x, y, Flag, FontHandle, String, (size_t)-1);
}

int DrawNStringMaskToHandle(int x, int y, int Flag, int FontHandle, const char* String, size_t StringLength)
{
	return DrawStringMaskCore(x, y, Flag, FontHandle, String, StringLength);
}

int DrawFormatStringMask(int x, int y, int Flag, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringMaskCore(x, y, Flag, DX_DEFAULT_FONT_HANDLE, buffer, (size_t)-1);
}

int DrawFormatStringMaskToHandle(int x, int y, int Flag, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return DrawStringMaskCore(x, y, Flag, FontHandle, buffer, (size_t)-1);
}
