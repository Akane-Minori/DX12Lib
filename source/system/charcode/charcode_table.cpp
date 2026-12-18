#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "charcode.h"
#include "charcode_internal.h"

#ifdef _WIN32
#include <windows.h>
#endif

// ------------------------------------------------------------------------------------------------
// 文字コード形式の表
// ------------------------------------------------------------------------------------------------
enum
{
	TABLE_CP932,
	TABLE_CP936,
	TABLE_CP949,
	TABLE_CP950,
	TABLE_CP1252,
	TABLE_ISO_IEC_8859_15,
	TABLE_NUM
};

struct CharCodeTable
{
	unsigned short ToUTF16[0x10000];
	unsigned short FromUTF16[0x10000];
	bool Initialized;
};

static CharCodeTable g_CharCodeTable[TABLE_NUM];

static int GetTableIndex(int CharCodeFormat)
{
	// 本家の Windows 版と同じく、MultiByteToWideChar で作る( Windows 以外では、空のまま )
	switch (CharCodeFormat)
	{
	case DX_CHARCODEFORMAT_SHIFTJIS:		return TABLE_CP932;
	case DX_CHARCODEFORMAT_GB2312:			return TABLE_CP936;
	case DX_CHARCODEFORMAT_UHC:				return TABLE_CP949;
	case DX_CHARCODEFORMAT_BIG5:			return TABLE_CP950;
	case DX_CHARCODEFORMAT_WINDOWS_1252:	return TABLE_CP1252;
	case DX_CHARCODEFORMAT_ISO_IEC_8859_15:	return TABLE_ISO_IEC_8859_15;
	}
	return -1;
}

bool IsCharCodeTableFormat(int CharCodeFormat)
{
	return GetTableIndex(CharCodeFormat) >= 0;
}

#ifdef _WIN32

// 表の作り方
enum
{
	// 2 バイトは先頭バイトを CheckShiftJis2Byte で絞る。戻り値が 0 でなければ登録
	MODE_SHIFTJIS,
	// 2 バイトは下位バイトが 0 のものを飛ばす。戻り値が 2 のときだけ登録( GB2312、UHC、BIG5 )
	MODE_DOUBLE,
	// 1 バイトだけ。戻り値が 0 でなければ登録( Windows-1252、ISO-8859-15 )
	MODE_SINGLE
};

// 0 〜 ( CodeNum - 1 ) のコードを、1 つずつ MultiByteToWideChar に渡して表を作る
static void RegisterTable(CharCodeTable* Table, unsigned int CodePage, unsigned int CodeNum, int Mode)
{
	for (unsigned int i = 0; i < CodeNum; i++)
	{
		wchar_t dest[8];
		char src[8];

		if (i < 0x100)
		{
			src[0] = (char)i;
			src[1] = 0;
		}
		else
		{
			src[0] = (char)((i & 0xff00) >> 8);
			src[1] = (char)(i & 0xff);
			src[2] = 0;
			if (Mode == MODE_SHIFTJIS)
			{
				if (CheckShiftJis2Byte((unsigned char)src[0]) == false)
				{
					continue;
				}
			}
			else
			{
				if ((i & 0xff) == 0)
				{
					continue;
				}
			}
		}

		const int result = MultiByteToWideChar(CodePage, MB_ERR_INVALID_CHARS, src, -1, dest, 8);
		const bool regist = (Mode == MODE_DOUBLE) ? (result == 2) : (result != 0);
		if (regist)
		{
			Table->ToUTF16[i] = (unsigned short)dest[0];
			Table->FromUTF16[(unsigned short)dest[0]] = (unsigned short)i;
		}
	}
}

// ISO-8859-15 は、Windows-1252 の表から、8 個を差し替える( 差し替え前の UTF-16 → 文字コードの対応は、そのまま残る )
static void ReplaceISO_IEC_8859_15(CharCodeTable* Table)
{
	static const unsigned short Replace[8][2] =
	{
		{ 0xA4, 0x20AC }, { 0xA6, 0x0160 }, { 0xA8, 0x0161 }, { 0xB4, 0x017D },
		{ 0xB8, 0x017E }, { 0xBC, 0x0152 }, { 0xBD, 0x0153 }, { 0xBE, 0x0178 }
	};

	for (int i = 0; i < 8; i++)
	{
		Table->ToUTF16[Replace[i][0]] = Replace[i][1];
		Table->FromUTF16[Replace[i][1]] = Replace[i][0];
	}
}

#endif

static CharCodeTable* GetTable(int CharCodeFormat)
{
	const int index = GetTableIndex(CharCodeFormat);
	if (index < 0)
	{
		return nullptr;
	}

	CharCodeTable* table = &g_CharCodeTable[index];
	if (table->Initialized == false)
	{
#ifdef _WIN32
		switch (index)
		{
		case TABLE_CP932:				RegisterTable(table, 932, 0x10000, MODE_SHIFTJIS);	break;
		case TABLE_CP936:				RegisterTable(table, 936, 0x10000, MODE_DOUBLE);	break;
		case TABLE_CP949:				RegisterTable(table, 949, 0x10000, MODE_DOUBLE);	break;
		case TABLE_CP950:				RegisterTable(table, 950, 0x10000, MODE_DOUBLE);	break;
		case TABLE_CP1252:				RegisterTable(table, 1252, 0x100, MODE_SINGLE);		break;
		case TABLE_ISO_IEC_8859_15:		RegisterTable(table, 1252, 0x100, MODE_SINGLE);		ReplaceISO_IEC_8859_15(table);	break;
		}
#endif
		table->Initialized = true;
	}
	return table;
}

unsigned short GetCharCodeTableToUTF16(int CharCodeFormat, unsigned int Code)
{
	const CharCodeTable* table = GetTable(CharCodeFormat);
	return (table == nullptr || Code > 0xffff) ? 0 : table->ToUTF16[Code];
}

unsigned short GetCharCodeTableFromUTF16(int CharCodeFormat, unsigned int UTF16Code)
{
	const CharCodeTable* table = GetTable(CharCodeFormat);
	return (table == nullptr || UTF16Code > 0xffff) ? 0 : table->FromUTF16[UTF16Code];
}

