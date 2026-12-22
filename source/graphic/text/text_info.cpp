// text_info.cpp : 文字列の幅・サイズ・文字情報、カーニング、フォントの取得・設定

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
// UTF-8 の文字列を、1文字ずつのコードにする( 壊れたバイトは '?' 1文字にする )
// ------------------------------------------------------------------------------------------------
void DecodeUtf8(const char* String, int Length, std::vector<unsigned int>* Codes, std::vector<int>* ByteLengths)
{
	const unsigned char* p = (const unsigned char*)String;
	const unsigned char* end = p + Length;
	while (p < end)
	{
		unsigned int c = *p;
		int bytes = 1;
		unsigned int code = '?';
		if (c < 0x80)
		{
			code = c;
		}
		else if (c >= 0xC2 && c <= 0xDF) { bytes = 2; code = c & 0x1F; }
		else if (c >= 0xE0 && c <= 0xEF) { bytes = 3; code = c & 0x0F; }
		else if (c >= 0xF0 && c <= 0xF4) { bytes = 4; code = c & 0x07; }
		else bytes = 0;

		if (bytes == 0)
		{
			code = '?';
			bytes = 1;
		}
		else if (bytes > 1)
		{
			// 後ろのバイトが揃っているか調べる
			bool ok = (end - p) >= bytes;
			for (int i = 1; ok && i < bytes; i++)
			{
				if ((p[i] & 0xC0) != 0x80) ok = false;
				else code = (code << 6) | (p[i] & 0x3F);
			}
			if (!ok)
			{
				code = '?';
				bytes = 1;
			}
		}
		Codes->push_back(code);
		if (ByteLengths != nullptr) ByteLengths->push_back(bytes);
		p += bytes;
	}
}

// ------------------------------------------------------------------------------------------------
// 文字コード形式の文字列を扱う
// ------------------------------------------------------------------------------------------------
int CharCodeUnitBytes(int CharCodeFormat)
{
	// 文字コード形式の文字列を扱う( 本家は、フォントの形式の文字列を wchar_t にしてから処理する。
	//   ここでは、1文字ずつ、Unicode のコードにする。ConvString が、本家と同じ変換をする )
	if (CharCodeFormat == DX_CHARCODEFORMAT_UTF16LE || CharCodeFormat == DX_CHARCODEFORMAT_UTF16BE) return 2;
	if (CharCodeFormat == DX_CHARCODEFORMAT_UTF32LE || CharCodeFormat == DX_CHARCODEFORMAT_UTF32BE) return 4;
	return 1;
}

int GetFontDataCharCodeFormat(const FontHandleData* Font)
{
	if (Font->UseCharCodeFormat >= 0) return Font->UseCharCodeFormat;
	return GetUseCharCodeFormat();
}

size_t StrLenCharCode(int CharCodeFormat, const char* String, size_t MaxBytes)
{
	const size_t unit = (size_t)CharCodeUnitBytes(CharCodeFormat);
	size_t n = 0;
	while (MaxBytes - n >= unit)
	{
		bool zero = true;
		for (size_t k = 0; k < unit; k++)
		{
			if (String[n + k] != '\0') { zero = false; break; }
		}
		if (zero) break;
		n += unit;
	}
	return n;
}

void DecodeCharCode(int CharCodeFormat, const char* String, int Length, std::vector<unsigned int>* Codes, std::vector<int>* ByteLengths)
{
	if (CharCodeFormat == DX_CHARCODEFORMAT_UTF8)
	{
		DecodeUtf8(String, Length, Codes, ByteLengths);
		return;
	}

	const int unit = CharCodeUnitBytes(CharCodeFormat);
	const char* p = String;
	const char* end = String + Length;

	// 文字ごとのバイト数が要らないときは、本家と同じく、文字列全体を 1 回で UTF-32LE に変換する
	// ( 本家は FONTHANDLE_TCHAR_TO_WCHAR_T_STRING_BEGIN で、文字列全体を 1 回で wchar_t にしてから処理する。
	//   長さで切る場合は、本家のマクロと同じく、後ろにヌルを足した複製を変換する )
	if (ByteLengths == nullptr && Length > 0)
	{
		static thread_local std::vector<char> srcBuffer;
		static thread_local std::vector<char> destBuffer;
		const size_t srcNeed = (size_t)Length + (size_t)unit * 8 + 16;
		const size_t destNeed = (size_t)Length * 4 + 16;
		if (srcBuffer.size() < srcNeed) srcBuffer.resize(srcNeed);
		if (destBuffer.size() < destNeed) destBuffer.resize(destNeed);
		std::memcpy(srcBuffer.data(), String, (size_t)Length);
		std::memset(srcBuffer.data() + Length, 0, (size_t)unit * 8);

		const int converted = ConvString(srcBuffer.data(), Length / unit, CharCodeFormat, destBuffer.data(), destBuffer.size(), DX_CHARCODEFORMAT_UTF32LE);
		if (converted >= 4)
		{
			// 最後の 4 バイトは、ヌル文字
			const int codeCount = converted / 4 - 1;
			Codes->reserve(Codes->size() + (size_t)codeCount);
			const unsigned char* d = (const unsigned char*)destBuffer.data();
			for (int k = 0; k < codeCount; k++, d += 4)
			{
				Codes->push_back((unsigned int)d[0] | ((unsigned int)d[1] << 8) | ((unsigned int)d[2] << 16) | ((unsigned int)d[3] << 24));
			}
			return;
		}
	}

	while (p < end)
	{
		int bytes = GetCharBytes(CharCodeFormat, p);
		unsigned int code = '?';
		if (bytes <= 0 || p + bytes > end)
		{
			// 壊れた文字、または長さで切れた文字は '?' 1文字( 1コード単位だけ進む )
			bytes = unit;
			if (p + bytes > end) bytes = (int)(end - p);
		}
		else
		{
			// 1文字を UTF-32LE にして、コードを取り出す( ConvString の長さは、コード単位の数 )
			unsigned char out[16] = {};
			if (ConvString(p, bytes / unit, CharCodeFormat, (char*)out, sizeof(out), DX_CHARCODEFORMAT_UTF32LE) >= 4)
			{
				code = (unsigned int)out[0] | ((unsigned int)out[1] << 8) | ((unsigned int)out[2] << 16) | ((unsigned int)out[3] << 24);
			}
		}
		Codes->push_back(code);
		if (ByteLengths != nullptr) ByteLengths->push_back(bytes);
		p += bytes;
	}
}

// ------------------------------------------------------------------------------------------------
// カーニング( First、Second の昇順の表から探す。無ければ 0 )
// ------------------------------------------------------------------------------------------------
int FindKerning(const FontHandleData* Font, unsigned int First, unsigned int Second)
{
	// 本家の表は 16bit の文字( wFirst、wSecond )なので、0xFFFF を超える文字には効かない
	unsigned int low = 0;
	unsigned int high = Font->KerningPairNum;
	while (low < high)
	{
		const unsigned int mid = (low + high) / 2;
		const FontKerningPair& pair = Font->KerningPairData[mid];
		if (pair.First < First || (pair.First == First && pair.Second < Second)) low = mid + 1;
		else high = mid;
	}
	if (low < Font->KerningPairNum)
	{
		const FontKerningPair& pair = Font->KerningPairData[low];
		if (pair.First == First && pair.Second == Second) return pair.KernAmount;
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 文字列の幅( 描かずに計算する )
// ------------------------------------------------------------------------------------------------
//   拡大率つき( ExRateX、ExRateY )：文字の送り、字間、カーニングに、( 縦書き ? ExRateY : ExRateX )を掛ける( 本家の ExRate )
static int StringWidthCore(FontHandleData* Font, const char* String, int Length, int VerticalFlag, double ExRateX, double ExRateY)
{
	// 文字列の幅( 本家の FontCacheStringDrawToHandleST の、DrawFlag = FALSE の枝 )
	//   '\n' で位置を 0 に戻す。文字の送りは ( AddX + Space )。文字が得られなければ Space だけ。
	//   次の文字とのカーニングを足し、位置の最大値を、整数にして返す。縦書きでも、返す値は同じ
	const double exRate = VerticalFlag ? ExRateY : ExRateX;

	// 文字列が無い、または空なら 0
	if (String == nullptr) return 0;
	const int charCodeFormat = GetFontDataCharCodeFormat(Font);
	const int realLength = (int)StrLenCharCode(charCodeFormat, String);
	if (realLength == 0) return 0;

	// 長さを決める( 負か、文字列より長ければ、ヌル文字まで )
	if (Length < 0 || Length > realLength) Length = realLength;

	// 呼ぶたびに確保しないよう、使い回す( この関数の中から、この関数は呼ばれない )
	static thread_local std::vector<unsigned int> codes;
	codes.clear();
	DecodeCharCode(charCodeFormat, String, Length, &codes);

	const int count = (int)codes.size();
	double pos = 0.0;
	double maxPos = 0.0;
	for (int i = 0; i < count; i++)
	{
		// \n を無視する設定のときは、完全に飛ばす( 本家と同じ )
		if (codes[i] == '\n' && g_IgnoreLFFlag) continue;

		// 使うフォント( 元のフォントに無い文字は、代替フォント。字間とカーニングも、使うフォントのもの。本家の UseManageData )
		FontHandleData* use = Font;
		// 画像に置き換えた文字には、カーニングは無い
		bool isImage = false;
		if (codes[i] == '\n')
		{
			pos = 0.0;
		}
		else
		{
			FontGlyph glyph;
			int drawOffsetX = 0, drawOffsetY = 0;
			if (TextGlyph_Resolve(Font, codes[i], true, &use, &drawOffsetX, &drawOffsetY, &glyph))
			{
				isImage = glyph.IsImage;
				pos += (glyph.AddX + use->Space) * exRate;
			}
			else pos += use->Space * exRate;
		}

		// カーニング( 次の文字があるときだけ )
		if (use->KerningPairNum > 0 && !isImage && i < count - 1)
		{
			pos += FindKerning(use, codes[i], codes[i + 1]) * exRate;
		}

		if (maxPos < pos) maxPos = pos;
	}

	// 文字を新しくキャッシュに入れたなら、テクスチャへ反映する( 本家の AddToHandle の最後 )
	TextGlyph_Flush(Font);
	return (int)maxPos;
}

int TextGlyph_StringWidth(FontHandleData* Font, const char* String, int Length, int VerticalFlag)
{
	return StringWidthCore(Font, String, Length, VerticalFlag, 1.0, 1.0);
}

// ------------------------------------------------------------------------------------------------
// 文字列の幅( 本家の GetDrawStringWidthToHandle_WCHAR_T )
// ------------------------------------------------------------------------------------------------
static int StringWidthToHandle(const char* String, int StrLen, int FontHandle, int VerticalFlag, double ExRateX = 1.0, double ExRateY = 1.0)
{
	// FontHandle が無効なら -1。StrLen が負か、文字列より長ければ、ヌル文字まで
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	return StringWidthCore(font, String, StrLen, VerticalFlag, ExRateX, ExRateY);
}

int GetDrawStringWidth(const char* String, int StrLen, int VerticalFlag)
{
	return StringWidthToHandle(String, StrLen, DX_DEFAULT_FONT_HANDLE, VerticalFlag);
}

int GetDrawStringWidthToHandle(const char* String, int StrLen, int FontHandle, int VerticalFlag)
{
	return StringWidthToHandle(String, StrLen, FontHandle, VerticalFlag);
}

// ------------------------------------------------------------------------------------------------
// 文字列の幅・高さ・行数
// ------------------------------------------------------------------------------------------------
static int StringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, const char* String, int StrLen, int FontHandle, int VerticalFlag, double ExRateX = 1.0, double ExRateY = 1.0)
{
	// 文字列の幅・高さ・行数( 本家の GetDrawStringSizeToHandle_WCHAR_T。描画と同じ計算を、描かずに行う )
	//   幅 = 行ごとの幅の最大値( 文字の送り + 字間 + カーニング )。高さ = 改行の数 × 行送り + ( 文字の高さ - サイズ補正 )
	//   行数 = 改行の数 + 1。縦書きは、幅と高さが入れ替わる。\n を無視する設定のときは、\n を数えない
	//   文字列が空( 長さ 0 を含む )なら、幅・高さ・行数は 0。フォントが無効なら -1
	//   戻り値は、幅( 本家は、描画位置の最大値を返す )
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;

	if (SizeX != nullptr) *SizeX = 0;
	if (SizeY != nullptr) *SizeY = 0;
	if (LineCount != nullptr) *LineCount = 0;
	if (String == nullptr) return 0;
	const int charCodeFormat = GetFontDataCharCodeFormat(font);
	const int realLength = (int)StrLenCharCode(charCodeFormat, String);
	if (realLength == 0) return 0;

	// 長さを決める( 負か、文字列より長ければ、ヌル文字まで )
	if (StrLen < 0 || StrLen > realLength) StrLen = realLength;

	std::vector<unsigned int> codes;
	codes.reserve((size_t)StrLen);
	DecodeCharCode(charCodeFormat, String, StrLen, &codes);

	const int count = (int)codes.size();
	if (count == 0) return 0;

	// 拡大率：文字の送りは ( 縦書き ? ExRateY : ExRateX )、行の送りは ( 縦書き ? ExRateX : ExRateY )( 本家と同じ )
	const double exRate = VerticalFlag ? ExRateY : ExRateX;
	const double lineRate = VerticalFlag ? ExRateX : ExRateY;
	const double lineAdd = (font->LineSpaceValid ? font->LineSpace : font->FontHeight - font->FontAddHeight) * lineRate;

	double pos = 0.0;
	double maxPos = 0.0;
	double posSub = 0.0;
	int lfCount = 0;
	for (int i = 0; i < count; i++)
	{
		if (codes[i] == '\n' && g_IgnoreLFFlag) continue;
		// 使うフォント( 元のフォントに無い文字は、代替フォント )
		FontHandleData* use = font;
		// 画像に置き換えた文字には、カーニングは無い
		bool isImage = false;
		if (codes[i] == '\n')
		{
			pos = 0.0;
			posSub += lineAdd;
			lfCount++;
		}
		else
		{
			FontGlyph glyph;
			int drawOffsetX = 0, drawOffsetY = 0;
			if (TextGlyph_Resolve(font, codes[i], true, &use, &drawOffsetX, &drawOffsetY, &glyph))
			{
				isImage = glyph.IsImage;
				pos += (glyph.AddX + use->Space) * exRate;
			}
			else pos += use->Space * exRate;
		}
		if (use->KerningPairNum > 0 && !isImage && i < count - 1) pos += FindKerning(use, codes[i], codes[i + 1]) * exRate;
		if (maxPos < pos) maxPos = pos;
	}
	// 最後の行の高さ( 本家は、行間の設定ではなく、文字の高さ - サイズ補正 を使う )
	posSub += (font->FontHeight - font->FontAddHeight) * lineRate;

	if (VerticalFlag)
	{
		if (SizeX != nullptr) *SizeX = (int)posSub;
		if (SizeY != nullptr) *SizeY = (int)maxPos;
	}
	else
	{
		if (SizeX != nullptr) *SizeX = (int)maxPos;
		if (SizeY != nullptr) *SizeY = (int)posSub;
	}
	if (LineCount != nullptr) *LineCount = lfCount + 1;

	// 文字を新しくキャッシュに入れたなら、テクスチャへ反映する
	TextGlyph_Flush(font);
	return (int)maxPos;
}

int GetDrawStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, const char* String, int StrLen, int FontHandle, int VerticalFlag)
{
	return StringSizeToHandle(SizeX, SizeY, LineCount, String, StrLen, FontHandle, VerticalFlag);
}

int GetDrawStringSize(int* SizeX, int* SizeY, int* LineCount, const char* String, int StrLen, int VerticalFlag)
{
	return StringSizeToHandle(SizeX, SizeY, LineCount, String, StrLen, DX_DEFAULT_FONT_HANDLE, VerticalFlag);
}

int GetDrawNStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, const char* String, size_t StringLength, int FontHandle, int VerticalFlag)
{
	return StringSizeToHandle(SizeX, SizeY, LineCount, String, (int)StringLength, FontHandle, VerticalFlag);
}

int GetDrawNStringSize(int* SizeX, int* SizeY, int* LineCount, const char* String, size_t StringLength, int VerticalFlag)
{
	return StringSizeToHandle(SizeX, SizeY, LineCount, String, (int)StringLength, DX_DEFAULT_FONT_HANDLE, VerticalFlag);
}

int GetDrawFormatStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return StringSizeToHandle(SizeX, SizeY, LineCount, buffer, -1, FontHandle, FALSE);
}

int GetDrawFormatStringSize(int* SizeX, int* SizeY, int* LineCount, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return StringSizeToHandle(SizeX, SizeY, LineCount, buffer, -1, DX_DEFAULT_FONT_HANDLE, FALSE);
}

// ------------------------------------------------------------------------------------------------
// 二つの文字のペアのカーニング量
// ------------------------------------------------------------------------------------------------
static int KerningPairInfoToHandle(const char* PairChar, size_t PairCharLength, int* KernAmount, int FontHandle)
{
	// 二つの文字のペアのカーニング量( 本家の GetDrawStringKerningPairInfoToHandle_WCHAR_T )
	//   PairChar の先頭の2文字を使う( 3文字目以降は見ない )。KernAmount は、2文字目を基本の位置からずらす量
	//   PairChar が NULL、フォントが無効、2文字目が無い：-1( 2文字目が無いときは、KernAmount は 0 )
	//   フォントにカーニング情報が無い、またはペアが見つからない：0( KernAmount は 0 )
	//   PairCharLength は、文字列をバイト数で切る( 長さの手前に \0 があれば、そこまで )
	if (PairChar == nullptr) return -1;
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;

	if (KernAmount != nullptr) *KernAmount = 0;
	if (font->KerningPairNum == 0) return 0;

	const int charCodeFormat = GetFontDataCharCodeFormat(font);
	const size_t length = StrLenCharCode(charCodeFormat, PairChar, PairCharLength);

	std::vector<unsigned int> codes;
	DecodeCharCode(charCodeFormat, PairChar, (int)length, &codes);
	if (codes.size() < 2) return -1;

	if (KernAmount != nullptr) *KernAmount = FindKerning(font, codes[0], codes[1]);
	return 0;
}

int GetDrawStringKerningPairInfoToHandle(const char* PairChar, int* KernAmount, int FontHandle)
{
	return KerningPairInfoToHandle(PairChar, (size_t)-1, KernAmount, FontHandle);
}

int GetDrawStringKerningPairInfo(const char* PairChar, int* KernAmount)
{
	return KerningPairInfoToHandle(PairChar, (size_t)-1, KernAmount, DX_DEFAULT_FONT_HANDLE);
}

int GetDrawStringKerningPairInfoToHandleWithStrLen(const char* PairChar, size_t PairCharLength, int* KernAmount, int FontHandle)
{
	return KerningPairInfoToHandle(PairChar, PairCharLength, KernAmount, FontHandle);
}

int GetDrawStringKerningPairInfoWithStrLen(const char* PairChar, size_t PairCharLength, int* KernAmount)
{
	return KerningPairInfoToHandle(PairChar, PairCharLength, KernAmount, DX_DEFAULT_FONT_HANDLE);
}

// ------------------------------------------------------------------------------------------------
// 文字列の1文字ごとの情報( 簡易情報 )
// ------------------------------------------------------------------------------------------------
static int EncodeUtf8(unsigned int Code, char* Out)
{
	// 文字列の1文字ごとの情報( 本家の GetDrawStringCharInfoToHandle_WCHAR_T。簡易情報 )
	//   描画位置( DrawX, DrawY ) = 文字列の左上を( 0, 0 )としたときの、その文字の送り位置と行の位置
	//     送り位置は、カーニングも含む。行の位置は、改行ごとに行送りずつ増える。文字の高さの補正( FontAddHeight / 2 )も入る
	//   描画サイズ( SizeX, SizeY ) = ( 文字の送り + 字間, 行送り )。改行は ( 0, 行送り )
	//   縦書きは、本家と同じく X と Y を入れ替えて入れる( 送り方向が Y )
	//   戻り値は、文字数( 改行も1文字。\n を無視する設定のときは、数えない )。バッファが足りない文字は、数えるだけで入れない
	//   フォントが無効なら -1。文字列が NULL か空なら 0
	if (Code < 0x80) { Out[0] = (char)Code; return 1; }
	if (Code < 0x800) { Out[0] = (char)(0xC0 | (Code >> 6)); Out[1] = (char)(0x80 | (Code & 0x3F)); return 2; }
	if (Code < 0x10000)
	{
		Out[0] = (char)(0xE0 | (Code >> 12)); Out[1] = (char)(0x80 | ((Code >> 6) & 0x3F)); Out[2] = (char)(0x80 | (Code & 0x3F));
		return 3;
	}
	Out[0] = (char)(0xF0 | (Code >> 18)); Out[1] = (char)(0x80 | ((Code >> 12) & 0x3F));
	Out[2] = (char)(0x80 | ((Code >> 6) & 0x3F)); Out[3] = (char)(0x80 | (Code & 0x3F));
	return 4;
}

static int CharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* String, int StrLen, int FontHandle, int VerticalFlag, double ExRateX = 1.0, double ExRateY = 1.0)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	if (String == nullptr) return 0;

	const int charCodeFormat = GetFontDataCharCodeFormat(font);
	const int realLength = (int)StrLenCharCode(charCodeFormat, String);
	if (realLength == 0) return 0;
	if (StrLen < 0 || StrLen > realLength) StrLen = realLength;

	std::vector<unsigned int> codes;
	codes.reserve((size_t)StrLen);
	DecodeCharCode(charCodeFormat, String, StrLen, &codes);
	const int count = (int)codes.size();

	// 拡大率：文字の送りは ( 縦書き ? ExRateY : ExRateX )、行の送りは ( 縦書き ? ExRateX : ExRateY )。
	//   文字の高さの補正は、縦横どちらでも ExRateY を掛けて、整数に切り捨てる( 本家と同じ )
	const double exRate = VerticalFlag ? ExRateY : ExRateX;
	const double lineAdd = (font->LineSpaceValid ? font->LineSpace : font->FontHeight - font->FontAddHeight) * (VerticalFlag ? ExRateX : ExRateY);

	double pos = 0.0;
	double posSub = 0.0;
	int infoNum = 0;
	for (int i = 0; i < count; i++)
	{
		const unsigned int code = codes[i];
		if (code == '\n' && g_IgnoreLFFlag) continue;

		// 使うフォント( 元のフォントに無い文字は、代替フォント。本家の UseManageData )と、描画座標の補正
		FontHandleData* use = font;
		int drawOffsetX = 0, drawOffsetY = 0;
		FontGlyph glyph;
		const bool hasGlyph = code != '\n' && TextGlyph_Resolve(font, code, true, &use, &drawOffsetX, &drawOffsetY, &glyph);
		double tmpX = 0.0, tmpY = 0.0;
		TextGlyph_CharShift(font, use, drawOffsetX, drawOffsetY, VerticalFlag != 0, true, ExRateX, ExRateY, &tmpX, &tmpY);

		if (InfoBuffer != nullptr && InfoBufferSize > (size_t)infoNum)
		{
			DRAWCHARINFO& info = InfoBuffer[infoNum];
			std::memset(info.Char, 0, sizeof(info.Char));
			info.Bytes = (unsigned short)EncodeUtf8(code, info.Char);

			const float drawX = (float)(tmpX + pos);
			const float drawY = (float)(tmpY + posSub);
			float sizeX = 0.0f;
			if (code != '\n') sizeX = (float)((hasGlyph ? glyph.AddX + use->Space : use->Space) * exRate);
			const float sizeY = (float)lineAdd;

			if (VerticalFlag)
			{
				info.DrawX = drawY;
				info.DrawY = drawX;
				info.SizeX = sizeY;
				info.SizeY = sizeX;
			}
			else
			{
				info.DrawX = drawX;
				info.DrawY = drawY;
				info.SizeX = sizeX;
				info.SizeY = sizeY;
			}
		}
		infoNum++;

		if (code == '\n')
		{
			pos = 0.0;
			posSub += lineAdd;
		}
		else
		{
			pos += (hasGlyph ? glyph.AddX + use->Space : use->Space) * exRate;
		}
		// 画像に置き換えた文字には、カーニングは無い
		if (use->KerningPairNum > 0 && !(hasGlyph && glyph.IsImage) && i < count - 1) pos += FindKerning(use, code, codes[i + 1]) * exRate;
	}

	// 文字を新しくキャッシュに入れたなら、テクスチャへ反映する
	TextGlyph_Flush(font);
	return infoNum;
}

int GetDrawStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* String, int StrLen, int FontHandle, int VerticalFlag)
{
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, String, StrLen, FontHandle, VerticalFlag);
}

int GetDrawStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* String, int StrLen, int VerticalFlag)
{
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, String, StrLen, DX_DEFAULT_FONT_HANDLE, VerticalFlag);
}

int GetDrawNStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* String, size_t StringLength, int FontHandle, int VerticalFlag)
{
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, String, (int)StringLength, FontHandle, VerticalFlag);
}

int GetDrawNStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* String, size_t StringLength, int VerticalFlag)
{
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, String, (int)StringLength, DX_DEFAULT_FONT_HANDLE, VerticalFlag);
}

int GetDrawFormatStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, buffer, -1, FontHandle, FALSE);
}

int GetDrawFormatStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, buffer, -1, DX_DEFAULT_FONT_HANDLE, FALSE);
}

// 書式付き文字列の幅( 本家の GetDrawFormatStringWidth。書式は横書きで、2048 バイトまで )
int GetDrawFormatStringWidthToHandle(int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return StringWidthToHandle(buffer, -1, FontHandle, FALSE);
}

int GetDrawFormatStringWidth(const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return StringWidthToHandle(buffer, -1, DX_DEFAULT_FONT_HANDLE, FALSE);
}

// N 付きは、長さをバイト数で指定する( 0 なら幅は 0 )
int GetDrawNStringWidth(const char* String, size_t StringLength, int VerticalFlag)
{
	return StringWidthToHandle(String, (int)StringLength, DX_DEFAULT_FONT_HANDLE, VerticalFlag);
}

int GetDrawNStringWidthToHandle(const char* String, size_t StringLength, int FontHandle, int VerticalFlag)
{
	return StringWidthToHandle(String, (int)StringLength, FontHandle, VerticalFlag);
}

// ------------------------------------------------------------------------------------------------
// 拡大率つきの取得( 本家の GetDrawExtend... 系 18個 )
// ------------------------------------------------------------------------------------------------
// 幅
int GetDrawExtendStringWidth(double ExRateX, const char* String, int StrLen, int VerticalFlag)
{
	// 幅・サイズ・文字情報を、描画( DrawExtend 系 )と同じ拡大率で計算する。計算は、拡大率なしの取得と同じものを使う
	// 幅は ExRateX だけ( 本家は、ExRateY に 1.0 を渡すので、縦書きでは、拡大率が効かない )
	// 書式付きは、本家と同じく、横書き
	return StringWidthToHandle(String, StrLen, DX_DEFAULT_FONT_HANDLE, VerticalFlag, ExRateX, 1.0);
}

int GetDrawExtendNStringWidth(double ExRateX, const char* String, size_t StringLength, int VerticalFlag)
{
	return StringWidthToHandle(String, (int)StringLength, DX_DEFAULT_FONT_HANDLE, VerticalFlag, ExRateX, 1.0);
}

int GetDrawExtendFormatStringWidth(double ExRateX, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return StringWidthToHandle(buffer, -1, DX_DEFAULT_FONT_HANDLE, FALSE, ExRateX, 1.0);
}

int GetDrawExtendStringWidthToHandle(double ExRateX, const char* String, int StrLen, int FontHandle, int VerticalFlag)
{
	return StringWidthToHandle(String, StrLen, FontHandle, VerticalFlag, ExRateX, 1.0);
}

int GetDrawExtendNStringWidthToHandle(double ExRateX, const char* String, size_t StringLength, int FontHandle, int VerticalFlag)
{
	return StringWidthToHandle(String, (int)StringLength, FontHandle, VerticalFlag, ExRateX, 1.0);
}

int GetDrawExtendFormatStringWidthToHandle(double ExRateX, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return StringWidthToHandle(buffer, -1, FontHandle, FALSE, ExRateX, 1.0);
}

// サイズ
int GetDrawExtendStringSize(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const char* String, int StrLen, int VerticalFlag)
{
	return StringSizeToHandle(SizeX, SizeY, LineCount, String, StrLen, DX_DEFAULT_FONT_HANDLE, VerticalFlag, ExRateX, ExRateY);
}

int GetDrawExtendNStringSize(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const char* String, size_t StringLength, int VerticalFlag)
{
	return StringSizeToHandle(SizeX, SizeY, LineCount, String, (int)StringLength, DX_DEFAULT_FONT_HANDLE, VerticalFlag, ExRateX, ExRateY);
}

int GetDrawExtendFormatStringSize(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return StringSizeToHandle(SizeX, SizeY, LineCount, buffer, -1, DX_DEFAULT_FONT_HANDLE, FALSE, ExRateX, ExRateY);
}

int GetDrawExtendStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const char* String, int StrLen, int FontHandle, int VerticalFlag)
{
	return StringSizeToHandle(SizeX, SizeY, LineCount, String, StrLen, FontHandle, VerticalFlag, ExRateX, ExRateY);
}

int GetDrawExtendNStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const char* String, size_t StringLength, int FontHandle, int VerticalFlag)
{
	return StringSizeToHandle(SizeX, SizeY, LineCount, String, (int)StringLength, FontHandle, VerticalFlag, ExRateX, ExRateY);
}

int GetDrawExtendFormatStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return StringSizeToHandle(SizeX, SizeY, LineCount, buffer, -1, FontHandle, FALSE, ExRateX, ExRateY);
}

// 文字情報
int GetDrawExtendStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const char* String, int StrLen, int VerticalFlag)
{
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, String, StrLen, DX_DEFAULT_FONT_HANDLE, VerticalFlag, ExRateX, ExRateY);
}

int GetDrawExtendNStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const char* String, size_t StringLength, int VerticalFlag)
{
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, String, (int)StringLength, DX_DEFAULT_FONT_HANDLE, VerticalFlag, ExRateX, ExRateY);
}

int GetDrawExtendFormatStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, buffer, -1, DX_DEFAULT_FONT_HANDLE, FALSE, ExRateX, ExRateY);
}

int GetDrawExtendStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const char* String, int StrLen, int FontHandle, int VerticalFlag)
{
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, String, StrLen, FontHandle, VerticalFlag, ExRateX, ExRateY);
}

int GetDrawExtendNStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const char* String, size_t StringLength, int FontHandle, int VerticalFlag)
{
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, String, (int)StringLength, FontHandle, VerticalFlag, ExRateX, ExRateY);
}

int GetDrawExtendFormatStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, int FontHandle, const char* FormatString, ...)
{
	char buffer[2048];
	va_list vaList;
	va_start(vaList, FormatString);
	FormatToBuffer(buffer, sizeof(buffer), FormatString, vaList);
	va_end(vaList);
	return CharInfoToHandle(InfoBuffer, InfoBufferSize, buffer, -1, FontHandle, FALSE, ExRateX, ExRateY);
}

// ------------------------------------------------------------------------------------------------
// 2 バイト文字か調べる( 本家の MultiByteCharCheck )
// ------------------------------------------------------------------------------------------------
static const int g_CharSetToCodeFormat[DX_CHARSET_NUM] =
{
	// DX_CHARSET_DEFAULT
	DX_CHARCODEFORMAT_SHIFTJIS,
	// DX_CHARSET_SHFTJIS
	DX_CHARCODEFORMAT_SHIFTJIS,
	// DX_CHARSET_HANGEUL
	DX_CHARCODEFORMAT_UHC,
	// DX_CHARSET_BIG5
	DX_CHARCODEFORMAT_BIG5,
	// DX_CHARSET_GB2312
	DX_CHARCODEFORMAT_GB2312,
	// DX_CHARSET_WINDOWS_1252
	DX_CHARCODEFORMAT_WINDOWS_1252,
	// DX_CHARSET_ISO_IEC_8859_15
	DX_CHARCODEFORMAT_ISO_IEC_8859_15,
	// DX_CHARSET_UTF8
	DX_CHARCODEFORMAT_UTF8,
};

int MultiByteCharCheck(const char* Buf, int CharSet)
{
	// CharSet( DX_CHARSET_* )の文字コード形式で、先頭の 1 文字のバイト数が 2 以上なら TRUE。CharSet が範囲外なら -1
	// UTF-8 の 3 バイト文字や 4 バイト文字も TRUE( 本家は、バイト数が 1 より大きいかだけを見る )
	if (CharSet < 0 || CharSet >= DX_CHARSET_NUM) return -1;
	const int bytes = GetCharBytes(g_CharSetToCodeFormat[CharSet], Buf);
	return bytes > 1 ? TRUE : FALSE;
}

// ------------------------------------------------------------------------------------------------
// フォントの取得・設定( 本家の NS_SetFontSpaceToHandle など )
// ------------------------------------------------------------------------------------------------
int SetFontSpaceToHandle(int Pixel, int FontHandle)
{
	// FontHandle が DX_DEFAULT_FONT_HANDLE のときは、既定のフォント( 設定が変わっていれば、作り直す )
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	font->Space = Pixel;
	return 0;
}

int SetFontLineSpaceToHandle(int Pixel, int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	font->LineSpaceValid = 1;
	font->LineSpace = Pixel;
	return 0;
}

int SetFontSpace(int Pixel)
{
	// 初期化前は、覚えておくだけ( 初期化のときに、既定のフォントへ適用する )
	g_DefaultFontSpace = Pixel;
	HandleTable* table = GraphicText_GetTable();
	if (table == nullptr || table->InitializeFlag == 0) return 0;
	RefreshDefaultFont();
	return SetFontSpaceToHandle(Pixel, DX_DEFAULT_FONT_HANDLE) < 0 ? -1 : 0;
}

int SetFontLineSpace(int Pixel)
{
	g_DefaultFontLineSpaceValid = 1;
	g_DefaultFontLineSpace = Pixel;
	HandleTable* table = GraphicText_GetTable();
	if (table == nullptr || table->InitializeFlag == 0) return 0;
	RefreshDefaultFont();
	return SetFontLineSpaceToHandle(Pixel, DX_DEFAULT_FONT_HANDLE) < 0 ? -1 : 0;
}

int GetFontSpaceToHandle(int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	return font == nullptr ? -1 : font->Space;
}

int GetFontLineSpaceToHandle(int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	return font->LineSpaceValid ? font->LineSpace : font->FontHeight - font->FontAddHeight;
}

int GetFontSizeToHandle(int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	return font == nullptr ? -1 : font->Size;
}

int GetFontEdgeSizeToHandle(int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	return font == nullptr ? -1 : font->EdgeSize;
}

int GetFontMaxWidthToHandle(int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	return font == nullptr ? -1 : font->MaxWidth;
}

int GetFontAscentToHandle(int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	return font == nullptr ? -1 : font->Ascent;
}

// キャッシュできる文字の数( 本家の MaxCacheCharNum。キャッシュの配置を決めて、マスの数を返す )
int GetFontMaxCacheCharNumToHandle(int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr || font->GlyphCache == nullptr) return -1;
	if (!SetupCacheLayout(font, font->GlyphCache)) return -1;
	return (int)font->GlyphCache->Slots.size();
}

int GetFontSpace(void) { return GetFontSpaceToHandle(DX_DEFAULT_FONT_HANDLE); }
int GetFontLineSpace(void) { return GetFontLineSpaceToHandle(DX_DEFAULT_FONT_HANDLE); }

// ------------------------------------------------------------------------------------------------
// フォントに渡す文字列の文字コード形式( 本家の UseCharCodeFormat )
// ------------------------------------------------------------------------------------------------
int SetFontCharCodeFormatToHandle(int CharCodeFormat, int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	font->UseCharCodeFormat = CharCodeFormat;
	return 0;
}

int SetFontCharCodeFormat(int CharCodeFormat)
{
	return SetFontCharCodeFormatToHandle(CharCodeFormat, DX_DEFAULT_FONT_HANDLE);
}

// 本家の GetFontHandleCharCodeFormat。無効なハンドルは -1。指定が無ければ、全体設定( SetUseCharCodeFormat )
int GetFontHandleCharCodeFormat(int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	return GetFontDataCharCodeFormat(font);
}
int GetFontSize(void) { return GetFontSizeToHandle(DX_DEFAULT_FONT_HANDLE); }
int GetFontEdgeSize(void) { return GetFontEdgeSizeToHandle(DX_DEFAULT_FONT_HANDLE); }
int GetFontMaxWidth(void) { return GetFontMaxWidthToHandle(DX_DEFAULT_FONT_HANDLE); }
int GetFontAscent(void) { return GetFontAscentToHandle(DX_DEFAULT_FONT_HANDLE); }
int GetFontMaxCacheCharNum(void) { return GetFontMaxCacheCharNumToHandle(DX_DEFAULT_FONT_HANDLE); }

int GetDefaultFontHandle(void)
{
	// ChangeFontFromHandle で指定されていれば、それを返す( 本家の DEFAULT_FONT_HANDLE_SETUP )
	if (g_UserDefaultFontHandle > 0) return g_UserDefaultFontHandle;
	RefreshDefaultFont();
	return g_DefaultFontHandle;
}

int CheckFontHandleValid(int FontHandle)
{
	return GraphicText_Find(FontHandle) != nullptr ? 1 : 0;
}

// フォントのキャッシュを初期化する( 入っている文字を全部無効にする。テクスチャは、そのまま使う )
int ClearFontCacheToHandle(int FontHandle)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr || font->GlyphCache == nullptr) return 0;
	FontGlyphCache* cache = font->GlyphCache;
	cache->Map.clear();
	for (size_t i = 0; i < cache->Slots.size(); i++)
	{
		cache->Slots[i].Valid = false;
		cache->Slots[i].UsedFrame = 0;
	}
	cache->Index = 0;
	return 0;
}

int SetFontCacheCharNum(int CharNum)
{
	g_CacheCharNum = CharNum;
	return 0;
}

int GetFontCacheCharNum(void) { return g_CacheCharNum; }
int GetFontCacheUsePremulAlphaFlag(void) { return g_UsePremulAlphaFlag; }

int SetFontUseAdjustSizeFlag(int Flag)
{
	g_DisableAdjustFontSize = Flag == 0 ? 1 : 0;
	return 0;
}

int GetFontUseAdjustSizeFlag(void) { return g_DisableAdjustFontSize == 0 ? 1 : 0; }

// 0：通常、1：本体のみ、2：縁のみ
int SetFontOnlyDrawType(int OnlyType)
{
	g_OnlyDrawType = OnlyType;
	return 0;
}

int GetFontOnlyDrawType(void) { return g_OnlyDrawType; }

int SetFontIgnoreLFFlag(int Flag)
{
	g_IgnoreLFFlag = Flag;
	return 0;
}

int GetFontIgnoreLFFlag(void) { return g_IgnoreLFFlag; }

// フォントを削除したときに、LostFlag の指す変数に TRUE を入れる( 設定した時点で FALSE にする )
int SetFontLostFlag(int FontHandle, int* LostFlag)
{
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	font->LostFlag = LostFlag;
	if (LostFlag != nullptr) *LostFlag = 0;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 1文字の描画情報( 本家の GetFontCharInfo_WCHAR_T )
// ------------------------------------------------------------------------------------------------
static int FontCharInfo(int FontHandle, const char* Char, size_t CharLength, int* DrawX, int* DrawY, int* NextCharX, int* SizeX, int* SizeY)
{
	// 文字をキャッシュに入れて( 無ければ作る )、その文字の情報を返す
	// DrawX、DrawY = 描画位置のずれ、NextCharX = 次の文字までの送り幅、SizeX、SizeY = 絵の大きさ
	// DrawY は、サイズ補正の分( FontAddHeight / 2 )を引く( 本家と同じ )
	// Char は、フォントの文字コード形式の文字。先頭の1文字だけ見る( IVS( 異体字 )は未対応 )。CharLength は、文字列をバイト数で切る
	// フォントが無効、文字が無い( NULL、空 )、文字の絵を作れない：-1
	FontHandleData* font = GraphicText_Find(FontHandle);
	if (font == nullptr) return -1;
	if (Char == nullptr) return -1;

	const int charCodeFormat = GetFontDataCharCodeFormat(font);
	const size_t length = StrLenCharCode(charCodeFormat, Char, CharLength);
	if (length == 0) return -1;

	std::vector<unsigned int> codes;
	DecodeCharCode(charCodeFormat, Char, (int)length, &codes);
	if (codes.empty()) return -1;

	// 元のフォントに無い文字は、代替フォントの情報を返す( 位置のずれ DrawOffset は、本家も使わない )
	FontGlyph glyph;
	FontHandleData* use = font;
	int drawOffsetX = 0, drawOffsetY = 0;
	if (!TextGlyph_Resolve(font, codes[0], false, &use, &drawOffsetX, &drawOffsetY, &glyph)) return -1;
	TextGlyph_Flush(use);

	if (DrawX != nullptr) *DrawX = glyph.DrawX;
	if (DrawY != nullptr) *DrawY = glyph.DrawY;
	if (NextCharX != nullptr) *NextCharX = glyph.AddX;
	if (SizeX != nullptr) *SizeX = glyph.SizeX;
	if (SizeY != nullptr) *SizeY = glyph.SizeY;

	if (DrawY != nullptr && font->FontAddHeight != 0) *DrawY -= font->FontAddHeight / 2;
	return 0;
}

int GetFontCharInfo(int FontHandle, const char* Char, int* DrawX, int* DrawY, int* NextCharX, int* SizeX, int* SizeY)
{
	return FontCharInfo(FontHandle, Char, (size_t)-1, DrawX, DrawY, NextCharX, SizeX, SizeY);
}

int GetFontCharInfoWithStrLen(int FontHandle, const char* Char, size_t CharLength, int* DrawX, int* DrawY, int* NextCharX, int* SizeX, int* SizeY)
{
	return FontCharInfo(FontHandle, Char, CharLength, DrawX, DrawY, NextCharX, SizeX, SizeY);
}




