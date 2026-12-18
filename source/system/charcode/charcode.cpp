#include "charcode.h"
#include "charcode_internal.h"
#include <string.h>
#include <string>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// ------------------------------------------------------------------------------------------------
// 設定値
// ------------------------------------------------------------------------------------------------

// 文字列の引数の既定の文字コード形式
// Windows は、本家と同じく GetOEMCP で決める( 日本語環境は Shift-JIS。該当なしも Shift-JIS )
// Windows 以外は UTF-8( 本家と同じ )
static int GetDefaultCharCodeFormat(void)
{
	// ( 本家は使うときに初期化するが、ここでは静的変数の初期値で済ませる )
#ifdef _WIN32
	switch (GetOEMCP())
	{
	case DX_CHARCODEFORMAT_UHC:            return DX_CHARCODEFORMAT_UHC;
	case DX_CHARCODEFORMAT_BIG5:           return DX_CHARCODEFORMAT_BIG5;
	case DX_CHARCODEFORMAT_GB2312:         return DX_CHARCODEFORMAT_GB2312;
	case DX_CHARCODEFORMAT_WINDOWS_1252:   return DX_CHARCODEFORMAT_WINDOWS_1252;
	case DX_CHARCODEFORMAT_ISO_IEC_8859_15: return DX_CHARCODEFORMAT_ISO_IEC_8859_15;
	default:                               return DX_CHARCODEFORMAT_SHIFTJIS;
	}
#else
	return DX_CHARCODEFORMAT_UTF8;
#endif
}

static int g_UseCharCodeFormat = GetDefaultCharCodeFormat();
static int g_Use_wchar_t_CharCodeFormat = sizeof(wchar_t) > 2 ? DX_CHARCODEFORMAT_UTF32LE : DX_CHARCODEFORMAT_UTF16LE;

// ------------------------------------------------------------------------------------------------
// 文字コード形式 1 つの情報（コード単位のバイト数）
// ------------------------------------------------------------------------------------------------
static int GetUnitSize(int CharCodeFormat)
{
	switch (CharCodeFormat)
	{
	case DX_CHARCODEFORMAT_SHIFTJIS:
	case DX_CHARCODEFORMAT_GB2312:
	case DX_CHARCODEFORMAT_UHC:
	case DX_CHARCODEFORMAT_BIG5:
	case DX_CHARCODEFORMAT_WINDOWS_1252:
	case DX_CHARCODEFORMAT_ISO_IEC_8859_15:
	case DX_CHARCODEFORMAT_UTF8:
	case DX_CHARCODEFORMAT_ASCII:
		return 1;

	case DX_CHARCODEFORMAT_UTF16LE:
	case DX_CHARCODEFORMAT_UTF16BE:
		return 2;

	case DX_CHARCODEFORMAT_UTF32LE:
	case DX_CHARCODEFORMAT_UTF32BE:
		return 4;
	}
	return -1;
}

// ------------------------------------------------------------------------------------------------
// 文字列の先頭の文字のバイト数を取得する
// ------------------------------------------------------------------------------------------------
int GetCharBytes(int CharCodeFormat, const void* String)
{
	if (String == nullptr)
	{
		return -1;
	}

	const unsigned char* p = (const unsigned char*)String;

	switch (CharCodeFormat)
	{
	case DX_CHARCODEFORMAT_SHIFTJIS:
		return ((p[0] >= 0x81 && p[0] <= 0x9F) || (p[0] >= 0xE0 && p[0] <= 0xFC)) ? 2 : 1;

	case DX_CHARCODEFORMAT_ASCII:
	case DX_CHARCODEFORMAT_WINDOWS_1252:
	case DX_CHARCODEFORMAT_ISO_IEC_8859_15:
		return 1;

	case DX_CHARCODEFORMAT_GB2312:
	case DX_CHARCODEFORMAT_UHC:
	case DX_CHARCODEFORMAT_BIG5:
		return (p[0] & 0x80) != 0 ? 2 : 1;

	case DX_CHARCODEFORMAT_UTF16LE:
		return (((unsigned)p[0] | ((unsigned)p[1] << 8)) & 0xfc00) == 0xd800 ? 4 : 2;

	case DX_CHARCODEFORMAT_UTF16BE:
		return ((((unsigned)p[0] << 8) | (unsigned)p[1]) & 0xfc00) == 0xd800 ? 4 : 2;

	case DX_CHARCODEFORMAT_UTF8:
		if ((p[0] & 0x80) == 0x00) return 1;
		if ((p[0] & 0xe0) == 0xc0) return 2;
		if ((p[0] & 0xf0) == 0xe0) return 3;
		if ((p[0] & 0xf8) == 0xf0) return 4;
		if ((p[0] & 0xfc) == 0xf8) return 5;
		if ((p[0] & 0xfe) == 0xfc) return 6;
		return -1;

	case DX_CHARCODEFORMAT_UTF32LE:
	case DX_CHARCODEFORMAT_UTF32BE:
		return 4;
	}

	return -1;
}

// ------------------------------------------------------------------------------------------------
// 設定値の取得と設定
// ------------------------------------------------------------------------------------------------
int SetUseCharCodeFormat(int CharCodeFormat)
{
	g_UseCharCodeFormat = CharCodeFormat;
	return 0;
}

int GetUseCharCodeFormat(void)
{
	return g_UseCharCodeFormat;
}

int Get_wchar_t_CharCodeFormat(void)
{
	return g_Use_wchar_t_CharCodeFormat;
}

// ------------------------------------------------------------------------------------------------
// 文字列の文字コード形式を別の文字コード形式に変換する
// ------------------------------------------------------------------------------------------------
int ConvertStringCharCodeFormat(int SrcCharCodeFormat, const void* SrcString, int DestCharCodeFormat, void* DestStringBuffer)
{
	return ConvString((const char*)SrcString, -1, SrcCharCodeFormat, (char*)DestStringBuffer, BUFFERBYTES_CANCEL, DestCharCodeFormat);
}

// ------------------------------------------------------------------------------------------------
// 本家の ConvString_<元>_TO_<先>( 表を使わない組 )
// ------------------------------------------------------------------------------------------------
static bool IsDirectSrcFormat(int Fmt)
{
	// 元：UTF-8、UTF-16LE、UTF-16BE、UTF-32LE、UTF-32BE  先：ASCII、UTF-8、UTF-16LE、UTF-16BE、UTF-32LE、UTF-32BE
	// 1文字ずつ Unicode を経由する。先で表せない文字、バッファに入らない文字は、書かずに飛ばす。
	// 元がヌル文字、または UTF-8 の不正な先頭バイトのときは、そこで変換を打ち切る( 本家のまま )
	return Fmt == DX_CHARCODEFORMAT_SHIFTJIS || Fmt == DX_CHARCODEFORMAT_UTF8 || Fmt == DX_CHARCODEFORMAT_UTF16LE || Fmt == DX_CHARCODEFORMAT_UTF16BE ||
		Fmt == DX_CHARCODEFORMAT_UTF32LE || Fmt == DX_CHARCODEFORMAT_UTF32BE;
}

static bool IsDirectDestFormat(int Fmt)
{
	return Fmt == DX_CHARCODEFORMAT_ASCII || IsDirectSrcFormat(Fmt);
}

// 本家の ConvString_SrcCode_*。false を返したら、そこで打ち切り
static bool SrcCodeUnicode(int Fmt, const unsigned char*& S, unsigned int& U, size_t& I)
{
	switch (Fmt)
	{
	case DX_CHARCODEFORMAT_SHIFTJIS:
	{
		// 2 バイト目は確認しない。表に無ければ 0
		unsigned int c;
		if (CheckShiftJis2Byte(S[0]))
		{
			c = ((unsigned int)S[0] << 8) | S[1];
			S += 2;
			I += 2;
		}
		else
		{
			c = S[0];
			if (c == 0) return false;
			S += 1;
			I += 1;
		}
		U = GetCharCodeTableToUTF16(DX_CHARCODEFORMAT_SHIFTJIS, c);
		return true;
	}

	case DX_CHARCODEFORMAT_UTF16LE:
	case DX_CHARCODEFORMAT_UTF16BE:
	{
		const bool be = Fmt == DX_CHARCODEFORMAT_UTF16BE;
		const unsigned int c1 = be ? (((unsigned int)S[0] << 8) | S[1]) : ((unsigned int)S[0] | ((unsigned int)S[1] << 8));
		if ((c1 & 0xfc00) == 0xd800)
		{
			const unsigned int c2 = be ? (((unsigned int)S[2] << 8) | S[3]) : ((unsigned int)S[2] | ((unsigned int)S[3] << 8));
			U = (((c1 & 0x3ff) << 10) | (c2 & 0x3ff)) + 0x10000;
			S += 4;
			I += 2;
		}
		else
		{
			U = c1;
			if (U == 0) return false;
			S += 2;
			I++;
		}
		return true;
	}

	case DX_CHARCODEFORMAT_UTF8:
		if ((S[0] & 0x80) == 0x00)
		{
			U = S[0];
			if (U == 0) return false;
			S += 1;
			I += 1;
		}
		else if ((S[0] & 0xe0) == 0xc0)
		{
			U = ((S[0] & 0x1fu) << 6) | (S[1] & 0x3fu);
			S += 2;
			I += 2;
		}
		else if ((S[0] & 0xf0) == 0xe0)
		{
			U = ((S[0] & 0x0fu) << 12) | ((S[1] & 0x3fu) << 6) | (S[2] & 0x3fu);
			S += 3;
			I += 3;
		}
		else if ((S[0] & 0xf8) == 0xf0)
		{
			U = ((S[0] & 0x07u) << 18) | ((S[1] & 0x3fu) << 12) | ((S[2] & 0x3fu) << 6) | (S[3] & 0x3fu);
			S += 4;
			I += 4;
		}
		else if ((S[0] & 0xfc) == 0xf8)
		{
			U = ((S[0] & 0x03u) << 24) | ((S[1] & 0x3fu) << 18) | ((S[2] & 0x3fu) << 12) | ((S[3] & 0x3fu) << 6) | (S[4] & 0x3fu);
			S += 5;
			I += 5;
		}
		else if ((S[0] & 0xfe) == 0xfc)
		{
			U = ((S[0] & 0x01u) << 30) | ((S[1] & 0x3fu) << 24) | ((S[2] & 0x3fu) << 18) | ((S[3] & 0x3fu) << 12) | ((S[4] & 0x3fu) << 6) | (S[5] & 0x3fu);
			S += 6;
			I += 6;
		}
		else
		{
			return false;
		}
		return true;

	case DX_CHARCODEFORMAT_UTF32LE:
		U = (unsigned int)S[0] | ((unsigned int)S[1] << 8) | ((unsigned int)S[2] << 16) | ((unsigned int)S[3] << 24);
		S += 4;
		I++;
		return U != 0;

	// DX_CHARCODEFORMAT_UTF32BE
	default:
		U = ((unsigned int)S[0] << 24) | ((unsigned int)S[1] << 16) | ((unsigned int)S[2] << 8) | (unsigned int)S[3];
		S += 4;
		I++;
		return U != 0;
	}
}

// 本家の ConvString_DestCode_*。書けない文字は、何もしないで戻る
static void DestCodeUnicode(int Fmt, unsigned char*& D, unsigned int Code, size_t& Size, size_t BufferBytes)
{
	switch (Fmt)
	{
	case DX_CHARCODEFORMAT_ASCII:
		if (Code > 0xff) return;
		if (D != nullptr)
		{
			if (BufferBytes - Size < 1 + 1) return;
			D[0] = (unsigned char)Code;
			D += 1;
		}
		Size += 1;
		return;

	case DX_CHARCODEFORMAT_SHIFTJIS:
	{
		// 表で表せない値は、書かずに飛ばす
		if (Code > 0xffff) return;
		const unsigned int c = GetCharCodeTableFromUTF16(DX_CHARCODEFORMAT_SHIFTJIS, Code);
		if (c >= 0x100)
		{
			if (D != nullptr)
			{
				if (BufferBytes - Size < 2 + 1) return;
				D[0] = (unsigned char)(c >> 8);
				D[1] = (unsigned char)c;
				D += 2;
			}
			Size += 2;
		}
		else if (c == 0 && Code != 0)
		{
			// 先に存在しない文字は、何もしない
		}
		else
		{
			if (D != nullptr)
			{
				if (BufferBytes - Size < 1 + 1) return;
				D[0] = (unsigned char)c;
				D += 1;
			}
			Size += 1;
		}
		return;
	}

	case DX_CHARCODEFORMAT_UTF16LE:
	case DX_CHARCODEFORMAT_UTF16BE:
	{
		if (Code > 0x10ffff) return;
		const bool be = Fmt == DX_CHARCODEFORMAT_UTF16BE;
		if (Code > 0xffff)
		{
			if (D != nullptr)
			{
				if (BufferBytes - Size < 4 + 2) return;
				const unsigned int c1 = 0xd800 | (((Code - 0x10000) >> 10) & 0x3ff);
				const unsigned int c2 = 0xdc00 | ((Code - 0x10000) & 0x3ff);
				D[0] = (unsigned char)(be ? (c1 >> 8) : c1);
				D[1] = (unsigned char)(be ? c1 : (c1 >> 8));
				D[2] = (unsigned char)(be ? (c2 >> 8) : c2);
				D[3] = (unsigned char)(be ? c2 : (c2 >> 8));
				D += 4;
			}
			Size += 4;
		}
		else
		{
			if (D != nullptr)
			{
				if (BufferBytes - Size < 2 + 2) return;
				D[0] = (unsigned char)(be ? (Code >> 8) : Code);
				D[1] = (unsigned char)(be ? Code : (Code >> 8));
				D += 2;
			}
			Size += 2;
		}
		return;
	}

	case DX_CHARCODEFORMAT_UTF8:
	{
		int n;
		if (Code <= 0x7f) n = 1;
		else if (Code <= 0x7ff) n = 2;
		else if (Code <= 0xffff) n = 3;
		else if (Code <= 0x1fffff) n = 4;
		else if (Code <= 0x3ffffff) n = 5;
		else if (Code <= 0x7fffffff) n = 6;
		// 表せない文字は、何も書かない
		else return;
		if (D != nullptr)
		{
			if (BufferBytes - Size < (size_t)n + 1) return;
			if (n == 1)
			{
				D[0] = (unsigned char)Code;
			}
			else
			{
				static const unsigned char leadBits[7] = { 0, 0, 0xc0, 0xe0, 0xf0, 0xf8, 0xfc };
				static const unsigned char leadMask[7] = { 0, 0, 0x1f, 0x0f, 0x07, 0x03, 0x01 };
				D[0] = (unsigned char)(leadBits[n] | ((Code >> (6 * (n - 1))) & leadMask[n]));
				for (int k = 1; k < n; k++)
				{
					D[k] = (unsigned char)(0x80 | ((Code >> (6 * (n - 1 - k))) & 0x3f));
				}
			}
			D += n;
		}
		Size += (size_t)n;
		return;
	}

	case DX_CHARCODEFORMAT_UTF32LE:
		if (D != nullptr)
		{
			if (BufferBytes - Size < 4 + 4) return;
			D[0] = (unsigned char)Code;
			D[1] = (unsigned char)(Code >> 8);
			D[2] = (unsigned char)(Code >> 16);
			D[3] = (unsigned char)(Code >> 24);
			D += 4;
		}
		Size += 4;
		return;

	// DX_CHARCODEFORMAT_UTF32BE
	default:
		if (D != nullptr)
		{
			if (BufferBytes - Size < 4 + 4) return;
			D[0] = (unsigned char)(Code >> 24);
			D[1] = (unsigned char)(Code >> 16);
			D[2] = (unsigned char)(Code >> 8);
			D[3] = (unsigned char)Code;
			D += 4;
		}
		Size += 4;
		return;
	}
}

static int ConvStringUnicode(const char* Src, int SrcStrLength, int SrcFmt, char* Dest, size_t BufferBytes, int DestFmt)
{
	const int destUnit = GetUnitSize(DestFmt);
	size_t destSize = 0;
	size_t i = 0;
	unsigned int unicode = 0;
	const unsigned char* srcStr = (const unsigned char*)Src;
	unsigned char* destStr = (unsigned char*)Dest;

	if (Dest != nullptr && BufferBytes < (size_t)destUnit)
	{
		return 0;
	}

	if (SrcStrLength < 0)
	{
		while (SrcCodeUnicode(SrcFmt, srcStr, unicode, i))
		{
			DestCodeUnicode(DestFmt, destStr, unicode, destSize, BufferBytes);
		}
	}
	else
	{
		for (i = 0; i < (size_t)SrcStrLength && SrcCodeUnicode(SrcFmt, srcStr, unicode, i); )
		{
			DestCodeUnicode(DestFmt, destStr, unicode, destSize, BufferBytes);
		}
	}

	// ヌル文字( 本家は、バッファのチェックをしない )
	if (destStr != nullptr)
	{
		for (int k = 0; k < destUnit; k++) destStr[k] = 0;
		destStr += destUnit;
	}
	destSize += (size_t)destUnit;
	return (int)destSize;
}

// ------------------------------------------------------------------------------------------------
// 本家の GetCharCode_inline
// ------------------------------------------------------------------------------------------------
unsigned int GetCharCodeInline(const char* CharCode, int Fmt, int* CharBytes, size_t& I)
{
	// １文字の文字コードと、文字のバイト数を取得する。ヌル文字、不正な文字は 0 を返す
	// I に、読んだ分を足す( 単位は本家のまま。UTF-16、UTF-32 はコード単位、それ以外はバイト )
	const unsigned char* p = (const unsigned char*)CharCode;
	unsigned int destCode = 0;

	switch (GetUnitSize(Fmt))
	{
	case 1:
		if (p[0] == 0)
		{
			if (CharBytes != nullptr) *CharBytes = 1;
			return 0;
		}
		break;

	case 2:
		if ((p[0] | p[1]) == 0)
		{
			if (CharBytes != nullptr) *CharBytes = 2;
			return 0;
		}
		break;

	case 4:
		if ((p[0] | p[1] | p[2] | p[3]) == 0)
		{
			if (CharBytes != nullptr) *CharBytes = 4;
			return 0;
		}
		break;
	}

	const int useSrcSize = GetCharBytes(Fmt, CharCode);
	if (useSrcSize < 0)
	{
		if (CharBytes != nullptr) *CharBytes = 0;
		return 0;
	}

	switch (Fmt)
	{
	case DX_CHARCODEFORMAT_SHIFTJIS:
	case DX_CHARCODEFORMAT_GB2312:
	case DX_CHARCODEFORMAT_UHC:
	case DX_CHARCODEFORMAT_BIG5:
		if (useSrcSize == 2)
		{
			destCode = ((unsigned int)p[0] << 8) | p[1];
			I += 2;
		}
		else
		{
			destCode = p[0];
			I++;
		}
		break;

	case DX_CHARCODEFORMAT_ASCII:
	case DX_CHARCODEFORMAT_WINDOWS_1252:
	case DX_CHARCODEFORMAT_ISO_IEC_8859_15:
		destCode = p[0];
		I++;
		break;

	case DX_CHARCODEFORMAT_UTF16LE:
	case DX_CHARCODEFORMAT_UTF16BE:
	{
		const bool be = Fmt == DX_CHARCODEFORMAT_UTF16BE;
		const unsigned int c1 = be ? (((unsigned int)p[0] << 8) | p[1]) : ((unsigned int)p[0] | ((unsigned int)p[1] << 8));
		if (useSrcSize == 4)
		{
			const unsigned int c2 = be ? (((unsigned int)p[2] << 8) | p[3]) : ((unsigned int)p[2] | ((unsigned int)p[3] << 8));
			destCode = (((c1 & 0x3ff) << 10) | (c2 & 0x3ff)) + 0x10000;
			I += 2;
		}
		else
		{
			destCode = c1;
			I++;
		}
		break;
	}

	case DX_CHARCODEFORMAT_UTF8:
		switch (useSrcSize)
		{
		case 1:
			destCode = p[0];
			I += 1;
			break;

		case 2:
			destCode = (((unsigned int)p[0] & 0x1f) << 6) | ((unsigned int)p[1] & 0x3f);
			I += 2;
			break;

		case 3:
			destCode = (((unsigned int)p[0] & 0x0f) << 12) | (((unsigned int)p[1] & 0x3f) << 6) | ((unsigned int)p[2] & 0x3f);
			I += 3;
			break;

		case 4:
			destCode = (((unsigned int)p[0] & 0x07) << 18) | (((unsigned int)p[1] & 0x3f) << 12) | (((unsigned int)p[2] & 0x3f) << 6) | ((unsigned int)p[3] & 0x3f);
			I += 4;
			break;

		case 5:
			destCode = (((unsigned int)p[0] & 0x03) << 24) | (((unsigned int)p[1] & 0x3f) << 18) | (((unsigned int)p[2] & 0x3f) << 12) | (((unsigned int)p[3] & 0x3f) << 6) | ((unsigned int)p[4] & 0x3f);
			I += 5;
			break;

		case 6:
			destCode = (((unsigned int)p[0] & 0x01) << 30) | (((unsigned int)p[1] & 0x3f) << 24) | (((unsigned int)p[2] & 0x3f) << 18) | (((unsigned int)p[3] & 0x3f) << 12) | (((unsigned int)p[4] & 0x3f) << 6) | ((unsigned int)p[5] & 0x3f);
			I += 6;
			break;
		}
		break;

	case DX_CHARCODEFORMAT_UTF32LE:
		destCode = (unsigned int)p[0] | ((unsigned int)p[1] << 8) | ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
		I++;
		break;

	case DX_CHARCODEFORMAT_UTF32BE:
		destCode = ((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) | ((unsigned int)p[2] << 8) | (unsigned int)p[3];
		I++;
		break;

	default:
		return 0;
	}

	if (CharBytes != nullptr) *CharBytes = useSrcSize;
	return destCode;
}

// ------------------------------------------------------------------------------------------------
// 本家の PutCharCode_BufferBytes_inline
// ------------------------------------------------------------------------------------------------
size_t PutCharCodeBufferBytes(unsigned int Code, int Fmt, char* Dest, size_t DestBufferBytes)
{
	// 文字コードを、指定の形式の文字にして書く( ヌル文字は足さない )。戻り値：書いたバイト数( 0：書けない )
	// Dest が nullptr のときは、書かずに、バイト数だけ返す
	unsigned char* d = (unsigned char*)Dest;

	switch (Fmt)
	{
	case DX_CHARCODEFORMAT_SHIFTJIS:
	case DX_CHARCODEFORMAT_GB2312:
	case DX_CHARCODEFORMAT_UHC:
	case DX_CHARCODEFORMAT_BIG5:
		if (Code >= 0x100)
		{
			if (DestBufferBytes < 2) return 0;
			if (d != nullptr)
			{
				d[0] = (unsigned char)(Code >> 8);
				d[1] = (unsigned char)Code;
			}
			return 2;
		}
		if (DestBufferBytes < 1) return 0;
		if (d != nullptr) d[0] = (unsigned char)Code;
		return 1;

	case DX_CHARCODEFORMAT_ASCII:
	case DX_CHARCODEFORMAT_WINDOWS_1252:
	case DX_CHARCODEFORMAT_ISO_IEC_8859_15:
		if (DestBufferBytes < 1) return 0;
		if (d != nullptr) d[0] = (unsigned char)Code;
		return 1;

	case DX_CHARCODEFORMAT_UTF16LE:
	case DX_CHARCODEFORMAT_UTF16BE:
	{
		if (Code > 0x10ffff) return 0;

		unsigned int c1;
		unsigned int c2;
		size_t size;
		if (Code > 0xffff)
		{
			c1 = 0xd800 | (((Code - 0x10000) >> 10) & 0x3ff);
			c2 = 0xdc00 | ((Code - 0x10000) & 0x3ff);
			size = 4;
		}
		else
		{
			c1 = Code;
			c2 = 0;
			size = 2;
		}

		if (DestBufferBytes < size) return 0;
		if (d != nullptr)
		{
			if (Fmt == DX_CHARCODEFORMAT_UTF16BE)
			{
				d[0] = (unsigned char)(c1 >> 8);
				d[1] = (unsigned char)c1;
				if (c2 != 0)
				{
					d[2] = (unsigned char)(c2 >> 8);
					d[3] = (unsigned char)c2;
				}
			}
			else
			{
				d[0] = (unsigned char)c1;
				d[1] = (unsigned char)(c1 >> 8);
				if (c2 != 0)
				{
					d[2] = (unsigned char)c2;
					d[3] = (unsigned char)(c2 >> 8);
				}
			}
		}
		return size;
	}

	case DX_CHARCODEFORMAT_UTF8:
		if (Code <= 0x7f)
		{
			if (DestBufferBytes < 1) return 0;
			if (d != nullptr) d[0] = (unsigned char)Code;
			return 1;
		}
		if (Code <= 0x7ff)
		{
			if (DestBufferBytes < 2) return 0;
			if (d != nullptr)
			{
				d[0] = (unsigned char)(0xc0 | ((Code >> 6) & 0x1f));
				d[1] = (unsigned char)(0x80 | (Code & 0x3f));
			}
			return 2;
		}
		if (Code <= 0xffff)
		{
			if (DestBufferBytes < 3) return 0;
			if (d != nullptr)
			{
				d[0] = (unsigned char)(0xe0 | ((Code >> 12) & 0x0f));
				d[1] = (unsigned char)(0x80 | ((Code >> 6) & 0x3f));
				d[2] = (unsigned char)(0x80 | (Code & 0x3f));
			}
			return 3;
		}
		if (Code <= 0x1fffff)
		{
			if (DestBufferBytes < 4) return 0;
			if (d != nullptr)
			{
				d[0] = (unsigned char)(0xf0 | ((Code >> 18) & 0x07));
				d[1] = (unsigned char)(0x80 | ((Code >> 12) & 0x3f));
				d[2] = (unsigned char)(0x80 | ((Code >> 6) & 0x3f));
				d[3] = (unsigned char)(0x80 | (Code & 0x3f));
			}
			return 4;
		}
		if (Code <= 0x3ffffff)
		{
			if (DestBufferBytes < 5) return 0;
			if (d != nullptr)
			{
				d[0] = (unsigned char)(0xf8 | ((Code >> 24) & 0x03));
				d[1] = (unsigned char)(0x80 | ((Code >> 18) & 0x3f));
				d[2] = (unsigned char)(0x80 | ((Code >> 12) & 0x3f));
				d[3] = (unsigned char)(0x80 | ((Code >> 6) & 0x3f));
				d[4] = (unsigned char)(0x80 | (Code & 0x3f));
			}
			return 5;
		}
		if (Code <= 0x7fffffff)
		{
			if (DestBufferBytes < 6) return 0;
			if (d != nullptr)
			{
				d[0] = (unsigned char)(0xfc | ((Code >> 30) & 0x01));
				d[1] = (unsigned char)(0x80 | ((Code >> 24) & 0x3f));
				d[2] = (unsigned char)(0x80 | ((Code >> 18) & 0x3f));
				d[3] = (unsigned char)(0x80 | ((Code >> 12) & 0x3f));
				d[4] = (unsigned char)(0x80 | ((Code >> 6) & 0x3f));
				d[5] = (unsigned char)(0x80 | (Code & 0x3f));
			}
			return 6;
		}
		return 0;

	case DX_CHARCODEFORMAT_UTF32LE:
		if (DestBufferBytes < 4) return 0;
		if (d != nullptr)
		{
			d[0] = (unsigned char)Code;
			d[1] = (unsigned char)(Code >> 8);
			d[2] = (unsigned char)(Code >> 16);
			d[3] = (unsigned char)(Code >> 24);
		}
		return 4;

	case DX_CHARCODEFORMAT_UTF32BE:
		if (DestBufferBytes < 4) return 0;
		if (d != nullptr)
		{
			d[0] = (unsigned char)(Code >> 24);
			d[1] = (unsigned char)(Code >> 16);
			d[2] = (unsigned char)(Code >> 8);
			d[3] = (unsigned char)Code;
		}
		return 4;
	}

	return 0;
}

// ------------------------------------------------------------------------------------------------
// 本家の ConvCharCode_inline
// ------------------------------------------------------------------------------------------------
unsigned int ConvCharCodeInline(unsigned int SrcCharCode, int SrcFmt, int DestFmt)
{
	// 文字コードを、指定の形式の文字コードにする。先に無い文字は 0
	if (SrcFmt == DestFmt)
	{
		return SrcCharCode;
	}

	switch (SrcFmt)
	{
	case DX_CHARCODEFORMAT_SHIFTJIS:
	case DX_CHARCODEFORMAT_GB2312:
	case DX_CHARCODEFORMAT_WINDOWS_1252:
	case DX_CHARCODEFORMAT_ISO_IEC_8859_15:
	case DX_CHARCODEFORMAT_UHC:
	case DX_CHARCODEFORMAT_BIG5:
	{
		if (DestFmt == DX_CHARCODEFORMAT_ASCII)
		{
			return SrcCharCode > 0xff ? 0 : SrcCharCode;
		}

		const unsigned int unicode = GetCharCodeTableToUTF16(SrcFmt, SrcCharCode);

		if (IsCharCodeTableFormat(DestFmt))
		{
			return GetCharCodeTableFromUTF16(DestFmt, unicode);
		}

		switch (DestFmt)
		{
		case DX_CHARCODEFORMAT_UTF16LE:
		case DX_CHARCODEFORMAT_UTF16BE:
		case DX_CHARCODEFORMAT_UTF8:
		case DX_CHARCODEFORMAT_UTF32LE:
		case DX_CHARCODEFORMAT_UTF32BE:
			return unicode;
		}
		return 0;
	}

	case DX_CHARCODEFORMAT_ASCII:
		return SrcCharCode;

	case DX_CHARCODEFORMAT_UTF16LE:
	case DX_CHARCODEFORMAT_UTF16BE:
	case DX_CHARCODEFORMAT_UTF8:
	case DX_CHARCODEFORMAT_UTF32LE:
	case DX_CHARCODEFORMAT_UTF32BE:
		if (DestFmt == DX_CHARCODEFORMAT_ASCII)
		{
			return SrcCharCode > 0xff ? 0 : SrcCharCode;
		}

		if (IsCharCodeTableFormat(DestFmt))
		{
			return SrcCharCode > 0xffff ? 0 : GetCharCodeTableFromUTF16(DestFmt, SrcCharCode);
		}

		switch (DestFmt)
		{
		case DX_CHARCODEFORMAT_UTF16LE:
		case DX_CHARCODEFORMAT_UTF16BE:
		case DX_CHARCODEFORMAT_UTF8:
		case DX_CHARCODEFORMAT_UTF32LE:
		case DX_CHARCODEFORMAT_UTF32BE:
			return SrcCharCode;
		}
		return 0;
	}

	return 0;
}

// ------------------------------------------------------------------------------------------------
// 同じ形式どうしの変換( 本家の ConvString の、単純な文字列コピー )
// ------------------------------------------------------------------------------------------------
static int ConvStringCopy(const char* Src, int SrcStrLength, int Unit, char* Dest, size_t BufferBytes)
{
	// コード単位ごとにコピーする。バッファに入る分で止め、ヌル文字を足す。戻り値：ヌル文字を含むバイト数
	if (Dest != nullptr && BufferBytes < (size_t)Unit)
	{
		return 0;
	}

	const unsigned char* s = (const unsigned char*)Src;
	unsigned char* d = (unsigned char*)Dest;
	size_t i;

	for (i = 0; (i * Unit < BufferBytes - Unit || Dest == nullptr) && (SrcStrLength < 0 || i < (size_t)SrcStrLength); i++)
	{
		bool isNull = true;
		for (int k = 0; k < Unit; k++)
		{
			if (s[i * Unit + k] != 0)
			{
				isNull = false;
			}
		}
		if (isNull)
		{
			break;
		}

		if (d != nullptr)
		{
			for (int k = 0; k < Unit; k++)
			{
				d[i * Unit + k] = s[i * Unit + k];
			}
		}
	}

	if (d != nullptr)
	{
		for (int k = 0; k < Unit; k++)
		{
			d[i * Unit + k] = 0;
		}
	}
	i++;
	return (int)(i * Unit);
}

// ------------------------------------------------------------------------------------------------
// 共通の変換( 本家の ConvString の、組ごとの関数が無いときの処理 )
// ------------------------------------------------------------------------------------------------
static int ConvStringGeneric(const char* Src, int SrcStrLength, int SrcFmt, char* Dest, size_t BufferBytes, int DestFmt)
{
	// 元の文字を 1 文字ずつ得て、先の形式の文字コードにして書く。先に無い文字、バッファに入らない文字は、書かずに飛ばす
	const unsigned char* srcStr = (const unsigned char*)Src;
	unsigned char* destStr = (unsigned char*)Dest;
	size_t destSize = 0;
	size_t i = 0;

	// 最初に、ヌル文字のバイト数を調べる
	const size_t nulWriteBytes = PutCharCodeBufferBytes(0x00, DestFmt, (char*)destStr, BufferBytes - destSize);
	if (nulWriteBytes == 0)
	{
		return 0;
	}

	for (i = 0; SrcStrLength < 0 || i < (size_t)SrcStrLength; )
	{
		int useSrcBytes = 0;
		const unsigned int srcCode = GetCharCodeInline((const char*)srcStr, SrcFmt, &useSrcBytes, i);
		if (srcCode == 0)
		{
			break;
		}

		srcStr += useSrcBytes;

		const unsigned int destCode = ConvCharCodeInline(srcCode, SrcFmt, DestFmt);

		// 先の形式に存在しない文字は、何もせず次へ
		if (destCode == 0 && srcCode != 0)
		{
			continue;
		}

		const size_t writeBytes = PutCharCodeBufferBytes(destCode, DestFmt, (char*)destStr, BufferBytes - destSize);
		if (writeBytes == 0 || (destStr != nullptr && BufferBytes - destSize < writeBytes + nulWriteBytes))
		{
			break;
		}

		if (destStr != nullptr)
		{
			destStr += writeBytes;
		}
		destSize += writeBytes;

		if (destStr != nullptr && BufferBytes - destSize <= nulWriteBytes)
		{
			break;
		}
	}

	// 終端のヌル文字
	destSize += PutCharCodeBufferBytes(0, DestFmt, (char*)destStr, BufferBytes - destSize);
	return (int)destSize;
}

// ------------------------------------------------------------------------------------------------
// 文字列を指定の文字コード形式の文字列に変換する
// ------------------------------------------------------------------------------------------------
int ConvString(const char* Src, int SrcStrLength, int SrcCharCodeFormat, char* Dest, size_t BufferBytes, int DestCharCodeFormat)
{
	const int srcUnit = GetUnitSize(SrcCharCodeFormat);
	const int destUnit = GetUnitSize(DestCharCodeFormat);
	if (Src == nullptr || srcUnit < 0 || destUnit < 0)
	{
		return -1;
	}

	// 同じ形式どうしは、単純なコピー
	if (SrcCharCodeFormat == DestCharCodeFormat)
	{
		return ConvStringCopy(Src, SrcStrLength, srcUnit, Dest, BufferBytes);
	}

	// 本家に、組ごとの関数がある組( 表を使うのは SJIS だけ )は、本家の ConvString_<元>_TO_<先> と同じ処理
	if (IsDirectSrcFormat(SrcCharCodeFormat) && IsDirectDestFormat(DestCharCodeFormat))
	{
		return ConvStringUnicode(Src, SrcStrLength, SrcCharCodeFormat, Dest, BufferBytes, DestCharCodeFormat);
	}

	// それ以外は、共通の処理
	return ConvStringGeneric(Src, SrcStrLength, SrcCharCodeFormat, Dest, BufferBytes, DestCharCodeFormat);
}

// ------------------------------------------------------------------------------------------------
// 文字数と位置
// ------------------------------------------------------------------------------------------------
// 文字列の終わり( コード単位が全て 0 )か
static bool IsEndOfString(int CharCodeFormat, const char* P)
{
	// 文字数と位置( 本家の GetStringPoint など。本家は、文字を 1 文字ずつ GetCharCode で読み、0 で止まる )
	//   文字の長さは、GetCharBytes( 設定中の文字コード形式 )で求める
	//   String が NULL なら、0( WithStrLen 版は -1 )。本家は、NULL を考えていない
	const int unit = GetUnitSize(CharCodeFormat);
	if (unit < 1) return P[0] == 0;
	for (int i = 0; i < unit; i++)
	{
		if (P[i] != 0) return false;
	}
	return true;
}

int GetStringPoint(const char* String, int Point)
{
	if (String == nullptr) return 0;
	const int format = g_UseCharCodeFormat;
	int p = 0;
	for (int i = 0; i < Point; i++)
	{
		if (IsEndOfString(format, String + p)) break;
		const int bytes = GetCharBytes(format, String + p);
		if (bytes < 1) break;
		p += bytes;
	}
	return p;
}

int GetStringPoint2(const char* String, int Point)
{
	if (String == nullptr) return 0;
	const int format = g_UseCharCodeFormat;
	int p = 0;
	int i = 0;
	while (i < Point)
	{
		if (IsEndOfString(format, String + i)) break;
		const int bytes = GetCharBytes(format, String + i);
		if (bytes < 1) break;
		i += bytes;
		p++;
	}
	return p;
}

int GetStringLength(const char* String)
{
	if (String == nullptr) return 0;
	const int format = g_UseCharCodeFormat;
	int p = 0;
	int i = 0;
	for (;;)
	{
		if (IsEndOfString(format, String + i)) break;
		const int bytes = GetCharBytes(format, String + i);
		if (bytes < 1) break;
		i += bytes;
		p++;
	}
	return p;
}

// WithStrLen 版：長さ( バイト数 )だけを取り出して、終わりに 0 を付けた複製で調べる( 本家と同じ )
static bool CopyWithStrLen(const char* String, size_t StringLength, std::string* Out)
{
	if (String == nullptr) return false;
	Out->assign(String, StringLength);
	Out->append(4, '\0');
	return true;
}

int GetStringPointWithStrLen(const char* String, size_t StringLength, int Point)
{
	std::string copy;
	if (!CopyWithStrLen(String, StringLength, &copy)) return -1;
	return GetStringPoint(copy.c_str(), Point);
}

int GetStringPoint2WithStrLen(const char* String, size_t StringLength, int Point)
{
	std::string copy;
	if (!CopyWithStrLen(String, StringLength, &copy)) return -1;
	return GetStringPoint2(copy.c_str(), Point);
}

