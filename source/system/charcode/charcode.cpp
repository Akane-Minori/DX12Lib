#include "charcode.h"
#include <iconv.h>
#include <errno.h>
#include <string.h>
#include <vector>

// ------------------------------------------------------------------------------------------------
// 設定値
// ( 本家は使うときに初期化するが、ここでは静的変数の初期値で済ませる )
// ------------------------------------------------------------------------------------------------
static int g_UseCharCodeFormat = DX_CHARCODEFORMAT_UTF8;
static int g_Use_wchar_t_CharCodeFormat = sizeof(wchar_t) > 2 ? DX_CHARCODEFORMAT_UTF32LE : DX_CHARCODEFORMAT_UTF16LE;

// ------------------------------------------------------------------------------------------------
// 文字コード形式 1 つの情報（コード単位のバイト数、iconv での名前）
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

static const char* GetIconvName(int CharCodeFormat)
{
	switch (CharCodeFormat)
	{
	case DX_CHARCODEFORMAT_SHIFTJIS:			return "CP932";
	case DX_CHARCODEFORMAT_GB2312:				return "CP936";
	case DX_CHARCODEFORMAT_UHC:					return "CP949";
	case DX_CHARCODEFORMAT_BIG5:				return "CP950";
	case DX_CHARCODEFORMAT_WINDOWS_1252:		return "CP1252";
	case DX_CHARCODEFORMAT_ISO_IEC_8859_15:		return "ISO-8859-15";
	case DX_CHARCODEFORMAT_UTF8:				return "UTF-8";
	case DX_CHARCODEFORMAT_ASCII:				return "ASCII";
	case DX_CHARCODEFORMAT_UTF16LE:				return "UTF-16LE";
	case DX_CHARCODEFORMAT_UTF16BE:				return "UTF-16BE";
	case DX_CHARCODEFORMAT_UTF32LE:				return "UTF-32LE";
	case DX_CHARCODEFORMAT_UTF32BE:				return "UTF-32BE";
	}
	return nullptr;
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
// ConvString の補助関数
// ------------------------------------------------------------------------------------------------

// iconv の引数の型は環境で違う（char** と const char**）ので、関数の型から合わせて呼ぶ
template <typename InPtr>
static size_t CallIconv(size_t (*Func)(iconv_t, InPtr, size_t*, char**, size_t*),
	iconv_t Cd, const char** In, size_t* InLeft, char** Out, size_t* OutLeft)
{
	return Func(Cd, (InPtr)In, InLeft, Out, OutLeft);
}

// 変換できない文字の代わりに入れる '?' を、指定の形式で追加する
static void AppendQuestion(std::vector<char>* Out, int CharCodeFormat)
{
	switch (CharCodeFormat)
	{
	case DX_CHARCODEFORMAT_UTF16LE:	Out->push_back(0x3f); Out->push_back(0);	return;
	case DX_CHARCODEFORMAT_UTF16BE:	Out->push_back(0);	Out->push_back(0x3f);	return;
	case DX_CHARCODEFORMAT_UTF32LE:	Out->push_back(0x3f); Out->push_back(0); Out->push_back(0); Out->push_back(0);	return;
	case DX_CHARCODEFORMAT_UTF32BE:	Out->push_back(0); Out->push_back(0); Out->push_back(0); Out->push_back(0x3f);	return;
	}
	Out->push_back(0x3f);
}

// 指定の位置のコード単位が、ヌル文字かどうか
static bool IsNullUnit(const char* Str, size_t Index, int UnitSize)
{
	for (int i = 0; i < UnitSize; i++)
	{
		if (Str[Index * UnitSize + i] != 0)
		{
			return false;
		}
	}
	return true;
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

	// 変換元の長さ（ヌル文字は含まない、単位：コード単位）を調べる
	size_t srcCount = 0;
	while ((SrcStrLength < 0 || srcCount < (size_t)SrcStrLength) && !IsNullUnit(Src, srcCount, srcUnit))
	{
		srcCount++;
	}

	// 変換結果（ヌル文字は含まない）を out に作る
	std::vector<char> out;

	if (SrcCharCodeFormat == DestCharCodeFormat)
	{
		// 同じ形式なら、単純なコピー
		out.assign(Src, Src + srcCount * srcUnit);
	}
	else
	{
		iconv_t cd = iconv_open(GetIconvName(DestCharCodeFormat), GetIconvName(SrcCharCodeFormat));
		if (cd == (iconv_t)-1)
		{
			return -1;
		}

		const char* in = Src;
		size_t inLeft = srcCount * srcUnit;
		char chunk[512];

		while (inLeft > 0)
		{
			char* outPtr = chunk;
			size_t outLeft = sizeof(chunk);
			const size_t result = CallIconv(iconv, cd, &in, &inLeft, &outPtr, &outLeft);
			out.insert(out.end(), chunk, outPtr);

			if (result != (size_t)-1)
			{
				break;
			}

			if (errno == E2BIG)
			{
				continue;		// 出力先が満杯になっただけなので、続きを変換する
			}

			// 変換できない文字（または不正な並び）は、1 文字飛ばして '?' にする
			int skip = errno == EILSEQ ? GetCharBytes(SrcCharCodeFormat, in) : (int)inLeft;
			if (skip < srcUnit)
			{
				skip = srcUnit;
			}
			if ((size_t)skip > inLeft)
			{
				skip = (int)inLeft;
			}
			in += skip;
			inLeft -= skip;
			AppendQuestion(&out, DestCharCodeFormat);
		}

		iconv_close(cd);
	}

	// サイズだけ欲しい場合
	if (Dest == nullptr)
	{
		return (int)(out.size() + destUnit);
	}

	// ヌル文字も入らないバッファは、何もせず 0
	if (BufferBytes < (size_t)destUnit)
	{
		return 0;
	}

	// バッファに入る分だけを、文字の途中で切れないように決める
	size_t writeBytes = out.size();
	if (BufferBytes != BUFFERBYTES_CANCEL && writeBytes > BufferBytes - destUnit)
	{
		const size_t limit = BufferBytes - destUnit;
		out.insert(out.end(), destUnit, 0);		// 文字のバイト数の判定が、末尾を越えて読まないようにする
		writeBytes = 0;
		while (writeBytes < out.size() - destUnit)
		{
			int n = GetCharBytes(DestCharCodeFormat, &out[writeBytes]);
			if (n < destUnit)
			{
				n = destUnit;
			}
			if (writeBytes + n > limit)
			{
				break;
			}
			writeBytes += n;
		}
	}

	memcpy(Dest, out.data(), writeBytes);
	memset(Dest + writeBytes, 0, destUnit);
	return (int)(writeBytes + destUnit);
}
