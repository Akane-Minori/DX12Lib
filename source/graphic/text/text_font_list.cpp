// text_font_list.cpp : システムにあるフォントの一覧と、フォントが存在するかの確認( 本家の EnumFontName 系、CheckFontName 系 )

// windows.h を読む前に、min / max のマクロを無効にしておく
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "text_internal.h"
#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

// 名前 1 つの区切り( 本家は 64。NameBuffer に入れるときのバイト数 )
#define FONT_LIST_NAME_UNITS 64

// 列挙の途中経過( 本家の ENUMFONTDATA )
struct FontListData
{
	int JapanOnlyFlag;                  // 1：日本語のフォントだけ、0：すべて
	int CheckOnly;                      // 1：名前を集めず、あるかどうかだけ調べる( 本家の FontBuffer が NULL )
	int BufferNum;                      // 集める個数の上限( 0：上限なし )
	int Valid;                          // 存在したか
	std::vector<std::wstring> Names;    // 集めた名前( 本家の FontBuffer )
};

// 同じ名前が以前に無ければ、名前を集める。個数の上限に達したら false( 列挙を止める )
static bool AddFontListName(FontListData* Data, const wchar_t* FullName)
{
	for (size_t i = 0; i < Data->Names.size(); i++)
	{
		if (std::wcscmp(FullName, Data->Names[i].c_str()) == 0) return true;
	}
	Data->Names.push_back(FullName);
	return !(Data->BufferNum != 0 && Data->BufferNum == (int)Data->Names.size());
}

// 列挙の関数( 本家の EnumFontFamExProc。EnumFontName 用 )
static int CALLBACK FontListProc(const LOGFONTW* LogFont, const TEXTMETRICW*, DWORD FontType, LPARAM Param)
{
	FontListData* data = (FontListData*)Param;
	const ENUMLOGFONTEXW* elf = (const ENUMLOGFONTEXW*)LogFont;

	// 日本語の文字セットの名前( 「日本語」「日文」 )
	static const wchar_t japanese1[] = { 0x65E5, 0x672C, 0x8A9E, 0 };
	static const wchar_t japanese2[] = { 0x65E5, 0x6587, 0 };

	// JapanOnlyFlag が立っていたら、TrueType の日本語のフォントだけ。横向きフォント( @ 付き )は、どちらでも外す
	if ((data->JapanOnlyFlag == TRUE && (FontType & TRUETYPE_FONTTYPE) &&
		(std::wcscmp(japanese1, elf->elfScript) == 0 || std::wcscmp(japanese2, elf->elfScript) == 0) &&
		elf->elfFullName[0] != L'@') ||
		(data->JapanOnlyFlag == FALSE && elf->elfFullName[0] != L'@'))
	{
		if (!AddFontListName(data, elf->elfFullName)) return FALSE;
	}
	return TRUE;
}

// 列挙の関数( 本家の EnumFontFamExProcEx。EnumFontNameEx 系、CheckFontName 用 )
static int CALLBACK FontListProcEx(const LOGFONTW* LogFont, const TEXTMETRICW*, DWORD, LPARAM Param)
{
	FontListData* data = (FontListData*)Param;
	const ENUMLOGFONTEXW* elf = (const ENUMLOGFONTEXW*)LogFont;

	// 横向きフォント( @ 付き )は外す
	if (elf->elfFullName[0] != L'@')
	{
		if (data->CheckOnly)
		{
			// あるかどうかだけ調べる( 本家は、名前の一致は見ない )
			data->Valid = TRUE;
		}
		else
		{
			if (!AddFontListName(data, elf->elfFullName)) return FALSE;
		}
	}
	return TRUE;
}

// システムのフォントを列挙する( 本家の EnumFontName_PF )
static void ListSystemFonts(FontListData* Data, int IsEx, int CharSet, const wchar_t* Name)
{
	LOGFONTW logFont;
	std::memset(&logFont, 0, sizeof(logFont));
	logFont.lfCharSet = IsEx ? (BYTE)GraphicText_GetWinCharSet(CharSet) : (BYTE)DEFAULT_CHARSET;
	if (Name != nullptr) std::wcsncpy(logFont.lfFaceName, Name, 31);   // 本家は 31 文字まで
	logFont.lfPitchAndFamily = 0;

	HDC dc = GetDC(nullptr);
	if (dc == nullptr) return;
	EnumFontFamiliesExW(dc, &logFont, (FONTENUMPROCW)(IsEx ? FontListProcEx : FontListProc), (LPARAM)Data, 0);
	ReleaseDC(nullptr, dc);
}

// 本家の EnumFontNameBaseT
//   IsReturnValid が 0 以外のときは、あるかどうか( 1 / 0 )を返す。0 のときは、見つけた個数を返す
static int FontListBase(char* NameBuffer, int NameBufferNum, int JapanOnlyFlag, int IsEx, int CharSet, const char* EnumFontName, int IsReturnValid)
{
	// 探す名前を wchar_t にする
	wchar_t wideName[LF_FACESIZE * 2];
	const wchar_t* findName = nullptr;
	if (EnumFontName != nullptr)
	{
		ConvString(EnumFontName, -1, GetUseCharCodeFormat(), (char*)wideName, sizeof(wideName), Get_wchar_t_CharCodeFormat());
		findName = wideName;
	}

	FontListData data;
	data.JapanOnlyFlag = IsEx ? FALSE : JapanOnlyFlag;
	data.CheckOnly = IsReturnValid ? 1 : 0;
	data.BufferNum = IsReturnValid ? 0 : NameBufferNum;
	data.Valid = FALSE;

	// あるかどうかだけ調べるときは、EnumFontNameEx 系と同じ列挙にする
	ListSystemFonts(&data, IsReturnValid ? TRUE : IsEx, CharSet, findName);

	if (IsReturnValid) return data.Valid;

	// 名前を、SetUseCharCodeFormat の形式にして、64 バイトごとに入れる
	const int count = (int)data.Names.size();
	if (NameBuffer != nullptr)
	{
		for (int i = 0; i < count; i++)
		{
			ConvString((const char*)data.Names[i].c_str(), -1, Get_wchar_t_CharCodeFormat(),
				NameBuffer + (size_t)i * FONT_LIST_NAME_UNITS, FONT_LIST_NAME_UNITS, GetUseCharCodeFormat());
		}
	}
	return count;
}

// 使用可能なフォントの名前をすべて列挙する
int EnumFontName(char* NameBuffer, int NameBufferNum, int JapanOnlyFlag)
{
	return FontListBase(NameBuffer, NameBufferNum, JapanOnlyFlag, FALSE, -1, nullptr, FALSE);
}

// 使用可能なフォントの名前をすべて列挙する( 文字セット指定版 )
int EnumFontNameEx(char* NameBuffer, int NameBufferNum, int CharSet)
{
	return FontListBase(NameBuffer, NameBufferNum, FALSE, TRUE, CharSet, nullptr, FALSE);
}

// 指定のフォント名のフォントを列挙する
int EnumFontNameEx2(char* NameBuffer, int NameBufferNum, const char* EnumFontName, int CharSet)
{
	return FontListBase(NameBuffer, NameBufferNum, FALSE, TRUE, CharSet, EnumFontName, FALSE);
}

// 指定のフォント名のフォントを列挙する( 名前の長さ指定版 )
int EnumFontNameEx2WithStrLen(char* NameBuffer, int NameBufferNum, const char* EnumFontName, size_t EnumFontNameLength, int CharSet)
{
	if (EnumFontName == nullptr) return FontListBase(NameBuffer, NameBufferNum, FALSE, TRUE, CharSet, nullptr, FALSE);

	char* name = CopyFontNameByUnits(EnumFontName, EnumFontNameLength);
	if (name == nullptr) return -1;
	const int result = FontListBase(NameBuffer, NameBufferNum, FALSE, TRUE, CharSet, name, FALSE);
	std::free(name);
	return result;
}

// 指定のフォント名のフォントが存在するかどうかをチェックする( 戻り値  1：存在する  0：存在しない )
int CheckFontName(const char* FontName, int CharSet)
{
	return FontListBase(nullptr, 0, FALSE, TRUE, CharSet, FontName, TRUE);
}

// 指定のフォント名のフォントが存在するかどうかをチェックする( 名前の長さ指定版 )
int CheckFontNameWithStrLen(const char* FontName, size_t FontNameLength, int CharSet)
{
	if (FontName == nullptr) return FontListBase(nullptr, 0, FALSE, TRUE, CharSet, nullptr, TRUE);

	char* name = CopyFontNameByUnits(FontName, FontNameLength);
	if (name == nullptr) return -1;
	const int result = FontListBase(nullptr, 0, FALSE, TRUE, CharSet, name, TRUE);
	std::free(name);
	return result;
}
