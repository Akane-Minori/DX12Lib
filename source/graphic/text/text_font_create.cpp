// text_font_create.cpp : フォントの作成( Windows の部分、キャッシュ、文字1つの絵 )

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

// 文字の絵の種類( 本家の DX_FONT_SRCIMAGETYPE_* のうち、段階2bで使うもの )
enum GlyphImageType
{
	GLYPH_IMAGE_1BIT = 0,           // 1画素 1bit( 通常のフォント。行の先頭は 4 バイト境界 )
	GLYPH_IMAGE_8BIT_MAX64 = 1,     // 1画素 1バイト、濃さ 0〜64( アンチエイリアス )
	GLYPH_IMAGE_8BIT_ON_OFF = 2,    // 1画素 1バイト、0 か 0 以外( TextOut 方式 )
	GLYPH_IMAGE_8BIT_MAX255 = 3,    // 1画素 1バイト、濃さ 0〜255( 縮小方式の 16×16 )
};

// 環境依存の部分が作った、文字1つの絵( 本家の FontCacheCharImageBltToHandle に渡すもの )
struct GlyphImage
{
	int AddX;                       // 送り幅( 縮小倍率で割り、縁の分を足した後の値 )
	bool HasImage;                  // 絵があるか( スペースなどは false )
	int Type;                       // GlyphImageType
	int SizeX;                      // 絵の幅
	int SizeY;                      // 絵の高さ
	int Pitch;                      // 絵の1行のバイト数
	int DrawX;                      // 描画位置のずれ( 左 )
	int DrawY;                      // 描画位置のずれ( 上 )
	std::vector<unsigned char> Data;
};

// ------------------------------------------------------------------------------------------------
// Windows( GDI )に依存する部分( 本家の DxFontWin.cpp の CreateFontToHandle_PF など )
//   Windows 以外では、何もしないで失敗( -1 )を返す( この領域の機能は、Windows 専用 )
// ------------------------------------------------------------------------------------------------
#ifdef _WIN32

// 環境依存の情報( FontHandleData::PF )
struct FontPlatformData
{
	HDC DC;                         // フォントを選んだままにしておくデバイスコンテキスト
	HFONT Font;                     // フォント
	HFONT OldFont;                  // DC に元々選ばれていたフォント
	int TmAscent;                   // TEXTMETRIC の tmAscent( 文字の絵の上位置の計算に使う )
	HBITMAP Dib;                    // TextOut 方式で、文字を描く 8bit の画像( 最初に使うときに作る )
	HBITMAP OldBitmap;              // DC に元々選ばれていた画像
	unsigned char* DibBits;         // Dib の画素
	int DibSize;                    // Dib の幅と高さ
	GLYPHSET* Glyphset;             // フォントが持っている文字の範囲( GetFontUnicodeRanges の結果。取得できなければ nullptr )
};

// DX_CHARSET_* → GDI の文字セット( 本家の CharSetTable )
static const BYTE g_CharSetTable[DX_CHARSET_NUM] =
{
	DEFAULT_CHARSET,        // DX_CHARSET_DEFAULT
	SHIFTJIS_CHARSET,       // DX_CHARSET_SHFTJIS
	HANGUL_CHARSET,         // DX_CHARSET_HANGEUL
	CHINESEBIG5_CHARSET,    // DX_CHARSET_BIG5
	GB2312_CHARSET,         // DX_CHARSET_GB2312
	ANSI_CHARSET,           // DX_CHARSET_WINDOWS_1252
	ANSI_CHARSET,           // DX_CHARSET_ISO_IEC_8859_15
	DEFAULT_CHARSET,        // DX_CHARSET_UTF8
};

// DX_CHARSET_* → GDI の文字セット( 範囲外は DEFAULT_CHARSET。本家は範囲外を見ない )
int GraphicText_GetWinCharSet(int CharSet)
{
	if (CharSet < 0 || CharSet >= DX_CHARSET_NUM) return DEFAULT_CHARSET;
	return g_CharSetTable[CharSet];
}

// 名前が空のときに使うフォント( 本家は「ＭＳ ゴシック」 )
static const wchar_t g_MsGothic[] = { 0xFF2D, 0xFF33, 0x0020, 0x30B4, 0x30B7, 0x30C3, 0x30AF, 0x0000 };

static bool Utf8ToWide(const char* Src, wchar_t* Dest, int DestCount)
{
	if (MultiByteToWideChar(CP_UTF8, 0, Src, -1, Dest, DestCount) == 0)
	{
		Dest[0] = L'\0';
		return false;
	}
	return true;
}

// GDI のフォントを作る( 品質は常に NONANTIALIASED。アンチエイリアスは、こちらで行う )
static HFONT MakeFont(int Height, int Thick, int Italic, BYTE CharSet, const wchar_t* Name)
{
	return CreateFontW(
		Height, 0, 0, 0,
		Thick * 100,
		(DWORD)Italic, FALSE, FALSE,
		CharSet,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
		NONANTIALIASED_QUALITY, FIXED_PITCH,
		Name);
}

// 指定の名前のフォントが、指定の文字セットに存在するか調べる( 本家の EnumFontNameEx2 + 名前の比較 )
struct FontFindData
{
	const wchar_t* Name;
	bool Found;
};

static int CALLBACK FindFontProc(const LOGFONTW* LogFont, const TEXTMETRICW*, DWORD, LPARAM Param)
{
	FontFindData* data = (FontFindData*)Param;
	if (std::wcscmp(LogFont->lfFaceName, data->Name) == 0)
	{
		data->Found = true;
		return 0;   // 見つかったので、列挙を止める
	}
	return 1;
}

static bool ExistsInCharSet(const wchar_t* Name, BYTE CharSet)
{
	FontFindData data;
	data.Name = Name;
	data.Found = false;

	LOGFONTW logFont;
	std::memset(&logFont, 0, sizeof(logFont));
	logFont.lfCharSet = CharSet;
	std::wcsncpy(logFont.lfFaceName, Name, LF_FACESIZE - 1);

	HDC dc = GetDC(nullptr);
	if (dc == nullptr) return false;
	EnumFontFamiliesExW(dc, &logFont, (FONTENUMPROCW)FindFontProc, (LPARAM)&data, 0);
	ReleaseDC(nullptr, dc);
	return data.Found;
}

// 作ったものを解放する( 途中までしか作れていなくても呼べる )
static void TextPlatform_Destroy(FontHandleData* Font)
{
	FontPlatformData* pf = (FontPlatformData*)Font->PF;
	if (pf == nullptr) return;

	if (pf->DC != nullptr)
	{
		if (pf->OldBitmap != nullptr) SelectObject(pf->DC, pf->OldBitmap);
		if (pf->OldFont != nullptr) SelectObject(pf->DC, pf->OldFont);
		DeleteDC(pf->DC);
	}
	if (pf->Dib != nullptr) DeleteObject(pf->Dib);
	if (pf->Font != nullptr) DeleteObject(pf->Font);
	if (pf->Glyphset != nullptr) std::free(pf->Glyphset);
	std::free(pf);
	Font->PF = nullptr;
}

// ------------------------------------------------------------------------------------------------
// フォントの作成( 本家の CreateFontToHandle_PF )
// ------------------------------------------------------------------------------------------------
static int TextPlatform_Create(FontHandleData* Font)
{
	FontPlatformData* pf = (FontPlatformData*)std::calloc(1, sizeof(FontPlatformData));
	if (pf == nullptr) return -1;
	Font->PF = pf;

	// 大きく作って縮小する倍率
	int sampleScale = 1;
	switch (Font->FontType)
	{
	case DX_FONTTYPE_ANTIALIASING_4X4:
	case DX_FONTTYPE_ANTIALIASING_EDGE_4X4:
		sampleScale = 4;
		break;
	case DX_FONTTYPE_ANTIALIASING_8X8:
	case DX_FONTTYPE_ANTIALIASING_EDGE_8X8:
		sampleScale = 8;
		break;
	case DX_FONTTYPE_ANTIALIASING_16X16:
	case DX_FONTTYPE_ANTIALIASING_EDGE_16X16:
		sampleScale = 16;
		break;
	}
	Font->SampleScale = sampleScale;

	const int createFontSize = Font->Size * sampleScale;
	int addHeight = 0;
	int origHeight = 0;
	bool enableAddHeight = false;

	wchar_t name[LF_FACESIZE * 2];
	Utf8ToWide(Font->FontName, name, (int)(sizeof(name) / sizeof(name[0])));

	for (;;)
	{
		// 既にフォントが作られていたら削除( サイズを補正して作り直すとき )
		if (pf->Font != nullptr)
		{
			DeleteObject(pf->Font);
			pf->Font = nullptr;
		}

		if (name[0] != L'\0')
		{
			// 文字セットの指定が無かった場合で、指定の名前のフォントが、その文字セットに無ければ、DX_CHARSET_DEFAULT にする
			if (Font->DefaultCharSet)
			{
				const wchar_t* findName = (name[0] == L'@') ? &name[1] : name;
				if (!ExistsInCharSet(findName, g_CharSetTable[Font->CharSet]))
				{
					Font->CharSet = DX_CHARSET_DEFAULT;
				}
			}

			pf->Font = MakeFont(createFontSize + addHeight, Font->Thick, Font->Italic, g_CharSetTable[Font->CharSet], name);
			if (pf->Font == nullptr)
			{
				pf->Font = MakeFont(createFontSize + addHeight, Font->Thick, Font->Italic, DEFAULT_CHARSET, name);
				if (pf->Font == nullptr)
				{
					pf->Font = MakeFont(createFontSize + addHeight, Font->Thick, Font->Italic, SHIFTJIS_CHARSET, name);
					if (pf->Font == nullptr) goto ERR;
				}
			}
		}
		else
		{
			pf->Font = MakeFont(createFontSize + addHeight, Font->Thick, Font->Italic, g_CharSetTable[Font->CharSet], g_MsGothic);
			Font->FontName[0] = '\0';
		}

		// 作れなかったら、斜体なし、文字セット DEFAULT で「ＭＳ ゴシック」を試し、それも駄目なら名前なしで試す
		if (pf->Font == nullptr)
		{
			pf->Font = MakeFont(createFontSize + addHeight, Font->Thick, FALSE, DEFAULT_CHARSET, g_MsGothic);
			if (pf->Font == nullptr)
			{
				pf->Font = MakeFont(createFontSize + addHeight, Font->Thick, FALSE, DEFAULT_CHARSET, nullptr);
			}
			Font->FontName[0] = '\0';
			if (pf->Font == nullptr) goto ERR;
		}

		// 作ったフォントの、実際の名前を取得する( 名前が空でも、ここで実際の名前に書き換わる )
		{
			LOGFONTW logFont;
			std::memset(&logFont, 0, sizeof(logFont));
			GetObjectW(pf->Font, sizeof(logFont), &logFont);
			char utf8[FONT_NAME_BUFFER_SIZE];
			if (WideCharToMultiByte(CP_UTF8, 0, logFont.lfFaceName, -1, utf8, sizeof(utf8), nullptr, nullptr) == 0)
			{
				utf8[0] = '\0';
			}
			std::memcpy(Font->FontName, utf8, sizeof(utf8));
		}

		// フォントを選んだデバイスコンテキストを用意する( 以降の文字の情報の取得にも使う )
		if (pf->DC == nullptr)
		{
			pf->DC = CreateCompatibleDC(nullptr);
			if (pf->DC == nullptr) goto ERR;
		}
		{
			HFONT old = (HFONT)SelectObject(pf->DC, pf->Font);
			if (pf->OldFont == nullptr) pf->OldFont = old;
		}

		TEXTMETRICW textInfo;
		GetTextMetricsW(pf->DC, &textInfo);
		pf->TmAscent = textInfo.tmAscent;

		// 内部余白と外部余白があるときは、その分の高さを足して、一度だけ作り直す
		if (!enableAddHeight)
		{
			// 補正しない設定( SetFontUseAdjustSizeFlag )で作ったフォントは、補正しない
			if (!Font->DisableAdjustSize && textInfo.tmInternalLeading + textInfo.tmExternalLeading > 0)
			{
				origHeight = textInfo.tmHeight;
				addHeight = (int)(createFontSize / (1.0f - (float)(textInfo.tmInternalLeading + textInfo.tmExternalLeading) / textInfo.tmHeight)) - createFontSize;
				enableAddHeight = true;
				continue;
			}
			Font->FontAddHeight = 0;
		}
		else
		{
			Font->FontAddHeight = (textInfo.tmHeight - origHeight) / sampleScale;
		}

		// フォントの最大幅( 斜体は 1.35 倍 )
		if (Font->Italic)
		{
			Font->MaxWidth = (textInfo.tmMaxCharWidth * 135 / sampleScale + 4 * 135) / 100;
		}
		else
		{
			Font->MaxWidth = textInfo.tmMaxCharWidth / sampleScale + 4;
		}
		// フォントの高さ
		Font->FontHeight = textInfo.tmHeight / sampleScale + 1;
		// ベースラインから一番上までの高さ( 四捨五入 )
		Font->Ascent = textInfo.tmAscent / sampleScale;
		if (textInfo.tmAscent % sampleScale >= sampleScale / 2) Font->Ascent++;

		// GetGlyphOutline が使えるか調べる( 使えなければ TextOut 方式 )
		{
			GLYPHMETRICS gm;
			std::memset(&gm, 0, sizeof(gm));
			const MAT2 mt = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
			if (GetGlyphOutlineW(pf->DC, L' ', GGO_BITMAP, &gm, 0, nullptr, &mt) == GDI_ERROR)
			{
				Font->UseTextOut = 1;
			}
		}

		// フォントが持っている文字の範囲を取得する( 代替フォントがあるとき、文字があるかを調べるのに使う )
		pf->Glyphset = nullptr;
		{
			const DWORD dataSize = GetFontUnicodeRanges(pf->DC, nullptr);
			if (dataSize > 0)
			{
				pf->Glyphset = (GLYPHSET*)std::malloc(dataSize);
				if (pf->Glyphset == nullptr) goto ERR;
				GetFontUnicodeRanges(pf->DC, pf->Glyphset);
			}
		}

		// カーニングペアを取得する( First、Second の昇順に並べる )
		Font->KerningPairNum = 0;
		{
			const DWORD pairNum = GetKerningPairsW(pf->DC, 0, nullptr);
			if (pairNum > 0)
			{
				std::vector<KERNINGPAIR> pairs(pairNum);
				GetKerningPairsW(pf->DC, pairNum, pairs.data());

				// 本家は、同じ値のものを後ろに入れる挿入ソート。同じ結果になるよう、安定ソートにする
				std::stable_sort(pairs.begin(), pairs.end(), [](const KERNINGPAIR& a, const KERNINGPAIR& b)
				{
					const unsigned int ka = ((unsigned int)a.wFirst << 16) | a.wSecond;
					const unsigned int kb = ((unsigned int)b.wFirst << 16) | b.wSecond;
					return ka < kb;
				});

				Font->KerningPairData = (FontKerningPair*)std::calloc(pairNum, sizeof(FontKerningPair));
				if (Font->KerningPairData == nullptr) goto ERR;
				for (DWORD i = 0; i < pairNum; i++)
				{
					Font->KerningPairData[i].First = pairs[i].wFirst;
					Font->KerningPairData[i].Second = pairs[i].wSecond;
					Font->KerningPairData[i].KernAmount = (pairs[i].iKernAmount + (sampleScale >> 2)) / sampleScale;
				}
				Font->KerningPairNum = pairNum;
			}
		}
		break;
	}
	return 0;

ERR:
	// 呼び出し側( TextGlyph_Setup )が、TextGlyph_Cleanup で、残りを解放する
	return -1;
}

// ------------------------------------------------------------------------------------------------
// TextOut 方式で、文字を描くための 8bit の画像を用意する( 本家の SetupFontCache_PF と Timing0 )
//   幅と高さは MaxWidth。文字色は白、背景は黒( 塗りつぶし )。256 階調のグレーのパレット
// ------------------------------------------------------------------------------------------------
static bool EnsureTextOutDib(FontHandleData* Font, FontPlatformData* pf)
{
	if (pf->Dib != nullptr) return true;

	struct
	{
		BITMAPINFOHEADER Header;
		RGBQUAD Palette[256];
	} info;
	std::memset(&info, 0, sizeof(info));
	info.Header.biSize = sizeof(BITMAPINFOHEADER);
	info.Header.biWidth = Font->MaxWidth;
	info.Header.biHeight = -Font->MaxWidth;    // 上から下へ並べる
	info.Header.biPlanes = 1;
	info.Header.biBitCount = 8;
	info.Header.biCompression = BI_RGB;
	info.Header.biClrUsed = 256;
	for (int i = 0; i < 256; i++)
	{
		info.Palette[i].rgbRed = (BYTE)i;
		info.Palette[i].rgbGreen = (BYTE)i;
		info.Palette[i].rgbBlue = (BYTE)i;
	}

	void* bits = nullptr;
	pf->Dib = CreateDIBSection(pf->DC, (const BITMAPINFO*)&info, DIB_RGB_COLORS, &bits, nullptr, 0);
	if (pf->Dib == nullptr || bits == nullptr) return false;
	pf->DibBits = (unsigned char*)bits;
	pf->DibSize = Font->MaxWidth;

	HBITMAP old = (HBITMAP)SelectObject(pf->DC, pf->Dib);
	if (pf->OldBitmap == nullptr) pf->OldBitmap = old;
	SetTextColor(pf->DC, RGB(255, 255, 255));
	SetBkColor(pf->DC, RGB(0, 0, 0));
	SetBkMode(pf->DC, OPAQUE);
	return true;
}

// ------------------------------------------------------------------------------------------------
// 文字1つの情報と絵( 本家の FontCacheCharAddToHandle_Timing1_PF )
//   GetGlyphOutline が使えるフォント：送り幅は gmCellIncX を縮小倍率で割って四捨五入し、縁つきは縁の2倍を足す
//     通常は GGO_BITMAP( 1bit )、アンチエイリアスは GGO_GRAY8_BITMAP( 65 階調 )
//     絵の上位置 = tmAscent - gmptGlyphOrigin.y
//   TextOut 方式のフォント：送り幅は GetTextExtentPoint32 の幅。絵は 8bit( 0 か 0 以外 )
//   縮小方式( 4×4、8×8、16×16 )：倍率の大きさで GGO_BITMAP( 1bit )を取り、倍率四方の画素ごとに、立っている画素を数えて縮める
//     ( 4×4 は 数 × 4、8×8 は 数 で 0〜64、16×16 は 数( 255 まで )で 0〜255 )。縮めた絵の大きさと位置は、本家の式
// ------------------------------------------------------------------------------------------------
static int TextPlatform_GetGlyph(FontHandleData* Font, unsigned int CharCode, GlyphImage* Out)
{
	Out->AddX = 0;
	Out->HasImage = false;
	Out->Type = GLYPH_IMAGE_1BIT;
	Out->SizeX = 0;
	Out->SizeY = 0;
	Out->Pitch = 0;
	Out->DrawX = 0;
	Out->DrawY = 0;
	Out->Data.clear();

	FontPlatformData* pf = (FontPlatformData*)Font->PF;
	if (pf == nullptr || pf->DC == nullptr) return -1;

	// スペースでない場合で、且つ代替フォントが登録されている場合は、フォントに文字が存在するか調べる( 本家の FontCacheCharAddToHandle_Timing1_PF )
	if (CharCode != L' ' && CharCode != 0x3000 && Font->SubstitutionInfoNum > 0 && pf->Glyphset != nullptr)
	{
		const GLYPHSET* set = pf->Glyphset;
		DWORD i;
		for (i = 0; i < set->cRanges; i++)
		{
			const WCRANGE& range = set->ranges[i];
			if ((DWORD)range.wcLow <= CharCode && (DWORD)(range.wcLow + range.cGlyphs) > CharCode) break;
		}
		if (i == set->cRanges) return -1;
	}

	// UTF-16 にする
	wchar_t str[4];
	int strLength;
	if (CharCode > 0xFFFF)
	{
		const unsigned int v = CharCode - 0x10000;
		str[0] = (wchar_t)(0xD800 + (v >> 10));
		str[1] = (wchar_t)(0xDC00 + (v & 0x3FF));
		strLength = 2;
	}
	else
	{
		str[0] = (wchar_t)CharCode;
		strLength = 1;
	}

	// 縁つきのフォントは、縁の分( 両側 )だけ送り幅が増える
	const int edgeAdd = (Font->FontType & DX_FONTTYPE_EDGE) ? Font->EdgeSize * 2 : 0;
	// 絵を作るのは、縁なしのフォントと、縁つきのフォント( 縁の太さは何でも )。縮小方式も含む( 斜体は、段階4の続き )
	const bool edgeNormal = (Font->FontType & DX_FONTTYPE_EDGE) != 0 && Font->EdgeSize >= 1;
	const bool needImage = !(Font->FontType & DX_FONTTYPE_EDGE) || edgeNormal;

	if (Font->UseTextOut)
	{
		SIZE size;
		if (!GetTextExtentPoint32W(pf->DC, str, strLength, &size)) return -1;
		Out->AddX = size.cx + edgeAdd;
		if (!needImage) return 0;

		if (!EnsureTextOutDib(Font, pf)) return -1;
		const int width = std::min<int>(size.cx, pf->DibSize);
		const int height = std::min<int>(size.cy, pf->DibSize);
		if (width <= 0 || height <= 0) return 0;

		TextOutW(pf->DC, 0, 0, str, strLength);
		GdiFlush();

		const int dibPitch = (pf->DibSize + 3) / 4 * 4;
		Out->Data.resize((size_t)width * height);
		for (int y = 0; y < height; y++)
		{
			std::memcpy(&Out->Data[(size_t)y * width], pf->DibBits + (size_t)y * dibPitch, (size_t)width);
		}
		Out->HasImage = true;
		Out->Type = GLYPH_IMAGE_8BIT_ON_OFF;
		Out->SizeX = width;
		Out->SizeY = height;
		Out->Pitch = width;
		return 0;
	}

	// GetGlyphOutline( 0xFFFF を超える文字は、グリフ番号が要る。まだ未対応 )
	if (CharCode > 0xFFFF) return -1;

	bool antialias = false;
	UINT getType = GGO_BITMAP;
	switch (Font->FontType)
	{
	case DX_FONTTYPE_ANTIALIASING:
	case DX_FONTTYPE_ANTIALIASING_EDGE:
		getType = GGO_GRAY8_BITMAP;
		antialias = true;
		break;
	}

	GLYPHMETRICS gm;
	std::memset(&gm, 0, sizeof(gm));
	const MAT2 mt = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
	const DWORD dataSize = GetGlyphOutlineW(pf->DC, CharCode, getType, &gm, 0, nullptr, &mt);
	if (dataSize == GDI_ERROR) return -1;

	// 縮小方式のフォントは、大きく作った分を、倍率で割って四捨五入する( 本家と同じ式 )
	const int scale = Font->SampleScale;
	Out->AddX = (gm.gmCellIncX + (scale >> 2)) / scale + edgeAdd;

	// 絵が無い( スペースなど )か、絵を作らないフォントは、ここまで
	if (!needImage || dataSize == 0) return 0;

	Out->Data.resize(dataSize);
	if (GetGlyphOutlineW(pf->DC, CharCode, getType, &gm, dataSize, Out->Data.data(), &mt) == GDI_ERROR) return -1;

	// 1行のバイト数( 4 バイト境界 )
	const int pitch = antialias ? (int)((gm.gmBlackBoxX + 3) / 4 * 4) : (int)(((gm.gmBlackBoxX + 7) / 8 + 3) / 4 * 4);
	if (pitch <= 0) return -1;

	if (scale > 1)
	{
		// 縮小方式：1bit の絵を、scale 四方の画素ごとに数えて縮める
		//   行は、行の上端( 0 )から scale ごとに区切る( 絵の上位置 imageDrawY を scale で割った余り mod だけ、上に空きがあるものとする )。
		//   列は、絵の左端から scale ごとに区切る。本家は、負の位置を符号なしで割るので、負のときは、床の割り算にする
		const int srcW = (int)gm.gmBlackBoxX;
		const int srcH = (int)(dataSize / (DWORD)pitch);
		const int imageDrawX = gm.gmptGlyphOrigin.x;
		const int imageDrawY = pf->TmAscent - gm.gmptGlyphOrigin.y;
		const int drawY = imageDrawY >= 0 ? imageDrawY / scale : -((-imageDrawY + scale - 1) / scale);
		const int mod = imageDrawY - drawY * scale;
		const int sizeX = (srcW + scale - 1) / scale;
		const int sizeY = (srcH + mod + scale - 1) / scale;
		if (sizeX <= 0 || sizeY <= 0) return 0;

		std::vector<unsigned char> scaled((size_t)sizeX * sizeY, 0);
		const unsigned char* src = Out->Data.data();
		for (int oy = 0; oy < sizeY; oy++)
		{
			for (int ox = 0; ox < sizeX; ox++)
			{
				int count = 0;
				for (int r = oy * scale - mod; r < oy * scale - mod + scale; r++)
				{
					if (r < 0 || r >= srcH) continue;
					const unsigned char* line = src + (size_t)r * pitch;
					for (int c = ox * scale; c < ox * scale + scale && c < srcW; c++)
					{
						if ((line[c >> 3] >> (7 - (c & 7))) & 1) count++;
					}
				}
				int v = count;
				if (scale == 4) v = count << 2;               // 0〜16 → 0〜64
				else if (scale == 16 && v > 255) v = 255;     // 0〜256 → 0〜255
				scaled[(size_t)oy * sizeX + ox] = (unsigned char)v;
			}
		}
		Out->Data.swap(scaled);
		Out->HasImage = true;
		Out->Type = scale == 16 ? GLYPH_IMAGE_8BIT_MAX255 : GLYPH_IMAGE_8BIT_MAX64;
		Out->SizeX = sizeX;
		Out->SizeY = sizeY;
		Out->Pitch = sizeX;
		Out->DrawX = (imageDrawX + (scale >> 2)) / scale;
		Out->DrawY = drawY;
		return 0;
	}

	Out->HasImage = true;
	Out->Type = antialias ? GLYPH_IMAGE_8BIT_MAX64 : GLYPH_IMAGE_1BIT;
	Out->SizeX = (int)gm.gmBlackBoxX;
	Out->SizeY = (int)(dataSize / (DWORD)pitch);
	Out->Pitch = pitch;
	Out->DrawX = gm.gmptGlyphOrigin.x;
	Out->DrawY = pf->TmAscent - gm.gmptGlyphOrigin.y;
	return 0;
}

// テクスチャの一部を、RGBA の画素で書き換える
static int TextPlatform_UpdateRegion(int GrHandle, int X, int Y, int Width, int Height, const unsigned char* Rgba, int SrcPitch)
{
	return GraphicImage_UpdateRegion(GrHandle, X, Y, Width, Height, Rgba, SrcPitch);
}

#else   // _WIN32

static int TextPlatform_Create(FontHandleData*) { return -1; }
static void TextPlatform_Destroy(FontHandleData*) {}
static int TextPlatform_GetGlyph(FontHandleData*, unsigned int, GlyphImage*) { return -1; }
static int TextPlatform_UpdateRegion(int, int, int, int, int, const unsigned char*, int) { return -1; }

#endif  // _WIN32



// ------------------------------------------------------------------------------------------------
// フォントの作成と削除
// ------------------------------------------------------------------------------------------------
int TextGlyph_Setup(FontHandleData* Font)
{
	Font->Space = 0;
	Font->KerningPairData = nullptr;
	Font->KerningPairNum = 0;
	Font->PF = nullptr;
	Font->UsePremulAlpha = g_UsePremulAlphaFlag;
	Font->SubstitutionInfoNum = 0;
	Font->ImageNum = 0;

	Font->GlyphCache = new (std::nothrow) FontGlyphCache;
	if (Font->GlyphCache == nullptr) return -1;
	Font->GlyphCache->Index = 0;
	Font->GlyphCache->LayoutReady = false;
	Font->GlyphCache->Graph = -1;
	Font->GlyphCache->Dirty = false;

	if (TextPlatform_Create(Font) != 0)
	{
		TextGlyph_Cleanup(Font);
		return -1;
	}

	// TextOut 方式のフォントは、アンチエイリアスにできない( 本家の SetupFontCache_PF )
	if (Font->UseTextOut)
	{
		Font->FontType = (Font->FontType & DX_FONTTYPE_EDGE) ? DX_FONTTYPE_EDGE : DX_FONTTYPE_NORMAL;
	}

	// 文字のマスの大きさを決める( 本家の SetupFontCache の冒頭 )
	// 縁つきは、縁の分( 両側 )だけ増やす
	if (Font->FontType & DX_FONTTYPE_EDGE) Font->MaxWidth += Font->EdgeSize * 2;
	// 最大幅を 8 の倍数にする
	Font->MaxWidth = (Font->MaxWidth + 7) / 8 * 8;
	if (Font->FontType & DX_FONTTYPE_EDGE) Font->FontHeight += Font->EdgeSize * 2;
	// 高さを 2 の倍数にする
	Font->FontHeight = (Font->FontHeight + 1) / 2 * 2;
	// 高さの方が最大幅より大きかったら、最大幅を高さにする
	if (Font->MaxWidth < Font->FontHeight) Font->MaxWidth = Font->FontHeight;
	return 0;
}

void TextGlyph_Cleanup(FontHandleData* Font)
{
	// SetFontLostFlag で指定された変数に、削除を知らせる
	if (Font->LostFlag != nullptr) *Font->LostFlag = 1;
	TextPlatform_Destroy(Font);
	if (Font->KerningPairData != nullptr)
	{
		std::free(Font->KerningPairData);
		Font->KerningPairData = nullptr;
	}
	Font->KerningPairNum = 0;
	if (Font->GlyphCache != nullptr)
	{
		// キャッシュのテクスチャを削除( 画像が既に無ければ、何もしない )
		int w, h;
		if (Font->GlyphCache->Graph >= 0 && GetGraphSize(Font->GlyphCache->Graph, &w, &h) == 0)
		{
			DeleteGraph(Font->GlyphCache->Graph);
		}
		delete Font->GlyphCache;
		Font->GlyphCache = nullptr;
	}
}

// ------------------------------------------------------------------------------------------------
// キャッシュの大きさと、入る文字の数を決める( 本家の SetupFontCache のテクスチャ使用時 )
//   8x8 から始めて、縦と横を交互に 2 倍にしていく。次のどれかで止める：
//     入る文字数が 2024 以上( 2024 にする )、面積が画面の 85% 以上で 10 文字以上入る、最大の大きさ( 8192 )に達した
// ------------------------------------------------------------------------------------------------
bool SetupCacheLayout(FontHandleData* Font, FontGlyphCache* Cache)
{
	if (Cache->LayoutReady) return true;
	const int maxWidth = Font->MaxWidth;
	if (maxWidth <= 0) return false;

	int screenW = 640, screenH = 480, colorBit = 0;
	if (GetScreenState(&screenW, &screenH, &colorBit) != 0 || screenW <= 0 || screenH <= 0)
	{
		screenW = 640;
		screenH = 480;
	}
	const int screenArea85per = screenW * screenH * 85 / 100;

	const int maxSizeW = 8192;
	const int maxSizeH = 8192;
	const int maxCharNum = 2024;    // 本家の FONT_CACHE_MAXNUM

	int cx = 8, cy = 8;
	int charNum = 0;
	for (;;)
	{
		charNum = (cx / maxWidth) * (cy / maxWidth);
		if (charNum >= maxCharNum)
		{
			charNum = maxCharNum;
			break;
		}
		// 面積が画面の 85% 以上で、10 文字以上入るなら終わり
		if (cx * cy >= screenArea85per && charNum >= 10) break;
		// 最大の大きさなら終わり
		if (cx >= maxSizeW && cy >= maxSizeH) break;

		// 大きさを 2 倍にする
		if (cx >= maxSizeW) cy <<= 1;
		else if (cy >= maxSizeH) cx <<= 1;
		else if (cx > cy) cy <<= 1;
		else cx <<= 1;
	}
	if (charNum <= 0) return false;

	Cache->CacheHalf = cx;
	Cache->CacheWidth = (Font->FontType & DX_FONTTYPE_EDGE) ? cx * 2 : cx;
	Cache->CacheHeight = cy;
	Cache->LengthCharNum = cy / maxWidth;

	// マスの位置を決める( i 番目のマスは、i / 縦の数 列目の、i % 縦の数 行目 )
	Cache->Slots.assign((size_t)charNum, FontGlyphSlot());
	for (int i = 0; i < charNum; i++)
	{
		Cache->Slots[(size_t)i].Valid = false;
		Cache->Slots[(size_t)i].Code = 0;
		std::memset(&Cache->Slots[(size_t)i].Glyph, 0, sizeof(FontGlyph));
		Cache->Slots[(size_t)i].Glyph.GraphIndexX = i / Cache->LengthCharNum;
		Cache->Slots[(size_t)i].Glyph.GraphIndexY = i % Cache->LengthCharNum;
	}
	Cache->Index = 0;
	Cache->Map.clear();
	Cache->LayoutReady = true;
	return true;
}

// 文字のキャッシュのテクスチャを用意する( 無い、または画像が失われていたら作り直す。作り直したら、文字は全部無効 )
static bool EnsureCacheTexture(FontHandleData* Font, FontGlyphCache* Cache)
{
	if (!SetupCacheLayout(Font, Cache)) return false;

	int w, h;
	if (Cache->Graph >= 0)
	{
		if (GetGraphSize(Cache->Graph, &w, &h) == 0) return true;
		// 画像が失われていた( InitGraph など )。文字を全部無効にして、作り直す
		Cache->Graph = -1;
		Cache->Map.clear();
		for (size_t i = 0; i < Cache->Slots.size(); i++)
		{
			Cache->Slots[i].Valid = false;
			Cache->Slots[i].UsedFrame = 0;
		}
		Cache->Index = 0;
	}

	Cache->Graph = MakeGraph(Cache->CacheWidth, Cache->CacheHeight, FALSE);
	if (Cache->Graph < 0) return false;

	// 控えを、何も描いていない状態にする( 乗算済みαなら全て 0、そうでなければ、白で透明 )
	Cache->Pixels.assign((size_t)Cache->CacheWidth * Cache->CacheHeight * 4, Font->UsePremulAlpha ? 0 : 255);
	if (!Font->UsePremulAlpha)
	{
		for (size_t i = 3; i < Cache->Pixels.size(); i += 4) Cache->Pixels[i] = 0;
	}
	Cache->Dirty = true;
	Cache->DirtyLeft = 0;
	Cache->DirtyTop = 0;
	Cache->DirtyRight = Cache->CacheWidth;
	Cache->DirtyBottom = Cache->CacheHeight;
	return true;
}

// 1画素を、控えに書く
static inline void PutPixel(unsigned char* Dest, int R, int G, int B, int A)
{
	Dest[0] = (unsigned char)R;
	Dest[1] = (unsigned char)G;
	Dest[2] = (unsigned char)B;
	Dest[3] = (unsigned char)A;
}

// 縁の形( 本家の _FontEdgePattern。縁の太さ 2〜4 )。太さ 1 は、テクスチャ方式では 3x3 の全部( 8 近傍 )
static const unsigned char g_FontEdgePattern[4][9][9] =
{
	{	// 1( 使わない。テクスチャ方式は、3x3 の全部 )
		{0,1,0},
		{1,1,1},
		{0,1,0},
	},
	{	// 2
		{0,1,1,1,0},
		{1,1,1,1,1},
		{1,1,1,1,1},
		{1,1,1,1,1},
		{0,1,1,1,0},
	},
	{	// 3
		{0,0,0,1,0,0,0},
		{0,1,1,1,1,1,0},
		{0,1,1,1,1,1,0},
		{1,1,1,1,1,1,1},
		{0,1,1,1,1,1,0},
		{0,1,1,1,1,1,0},
		{0,0,0,1,0,0,0},
	},
	{	// 4
		{0,0,1,1,1,1,1,0,0},
		{0,1,1,1,1,1,1,1,0},
		{1,1,1,1,1,1,1,1,1},
		{1,1,1,1,1,1,1,1,1},
		{1,1,1,1,1,1,1,1,1},
		{1,1,1,1,1,1,1,1,1},
		{1,1,1,1,1,1,1,1,1},
		{0,1,1,1,1,1,1,1,0},
		{0,0,1,1,1,1,1,0,0},
	},
};

// 縁の形の 1 マスが立っているか( dx、dy は -EdgeSize〜EdgeSize )
//   太さ 1〜4：本家の表。5 以上：半径 EdgeSize の円の中( 本家は円の画像を作るが、CPU の画像処理は使わないので、式で判定する。
//   円のふちの数画素は、本家と違うかもしれない )
static inline bool EdgePatternOn(int EdgeSize, int dx, int dy)
{
	if (EdgeSize == 1) return true;
	if (EdgeSize > 4) return dx * dx + dy * dy <= EdgeSize * EdgeSize;
	return g_FontEdgePattern[EdgeSize - 1][dy + EdgeSize][dx + EdgeSize] != 0;
}

// 反映する範囲に、マスを加える( 本家の FontTextureCacheAddUpdateRect )。縁つきは、右半分( 縁 )のマスまで含める
static void AddDirtyCell(FontHandleData* Font, FontGlyphCache* Cache, int CellX, int CellY)
{
	const int mw = Font->MaxWidth;
	const int right = CellX + mw + ((Font->FontType & DX_FONTTYPE_EDGE) ? Cache->CacheHalf : 0);
	if (!Cache->Dirty)
	{
		Cache->DirtyLeft = CellX;
		Cache->DirtyTop = CellY;
		Cache->DirtyRight = right;
		Cache->DirtyBottom = CellY + mw;
		Cache->Dirty = true;
	}
	else
	{
		Cache->DirtyLeft = std::min(Cache->DirtyLeft, CellX);
		Cache->DirtyTop = std::min(Cache->DirtyTop, CellY);
		Cache->DirtyRight = std::max(Cache->DirtyRight, right);
		Cache->DirtyBottom = std::max(Cache->DirtyBottom, CellY + mw);
	}
}

// 文字の絵を、マスに書く( 本家の FontCacheCharImageBltToHandle のテクスチャ使用時 )
//   マスを初期化( 乗算済みα：全て 0、そうでなければ白で透明 )して、1 ドット右下から絵を書く
//   濃さ → αは、1bit と on/off：255( なければ 0 )、65 階調：( 濃さ - 1 ) × 4。乗算済みαは、色にも掛ける
//   縁つき( 通常 )：左半分に本体を ( EdgeSize, EdgeSize ) ずらして書き、右半分の同じ座標に、
//     本体の画素を縁の形でふくらませた画素から、本体の画素を除いたものを書く
//   縁つき( アンチエイリアス )：本家の MAX64 の枝( 32bit )。本体は濃さ s をそのまま置き、縁は、
//     本体の s > 0 の画素ごとに、縁の形の各マスへ e = e + ( ( 64 - e ) × s >> 6 ) を重ねる( 太さ 1 は、中心を除く 8 マス。5 以上は円 )。
//     αへの変換は 4 × 濃さ - 1( 縁なしの ( 濃さ - 1 ) × 4 とは違う。本家の表 NumConvTable )。本体が 64 の画素は、縁を 0 にする
//     MAX255( 縮小方式の 16×16 )は、重ねが e + ( ( 255 - e ) × s >> 8 )、αは濃さそのまま( 縁も消さない )
static void WriteGlyphCell(FontHandleData* Font, FontGlyphCache* Cache, const FontGlyph& Glyph, const GlyphImage& Image)
{
	const int mw = Font->MaxWidth;
	const int pitch = Cache->CacheWidth * 4;
	const int cellX = Glyph.GraphIndexX * mw;
	const int cellY = Glyph.GraphIndexY * mw;
	const bool premul = Font->UsePremulAlpha != 0;
	const bool edge = (Font->FontType & DX_FONTTYPE_EDGE) != 0;
	const int halfOffset = edge ? Cache->CacheHalf : 0;

	// マスの初期化( 縁つきは、右半分も )
	for (int half = 0; half < (edge ? 2 : 1); half++)
	{
		for (int y = 0; y < mw; y++)
		{
			unsigned char* row = &Cache->Pixels[(size_t)(cellY + y) * pitch + (size_t)(cellX + half * halfOffset) * 4];
			for (int x = 0; x < mw; x++) PutPixel(row + x * 4, premul ? 0 : 255, premul ? 0 : 255, premul ? 0 : 255, 0);
		}
	}

	if (Image.HasImage && edge && (Image.Type == GLYPH_IMAGE_8BIT_MAX64 || Image.Type == GLYPH_IMAGE_8BIT_MAX255))
	{
		// 縁つき( アンチエイリアス )：本体 = body、縁 = edgeValue( 濃さ。MAX64 は 0〜64、MAX255 は 0〜255 )を作ってから、αにする
		const bool max255 = Image.Type == GLYPH_IMAGE_8BIT_MAX255;
		const int e = Font->EdgeSize;
		const int width = std::min(Image.SizeX + e * 2, mw - 1);
		const int height = std::min(Image.SizeY + e * 2, mw - 1);
		std::vector<unsigned char> body((size_t)width * height, 0);
		std::vector<unsigned char> edgeValue((size_t)width * height, 0);
		const unsigned char* src = Image.Data.data();
		for (int y = 0; y < Image.SizeY; y++)
		{
			const unsigned char* line = src + (size_t)y * Image.Pitch;
			for (int x = 0; x < Image.SizeX; x++)
			{
				const int s = line[x];
				if (s == 0) continue;
				const int bx = x + e;
				const int by = y + e;
				if (bx < width && by < height) body[(size_t)by * width + bx] = (unsigned char)s;
				for (int dy = -e; dy <= e; dy++)
				{
					for (int dx = -e; dx <= e; dx++)
					{
						if (e == 1 ? (dx == 0 && dy == 0) : !EdgePatternOn(e, dx, dy)) continue;
						const int ex = bx + dx;
						const int ey = by + dy;
						if (ex < 0 || ex >= width || ey < 0 || ey >= height) continue;
						unsigned char& v = edgeValue[(size_t)ey * width + ex];
						v = max255 ? (unsigned char)(v + (((255 - v) * s) >> 8)) : (unsigned char)(v + (((64 - v) * s) >> 6));
					}
				}
			}
		}
		// 濃さ → α( 本家の NumConvTable：0 は 0、1〜64 は 4 × 濃さ - 1 )
		//   MAX255 は、濃さがそのままα( 本体が 255 でも、縁は消さない )
		auto toAlpha = [max255](int v) -> int { return max255 ? v : (v == 0 ? 0 : v * 4 - 1); };
		for (int y = 0; y < height; y++)
		{
			unsigned char* bodyRow = &Cache->Pixels[(size_t)(cellY + 1 + y) * pitch + (size_t)(cellX + 1) * 4];
			unsigned char* edgeRow = &Cache->Pixels[(size_t)(cellY + 1 + y) * pitch + (size_t)(cellX + halfOffset + 1) * 4];
			for (int x = 0; x < width; x++)
			{
				const int b = body[(size_t)y * width + x];
				const int ev = (!max255 && b == 64) ? 0 : edgeValue[(size_t)y * width + x];
				const int ba = toAlpha(b);
				const int ea = toAlpha(ev);
				if (premul)
				{
					if (ba != 0) PutPixel(bodyRow + x * 4, ba, ba, ba, ba);
					if (ea != 0) PutPixel(edgeRow + x * 4, ea, ea, ea, ea);
				}
				else
				{
					if (ba != 0) PutPixel(bodyRow + x * 4, 255, 255, 255, ba);
					if (ea != 0) PutPixel(edgeRow + x * 4, 255, 255, 255, ea);
				}
			}
		}
	}
	else if (Image.HasImage && edge)
	{
		// 縁つき( 1bit と on/off だけ )。本体は、元の絵の左上を ( E, E ) とした W x H の範囲に置く
		const int e = Font->EdgeSize;
		const int width = std::min(Image.SizeX + e * 2, mw - 1);
		const int height = std::min(Image.SizeY + e * 2, mw - 1);
		std::vector<unsigned char> body((size_t)width * height, 0);
		std::vector<unsigned char> edgeMask((size_t)width * height, 0);
		const unsigned char* src = Image.Data.data();
		for (int y = 0; y < Image.SizeY; y++)
		{
			const unsigned char* line = src + (size_t)y * Image.Pitch;
			for (int x = 0; x < Image.SizeX; x++)
			{
				const bool on = (Image.Type == GLYPH_IMAGE_1BIT) ? (((line[x >> 3] >> (7 - (x & 7))) & 1) != 0) : (line[x] != 0);
				if (!on) continue;
				const int bx = x + e;
				const int by = y + e;
				if (bx < width && by < height) body[(size_t)by * width + bx] = 1;
				for (int dy = -e; dy <= e; dy++)
				{
					for (int dx = -e; dx <= e; dx++)
					{
						if (!EdgePatternOn(e, dx, dy)) continue;
						const int ex = bx + dx;
						const int ey = by + dy;
						if (ex >= 0 && ex < width && ey >= 0 && ey < height) edgeMask[(size_t)ey * width + ex] = 1;
					}
				}
			}
		}
		for (int y = 0; y < height; y++)
		{
			unsigned char* bodyRow = &Cache->Pixels[(size_t)(cellY + 1 + y) * pitch + (size_t)(cellX + 1) * 4];
			unsigned char* edgeRow = &Cache->Pixels[(size_t)(cellY + 1 + y) * pitch + (size_t)(cellX + halfOffset + 1) * 4];
			for (int x = 0; x < width; x++)
			{
				if (body[(size_t)y * width + x]) PutPixel(bodyRow + x * 4, 255, 255, 255, 255);
				else if (edgeMask[(size_t)y * width + x]) PutPixel(edgeRow + x * 4, 255, 255, 255, 255);
			}
		}
	}
	else if (Image.HasImage)
	{
		// マスからはみ出さないように、幅と高さを制限する( 1 ドット右下から書くので、mw - 1 まで )
		const int width = std::min(Image.SizeX, mw - 1);
		const int height = std::min(Image.SizeY, mw - 1);
		const unsigned char* src = Image.Data.data();
		for (int y = 0; y < height; y++)
		{
			unsigned char* dest = &Cache->Pixels[(size_t)(cellY + 1 + y) * pitch + (size_t)(cellX + 1) * 4];
			const unsigned char* line = src + (size_t)y * Image.Pitch;
			for (int x = 0; x < width; x++)
			{
				switch (Image.Type)
				{
				case GLYPH_IMAGE_1BIT:
					if ((line[x >> 3] >> (7 - (x & 7))) & 1) PutPixel(dest + x * 4, 255, 255, 255, 255);
					break;

				case GLYPH_IMAGE_8BIT_ON_OFF:
					if (line[x] != 0) PutPixel(dest + x * 4, 255, 255, 255, 255);
					break;

				case GLYPH_IMAGE_8BIT_MAX64:
				{
					const int v = line[x];
					if (v == 0) break;
					if (premul)
					{
						const int c = (v >= 64) ? 255 : (v << 2);
						PutPixel(dest + x * 4, c, c, c, c);
					}
					else
					{
						PutPixel(dest + x * 4, 255, 255, 255, (v - 1) << 2);
					}
					break;
				}

				case GLYPH_IMAGE_8BIT_MAX255:
				{
					// 濃さがそのままα( 本家：乗算済みαは、色にも同じ値 )
					const int v = line[x];
					if (v == 0) break;
					if (premul) PutPixel(dest + x * 4, v, v, v, v);
					else PutPixel(dest + x * 4, 255, 255, 255, v);
					break;
				}
				}
			}
		}
	}

	AddDirtyCell(Font, Cache, cellX, cellY);
}

// ------------------------------------------------------------------------------------------------
// 文字の情報( キャッシュに無ければ、環境依存の部分に聞いて、マスに入れる )
//   テクスチャが用意できないときは、送り幅だけ返す( キャッシュには入れない )
// ------------------------------------------------------------------------------------------------
bool TextGlyph_Get(FontHandleData* Font, unsigned int CharCode, FontGlyph* Glyph)
{
	FontGlyphCache* cache = Font->GlyphCache;
	if (cache == nullptr) return false;

	bool textureReady = EnsureCacheTexture(Font, cache);

	if (textureReady)
	{
		auto it = cache->Map.find(CharCode);
		if (it != cache->Map.end())
		{
			*Glyph = cache->Slots[(size_t)it->second].Glyph;
			return true;
		}
	}

	GlyphImage image;
	if (TextPlatform_GetGlyph(Font, CharCode, &image) != 0) return false;

	if (!textureReady)
	{
		std::memset(Glyph, 0, sizeof(FontGlyph));
		Glyph->AddX = image.AddX;
		return true;
	}

	// 次のマスを使う。ただし、今のフレームで描いたマスは、上書きしない( まだ GPU に出ていない描画が、そのマスを指しているため )。
	// その場合は、次のマスへ進む。全部のマスが今のフレームで使われていたら、絵は作れない( 送り幅だけ返す )
	{
		const int slotNum = (int)cache->Slots.size();
		int tries = 0;
		while (tries < slotNum && cache->Slots[(size_t)cache->Index].UsedFrame == g_GraphicFrameSerial)
		{
			cache->Index++;
			if (cache->Index == slotNum) cache->Index = 0;
			tries++;
		}
		if (tries == slotNum)
		{
			std::memset(Glyph, 0, sizeof(FontGlyph));
			Glyph->AddX = image.AddX;
			return true;
		}
	}

	// 前に入っていた文字は、無効にする
	FontGlyphSlot& slot = cache->Slots[(size_t)cache->Index];
	if (slot.Valid) cache->Map.erase(slot.Code);
	slot.UsedFrame = 0;

	slot.Valid = true;
	slot.Code = CharCode;
	slot.Glyph.AddX = image.AddX;
	if (image.HasImage)
	{
		slot.Glyph.SizeX = image.SizeX;
		slot.Glyph.SizeY = image.SizeY;
		slot.Glyph.DrawX = image.DrawX;
		slot.Glyph.DrawY = image.DrawY;
	}
	else
	{
		slot.Glyph.SizeX = 0;
		slot.Glyph.SizeY = 0;
		slot.Glyph.DrawX = 0;
		slot.Glyph.DrawY = 0;
	}
	WriteGlyphCell(Font, cache, slot.Glyph, image);
	// 縁つきは、縁の分( 両側 )だけ、絵の大きさを増やす( 本家の「サイズ補正」。位置のずれ DrawX、DrawY は変えない )
	if ((Font->FontType & DX_FONTTYPE_EDGE) && image.HasImage)
	{
		slot.Glyph.SizeX += Font->EdgeSize * 2;
		slot.Glyph.SizeY += Font->EdgeSize * 2;
	}
	cache->Map[CharCode] = cache->Index;
	*Glyph = slot.Glyph;

	// 次に入れるマス( 一周したら 0 に戻る )
	cache->Index++;
	if (cache->Index == (int)cache->Slots.size()) cache->Index = 0;
	return true;
}

// ------------------------------------------------------------------------------------------------
// キャッシュの変更を、テクスチャへ反映する( 本家の FontTextureCacheUpdateRectApply )
// ------------------------------------------------------------------------------------------------
void TextGlyph_Flush(FontHandleData* Font)
{
	FontGlyphCache* cache = Font->GlyphCache;
	if (cache == nullptr || !cache->Dirty || cache->Graph < 0) return;

	const int left = cache->DirtyLeft;
	const int top = cache->DirtyTop;
	const int width = cache->DirtyRight - left;
	const int height = cache->DirtyBottom - top;
	const int pitch = cache->CacheWidth * 4;
	if (width > 0 && height > 0)
	{
		TextPlatform_UpdateRegion(cache->Graph, left, top, width, height,
			&cache->Pixels[(size_t)top * pitch + (size_t)left * 4], pitch);
	}
	cache->Dirty = false;
}

int TextGlyph_GetCacheGraph(FontHandleData* Font)
{
	if (Font->GlyphCache == nullptr) return -1;
	return Font->GlyphCache->Graph;
}

