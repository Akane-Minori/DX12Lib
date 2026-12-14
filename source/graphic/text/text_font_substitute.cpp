// text_font_substitute.cpp : 代替フォント( AddSubstitutionFontToHandle、SubSubstitutionFontToHandle )、文字の画像置き換え( AddFontImageToHandle、SubFontImageToHandle )、
//                             描画に使う文字の情報( 本家の GetFontCacheChar_Inline )

#include "text_internal.h"
#include "../image/image.h"
#include <cstring>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "../graphic_internal.h"
#else
// Windows 以外( 文法の確認用 )
extern unsigned int g_GraphicFrameSerial;
#endif

// ------------------------------------------------------------------------------------------------
// 代替フォントの登録と解除( 本家の NS_AddSubstitutionFontToHandle、NS_SubSubstitutionFontToHandle )
// ------------------------------------------------------------------------------------------------
int AddSubstitutionFontToHandle(int FontHandle, int SubstitutionFontHandle, int DrawX, int DrawY)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;

	// 登録できる数の最大数に達していたらエラー( 同じものを重ねて登録しても、本家は調べない )
	if (font->SubstitutionInfoNum == FONT_SUBSTITUTION_MAXNUM) return -1;

	FontSubstitutionInfo& info = font->SubstitutionInfo[font->SubstitutionInfoNum];
	info.FontHandle = SubstitutionFontHandle;
	info.DrawX = DrawX;
	info.DrawY = DrawY;
	font->SubstitutionInfoNum++;
	return 0;
}

int SubSubstitutionFontToHandle(int FontHandle, int SubstitutionFontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;

	int i;
	for (i = 0; i < font->SubstitutionInfoNum; i++)
	{
		if (font->SubstitutionInfo[i].FontHandle == SubstitutionFontHandle) break;
	}
	// 指定のフォントが見つからなかったらエラー
	if (i == font->SubstitutionInfoNum) return -1;

	font->SubstitutionInfoNum--;
	if (font->SubstitutionInfoNum - i > 0)
	{
		std::memmove(&font->SubstitutionInfo[i], &font->SubstitutionInfo[i + 1], sizeof(FontSubstitutionInfo) * (size_t)(font->SubstitutionInfoNum - i));
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 文字の画像置き換え( 本家の AddFontImageToHandle_WCHAR_T、SubFontImageToHandle_WCHAR_T )
// ------------------------------------------------------------------------------------------------
// Char の最初の 1 文字のコードを得る( 文字列は、フォントの文字コード形式。Length は、バイト数。空や NULL は 0 )
static unsigned int FirstCharCode(const FontHandleData* Font, const char* Char, size_t Length)
{
	if (Char == nullptr) return 0;
	const int format = GetFontDataCharCodeFormat(Font);
	size_t len = StrLenCharCode(format, Char, Length);
	if (len > Length) len = Length;
	std::vector<unsigned int> codes;
	DecodeCharCode(format, Char, (int)len, &codes);
	return codes.empty() ? 0u : codes[0];
}

static int AddFontImageCore(int FontHandle, const char* Char, size_t CharLength, int GrHandle, int DrawX, int DrawY, int AddX)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;

	const unsigned int code = FirstCharCode(font, Char, CharLength);

	// 既に同じ文字が登録されていたら上書きする
	int i;
	for (i = 0; i < font->ImageNum; i++)
	{
		if (font->Image[i].Code == code) break;
	}
	// 無かった場合は情報を一つ増やす( 登録数が一杯ならエラー )
	if (i == font->ImageNum)
	{
		if (font->ImageNum >= FONT_GRAPHICHANDLE_IMAGE_MAXNUM) return -1;
		font->ImageNum++;
	}

	int sizeX = 0, sizeY = 0;
	GetGraphSize(GrHandle, &sizeX, &sizeY);
	FontImageInfo& info = font->Image[i];
	info.Code = code;
	info.DrawX = (short)DrawX;
	info.DrawY = (short)DrawY;
	info.AddX = (short)AddX;
	info.SizeX = (unsigned short)sizeX;
	info.SizeY = (unsigned short)sizeY;
	info.GraphHandle = GrHandle;
	return 0;
}

static int SubFontImageCore(int FontHandle, const char* Char, size_t CharLength)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;

	const unsigned int code = FirstCharCode(font, Char, CharLength);

	// 指定の文字が登録されていなかったらエラー
	int i;
	for (i = 0; i < font->ImageNum; i++)
	{
		if (font->Image[i].Code == code) break;
	}
	if (i == font->ImageNum) return -1;

	// 情報の数を減らし、末端でなければ詰める
	font->ImageNum--;
	if (i != font->ImageNum)
	{
		std::memmove(&font->Image[i], &font->Image[i + 1], sizeof(FontImageInfo) * (size_t)(font->ImageNum - i));
	}
	return 0;
}

int AddFontImageToHandle(int FontHandle, const char* Char, int GrHandle, int DrawX, int DrawY, int AddX)
{
	return AddFontImageCore(FontHandle, Char, (size_t)-1, GrHandle, DrawX, DrawY, AddX);
}

int AddFontImageToHandleWithStrLen(int FontHandle, const char* Char, size_t CharLength, int GrHandle, int DrawX, int DrawY, int AddX)
{
	return AddFontImageCore(FontHandle, Char, CharLength, GrHandle, DrawX, DrawY, AddX);
}

int SubFontImageToHandle(int FontHandle, const char* Char)
{
	return SubFontImageCore(FontHandle, Char, (size_t)-1);
}

int SubFontImageToHandleWithStrLen(int FontHandle, const char* Char, size_t CharLength)
{
	return SubFontImageCore(FontHandle, Char, CharLength);
}

bool TextGlyph_IsImageChar(const FontHandleData* Font, unsigned int CharCode)
{
	for (int i = 0; i < Font->ImageNum; i++)
	{
		if (Font->Image[i].Code == CharCode) return true;
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
// 描画に使う文字の情報( 本家の GetFontCacheChar_Inline )
//   1. Font のキャッシュから探す。無ければ追加する
//   2. 追加できなければ、代替フォントを登録順に試す( 代替フォントの、更に代替フォントも )
//        無効になっているハンドルは外して、最初からやり直す
//        見つかったら、描画位置のずれ = 代替側のずれ + 登録時の DrawX、DrawY
//   UseFont は、本家と同じく、呼ぶたびに最初に Font にする。失敗のときは、最後に試したフォントが残る
//   EnableImage が真のときは、1 の前に、画像に置き換えた文字( 本家の GraphHandleFontImage )を探す。代替フォントの階層ごとに探す
// ------------------------------------------------------------------------------------------------
bool TextGlyph_Resolve(FontHandleData* Font, unsigned int CharCode, bool EnableImage, FontHandleData** UseFont, int* DrawOffsetX, int* DrawOffsetY, FontGlyph* Glyph)
{
	*UseFont = Font;
	*DrawOffsetX = 0;
	*DrawOffsetY = 0;

	if (EnableImage)
	{
		for (int i = 0; i < Font->ImageNum; i++)
		{
			const FontImageInfo& img = Font->Image[i];
			if (img.Code != CharCode) continue;
			*Glyph = FontGlyph();
			Glyph->AddX = img.AddX;
			Glyph->SizeX = img.SizeX;
			Glyph->SizeY = img.SizeY;
			Glyph->DrawX = img.DrawX;
			Glyph->DrawY = img.DrawY;
			Glyph->IsImage = true;
			Glyph->GraphHandle = img.GraphHandle;
			return true;
		}
	}

	if (TextGlyph_Get(Font, CharCode, Glyph)) return true;

	HandleTable* table = GraphicText_GetTable();
	for (;;)
	{
		bool restart = false;
		for (int i = 0; i < Font->SubstitutionInfoNum; i++)
		{
			// 代替フォントのハンドルは、既定のフォント( DX_DEFAULT_FONT_HANDLE )に読み替えない( 本家の FONTHCHK )
			FontHandleData* sub = (FontHandleData*)HandleTable_Check(table, Font->SubstitutionInfo[i].FontHandle);
			if (sub == nullptr)
			{
				// 無効になっているフォントハンドルがあったら外す
				SubSubstitutionFontToHandle(Font->Info.Handle, Font->SubstitutionInfo[i].FontHandle);
				restart = true;
				break;
			}

			int tempOffsetX = 0;
			int tempOffsetY = 0;
			if (TextGlyph_Resolve(sub, CharCode, EnableImage, UseFont, &tempOffsetX, &tempOffsetY, Glyph))
			{
				*DrawOffsetX = *DrawOffsetX + tempOffsetX + Font->SubstitutionInfo[i].DrawX;
				*DrawOffsetY = *DrawOffsetY + tempOffsetY + Font->SubstitutionInfo[i].DrawY;
				return true;
			}
		}
		if (!restart) break;
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
// 文字1つを描く位置のずれ( 本家の「描画座標の準備」 )
// ------------------------------------------------------------------------------------------------
void TextGlyph_CharShift(const FontHandleData* Font, const FontHandleData* UseFont, int DrawOffsetX, int DrawOffsetY, bool Vertical, bool PosInt, double ExRateX, double ExRateY, double* ShiftX, double* ShiftY)
{
	double sx = 0.0;
	double sy = 0.0;

	// 整数座標は切り捨て( 本家の _DTOL )、float 座標は float にする
	auto conv = [PosInt](double Value) -> double
	{
		return PosInt ? (double)(int)Value : (double)(float)Value;
	};

	if (Font == UseFont)
	{
		// 元のフォント：サイズ補正の分だけ戻す( 縦書きは X、横書きは Y。どちらも ExRateY )
		if (UseFont->FontAddHeight != 0)
		{
			const double add = -conv((double)(UseFont->FontAddHeight / 2) * ExRateY);
			if (Vertical) sx = add; else sy = add;
		}
	}
	else
	{
		// 代替フォント：ずらす量 × 倍率( 縦書きは、X と Y を入れ替える )
		if (Vertical)
		{
			sx = conv(DrawOffsetY * ExRateY);
			sy = conv(DrawOffsetX * ExRateX);
		}
		else
		{
			sx = conv(DrawOffsetX * ExRateX);
			sy = conv(DrawOffsetY * ExRateY);
		}
		// 代替フォントのサイズ補正の分も戻す
		if (UseFont->FontAddHeight != 0)
		{
			const double add = conv((double)(UseFont->FontAddHeight / 2) * ExRateY);
			if (Vertical) sx -= add; else sy -= add;
		}
	}
	*ShiftX = sx;
	*ShiftY = sy;
}

// ------------------------------------------------------------------------------------------------
// 描く文字のマスに、「今のフレームで使った」印を付ける( マスの番号 = 列 × 縦の数 + 行 )
// ------------------------------------------------------------------------------------------------
void TextGlyph_MarkUsed(FontGlyphCache* Cache, const FontGlyph& Glyph)
{
	if (Glyph.IsImage) return;   // 画像に置き換えた文字は、キャッシュのマスを使わない
	if (Glyph.SizeX == 0 && Glyph.SizeY == 0) return;
	const int index = Glyph.GraphIndexX * Cache->LengthCharNum + Glyph.GraphIndexY;
	if (index < 0 || index >= (int)Cache->Slots.size()) return;
	Cache->Slots[(size_t)index].UsedFrame = g_GraphicFrameSerial;
}
