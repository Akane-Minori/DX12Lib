#include "ini.h"
#include "charcode/charcode.h"
#include "charcode/charcode_internal.h"

#include <stdio.h>
#include <string.h>
#include <climits>
#include <string>
#include <vector>

// ファイルの内容や変換した文字列の後ろに足す 0 の数( 途中で切れた文字を読んでも、範囲を超えないようにする )
#define INI_PADDING_BYTES		(8)

// 数値の取得で使うバッファの大きさ( バイト。本家通り )
#define INI_INT_BUFFER_BYTES	(2048)

// 読み取りの状態( 本家の GetPrivateProfileStringDxInfo )
struct IniInfo
{
	const unsigned char* FileBuffer;
	size_t FileSize;
	size_t FileAddr;

	unsigned int Semicolon;
	unsigned int BracketL;
	unsigned int BracketR;
	unsigned int Equal;
	unsigned int Space;
	unsigned int Tab;
	unsigned int CR;
	unsigned int LF;

	int IniFileCharCodeFormat;
	int OutputCharCodeFormat;
	size_t UnitBytes;

	char* ReturnedStringBuffer;
	size_t ReturnedStringBufferBytes;
	size_t DestBytes;
};

// コード単位のバイト数
static size_t IniUnitBytes(int CharCodeFormat)
{
	switch (CharCodeFormat)
	{
	case DX_CHARCODEFORMAT_UTF16LE:
	case DX_CHARCODEFORMAT_UTF16BE:
		return 2;

	case DX_CHARCODEFORMAT_UTF32LE:
	case DX_CHARCODEFORMAT_UTF32BE:
		return 4;
	}
	return 1;
}

// 文字列のコード単位の数( ヌル文字は含まない )
static size_t IniStringLength(const char* String, size_t UnitBytes)
{
	static const char Zero[4] = {};
	size_t Length = 0;

	while (memcmp(String + Length * UnitBytes, Zero, UnitBytes) != 0)
	{
		Length++;
	}
	return Length;
}

// 1 文字読む
static unsigned int IniGetCharCode(const void* String, int CharCodeFormat, int* CharBytes)
{
	size_t Count = 0;
	*CharBytes = 0;
	const unsigned int Code = GetCharCodeInline(static_cast<const char*>(String), CharCodeFormat, CharBytes, Count);

	// 不正なバイトは 1 バイトの文字として進める( 位置が進まなくなるのを防ぐ )
	if (*CharBytes <= 0)
	{
		*CharBytes = 1;
		return *static_cast<const unsigned char*>(String);
	}
	return Code;
}

// 空白、改行、( 指定があれば )コメントを飛ばして、次の文字を調べる
static unsigned int IniNextChar(IniInfo& Info, int* pCharBytes, bool EnableSemicolon, bool LFEnd)
{
	*pCharBytes = 0;
	while (Info.FileAddr < Info.FileSize)
	{
		int CharBytes;
		unsigned int CharCode = IniGetCharCode(Info.FileBuffer + Info.FileAddr, Info.IniFileCharCodeFormat, &CharBytes);

		if (CharCode == Info.LF && LFEnd)
		{
			return 0;
		}
		else if (CharCode == Info.Space || CharCode == Info.Tab || CharCode == Info.CR || CharCode == Info.LF)
		{
			Info.FileAddr += CharBytes;
		}
		else if (CharCode == Info.Semicolon && EnableSemicolon)
		{
			Info.FileAddr += CharBytes;
			while (Info.FileAddr < Info.FileSize)
			{
				CharCode = IniGetCharCode(Info.FileBuffer + Info.FileAddr, Info.IniFileCharCodeFormat, &CharBytes);
				Info.FileAddr += CharBytes;
				if (CharCode == Info.LF)
				{
					if (LFEnd) return 0;
					break;
				}
			}
		}
		else
		{
			*pCharBytes = CharBytes;
			return CharCode;
		}
	}

	return 0;
}

// 次の行へ移動する
static void IniNextLine(IniInfo& Info)
{
	while (Info.FileAddr < Info.FileSize)
	{
		int CharBytes;
		const unsigned int CharCode = IniGetCharCode(Info.FileBuffer + Info.FileAddr, Info.IniFileCharCodeFormat, &CharBytes);
		Info.FileAddr += CharBytes;
		if (CharCode == Info.LF) return;
	}
}

// 名前の長さを調べる( 本家通り、調べる位置は 1 バイトずつ進める )
static void IniGetName(const IniInfo& Info, size_t& NameBytes, bool EqualEnd)
{
	NameBytes = 0;
	while (Info.FileAddr + NameBytes < Info.FileSize)
	{
		int CharBytes;
		const unsigned int CharCode = IniGetCharCode(Info.FileBuffer + Info.FileAddr + NameBytes, Info.IniFileCharCodeFormat, &CharBytes);

		if ((EqualEnd && CharCode == Info.Equal) ||
			CharCode == Info.Space ||
			CharCode == Info.Tab ||
			CharCode == Info.CR ||
			CharCode == Info.LF ||
			CharCode == Info.BracketR)
		{
			return;
		}

		NameBytes++;
	}
}

// INI の形式の文字列を、出力の形式に変換して書き足す( 入りきらない分は書かない )
static void IniPutString(IniInfo& Info, const unsigned char* PutString, size_t PutBytes)
{
	int CharBytes = 0;

	for (size_t i = 0; i < PutBytes; i += CharBytes)
	{
		const unsigned int CharCode = IniGetCharCode(PutString + i, Info.IniFileCharCodeFormat, &CharBytes);

		char CharString[24] = {};
		const size_t PutCharBytes = PutCharCodeBufferBytes(
			ConvCharCodeInline(CharCode, Info.IniFileCharCodeFormat, Info.OutputCharCodeFormat),
			Info.OutputCharCodeFormat, CharString, 18);

		for (size_t j = 0; j < PutCharBytes; j += Info.UnitBytes)
		{
			if (Info.ReturnedStringBufferBytes < Info.DestBytes + Info.UnitBytes) return;

			// 本家通り、コピー元の位置は j を「コード単位の番号」として使う
			memcpy(Info.ReturnedStringBuffer + Info.DestBytes, CharString + j * Info.UnitBytes, Info.UnitBytes);
			Info.DestBytes += Info.UnitBytes;
		}
	}
}

// 引数の文字列を INI の形式に変換する( NULL は NULL のまま。失敗は false )
static bool IniConvertArgument(const char* String, int SrcFormat, int DestFormat, std::vector<char>& Buffer, const char*& Result)
{
	Result = nullptr;
	if (String == nullptr) return true;

	const int Bytes = ConvString(String, -1, SrcFormat, nullptr, BUFFERBYTES_CANCEL, DestFormat);
	if (Bytes < 0) return false;

	Buffer.assign(static_cast<size_t>(Bytes) + INI_PADDING_BYTES, 0);
	ConvString(String, -1, SrcFormat, Buffer.data(), static_cast<size_t>(Bytes), DestFormat);
	Result = Buffer.data();
	return true;
}

// 見つからなかったときは、Default を出力する
static int IniPutDefault(IniInfo& Info, const char* Default)
{
	// 終端も書けないときは、何も書かない( 本家は範囲の外に書く )
	if (Info.ReturnedStringBufferBytes < Info.UnitBytes) return 0;

	if (Default != nullptr)
	{
		const size_t Unit = IniUnitBytes(Info.IniFileCharCodeFormat);
		IniPutString(Info, reinterpret_cast<const unsigned char*>(Default), IniStringLength(Default, Unit) * Unit);
		if (Info.DestBytes > Info.ReturnedStringBufferBytes - Info.UnitBytes)
		{
			Info.DestBytes = Info.ReturnedStringBufferBytes - Info.UnitBytes;
		}
	}

	memset(Info.ReturnedStringBuffer + Info.DestBytes, 0, Info.UnitBytes);
	return static_cast<int>(Info.DestBytes / Info.UnitBytes);
}

// セクション名の一覧を取得する
static int IniListSections(IniInfo& Info)
{
	if (Info.ReturnedStringBufferBytes < Info.UnitBytes * 2) return 0;

	while (Info.FileAddr < Info.FileSize)
	{
		int CharBytes;
		const unsigned int CharCode = IniNextChar(Info, &CharBytes, true, false);
		if (Info.FileAddr >= Info.FileSize) break;

		// 大括弧だったらセクション
		if (CharCode == Info.BracketL)
		{
			Info.FileAddr += CharBytes;

			IniNextChar(Info, &CharBytes, false, true);
			if (Info.FileAddr >= Info.FileSize) break;

			if (CharBytes > 0)
			{
				size_t NameBytes;
				IniGetName(Info, NameBytes, false);
				if (NameBytes > 0)
				{
					IniPutString(Info, Info.FileBuffer + Info.FileAddr, NameBytes);
					Info.FileAddr += NameBytes;
					if (Info.DestBytes + Info.UnitBytes * 2 >= Info.ReturnedStringBufferBytes)
					{
						memset(Info.ReturnedStringBuffer + Info.ReturnedStringBufferBytes - Info.UnitBytes * 2, 0, Info.UnitBytes * 2);
						return static_cast<int>(Info.ReturnedStringBufferBytes - Info.UnitBytes * 2);
					}
					memset(Info.ReturnedStringBuffer + Info.DestBytes, 0, Info.UnitBytes);
					Info.DestBytes += Info.UnitBytes;
					if (Info.DestBytes + Info.UnitBytes * 3 > Info.ReturnedStringBufferBytes)
					{
						memset(Info.ReturnedStringBuffer + Info.DestBytes, 0, Info.UnitBytes);
						return static_cast<int>(Info.ReturnedStringBufferBytes);
					}
				}
			}
		}

		IniNextLine(Info);
	}

	memset(Info.ReturnedStringBuffer + Info.DestBytes, 0, Info.UnitBytes);
	return static_cast<int>(Info.DestBytes / Info.UnitBytes);
}

// キー名の一覧を取得する( 読み取り位置は、セクションの次の行 )
static int IniListKeys(IniInfo& Info)
{
	if (Info.ReturnedStringBufferBytes < Info.UnitBytes * 2) return 0;

	while (Info.FileAddr < Info.FileSize)
	{
		int CharBytes;
		unsigned int CharCode = IniNextChar(Info, &CharBytes, true, false);
		if (Info.FileAddr >= Info.FileSize || CharCode == Info.BracketL) break;

		size_t NameBytes;
		IniGetName(Info, NameBytes, true);
		if (NameBytes > 0)
		{
			const unsigned char* Addr = Info.FileBuffer + Info.FileAddr;
			Info.FileAddr += NameBytes;

			// 次の文字が = かどうかを確認
			CharCode = IniNextChar(Info, &CharBytes, true, true);
			if (Info.FileAddr < Info.FileSize && CharCode == Info.Equal)
			{
				Info.FileAddr += CharBytes;

				IniPutString(Info, Addr, NameBytes);
				if (Info.DestBytes + Info.UnitBytes * 2 > Info.ReturnedStringBufferBytes)
				{
					memset(Info.ReturnedStringBuffer + Info.ReturnedStringBufferBytes - Info.UnitBytes * 2, 0, Info.UnitBytes * 2);
					return static_cast<int>(Info.ReturnedStringBufferBytes / Info.UnitBytes) - 2;
				}
				memset(Info.ReturnedStringBuffer + Info.DestBytes, 0, Info.UnitBytes);
				Info.DestBytes += Info.UnitBytes;
				if (Info.DestBytes + Info.UnitBytes * 3 > Info.ReturnedStringBufferBytes)
				{
					memset(Info.ReturnedStringBuffer + Info.DestBytes, 0, Info.UnitBytes);
					return static_cast<int>(Info.ReturnedStringBufferBytes / Info.UnitBytes) - 1;
				}
			}
		}

		IniNextLine(Info);
	}

	memset(Info.ReturnedStringBuffer + Info.DestBytes, 0, Info.UnitBytes);
	return static_cast<int>(Info.DestBytes / Info.UnitBytes);
}

// キーの値を取得する( 読み取り位置は、セクションの次の行 )
static int IniGetValue(IniInfo& Info, const char* KeyName, size_t KeyNameBytes, const char* Default)
{
	if (Info.ReturnedStringBufferBytes <= Info.UnitBytes)
	{
		if (Info.ReturnedStringBufferBytes == Info.UnitBytes)
		{
			memset(Info.ReturnedStringBuffer, 0, Info.ReturnedStringBufferBytes);
		}
		return 0;
	}

	// キーの検索
	int CharBytes;
	while (Info.FileAddr < Info.FileSize)
	{
		const unsigned int CharCode = IniNextChar(Info, &CharBytes, true, false);
		if (Info.FileAddr >= Info.FileSize || CharCode == Info.BracketL)
		{
			return IniPutDefault(Info, Default);
		}

		size_t NameBytes;
		IniGetName(Info, NameBytes, true);
		if (KeyNameBytes == NameBytes && memcmp(Info.FileBuffer + Info.FileAddr, KeyName, NameBytes) == 0)
		{
			Info.FileAddr += NameBytes;
			break;
		}
		Info.FileAddr += NameBytes;

		IniNextLine(Info);
	}
	if (Info.FileAddr >= Info.FileSize) return IniPutDefault(Info, Default);

	// 次の文字が = かどうかを確認
	unsigned int CharCode = IniNextChar(Info, &CharBytes, true, true);
	if (Info.FileAddr >= Info.FileSize || CharCode != Info.Equal) return IniPutDefault(Info, Default);
	Info.FileAddr += CharBytes;

	// 値の先頭から行末までを取得する
	CharCode = IniNextChar(Info, &CharBytes, false, true);
	size_t NameBytes = 0;
	if (CharCode != 0)
	{
		while (Info.FileAddr + NameBytes < Info.FileSize)
		{
			CharCode = IniGetCharCode(Info.FileBuffer + Info.FileAddr + NameBytes, Info.IniFileCharCodeFormat, &CharBytes);
			if (CharCode == Info.CR || CharCode == Info.LF) break;
			NameBytes += CharBytes;
		}
	}
	if (NameBytes == 0)
	{
		memset(Info.ReturnedStringBuffer, 0, Info.UnitBytes);
		return 0;
	}

	IniPutString(Info, Info.FileBuffer + Info.FileAddr, NameBytes);
	if (Info.DestBytes > Info.ReturnedStringBufferBytes - Info.UnitBytes)
	{
		Info.DestBytes = Info.ReturnedStringBufferBytes - Info.UnitBytes;
	}
	memset(Info.ReturnedStringBuffer + Info.DestBytes, 0, Info.UnitBytes);
	return static_cast<int>(Info.DestBytes / Info.UnitBytes);
}

// ------------------------------------------------------------------------------------------------
// メモリ上の INI から文字列を取得する
// ------------------------------------------------------------------------------------------------
int GetPrivateProfileStringDxForMem(const char* AppName, const char* KeyName, const char* Default, char* ReturnedStringBuffer, size_t ReturnedStringBufferBytes, const void* IniFileImage, size_t IniFileImageBytes, int IniFileCharCodeFormat)
{
	if (ReturnedStringBuffer == nullptr || IniFileImage == nullptr) return -1;

	std::vector<unsigned char> Image(IniFileImageBytes + INI_PADDING_BYTES, 0);
	if (IniFileImageBytes > 0) memcpy(Image.data(), IniFileImage, IniFileImageBytes);

	IniInfo Info = {};
	Info.FileBuffer = Image.data();
	Info.FileSize = IniFileImageBytes;

	// ファイルの文字コードをチェック
	const int UseFormat = GetUseCharCodeFormat();
	if (IniFileCharCodeFormat < 0) IniFileCharCodeFormat = UseFormat;

	// 本家通り、UTF-16 の BOM は大きさが 2 バイトのときだけ調べる
	if (Info.FileSize >= 3)
	{
		if (Image[0] == 0xef && Image[1] == 0xbb && Image[2] == 0xbf)
		{
			IniFileCharCodeFormat = DX_CHARCODEFORMAT_UTF8;
			Info.FileAddr = 3;
		}
	}
	else if (Info.FileSize >= 2)
	{
		if (Image[0] == 0xff && Image[1] == 0xfe)
		{
			IniFileCharCodeFormat = DX_CHARCODEFORMAT_UTF16LE;
			Info.FileAddr = 2;
		}
		else if (Image[0] == 0xfe && Image[1] == 0xff)
		{
			IniFileCharCodeFormat = DX_CHARCODEFORMAT_UTF16BE;
			Info.FileAddr = 2;
		}
	}

	Info.IniFileCharCodeFormat = IniFileCharCodeFormat;
	Info.OutputCharCodeFormat = UseFormat;
	Info.UnitBytes = IniUnitBytes(UseFormat);
	Info.ReturnedStringBuffer = ReturnedStringBuffer;
	Info.ReturnedStringBufferBytes = ReturnedStringBufferBytes;
	Info.DestBytes = 0;

	// ファイルの形式に合わせた文字列の準備
	std::vector<char> AppNameBuffer;
	std::vector<char> KeyNameBuffer;
	std::vector<char> DefaultBuffer;
	const char* UseAppName = nullptr;
	const char* UseKeyName = nullptr;
	const char* UseDefault = nullptr;
	if (!IniConvertArgument(AppName, UseFormat, IniFileCharCodeFormat, AppNameBuffer, UseAppName)) return -1;
	if (!IniConvertArgument(KeyName, UseFormat, IniFileCharCodeFormat, KeyNameBuffer, UseKeyName)) return -1;
	if (!IniConvertArgument(Default, UseFormat, IniFileCharCodeFormat, DefaultBuffer, UseDefault)) return -1;

	Info.Semicolon = ConvCharCodeInline(';', DX_CHARCODEFORMAT_ASCII, IniFileCharCodeFormat);
	Info.BracketL = ConvCharCodeInline('[', DX_CHARCODEFORMAT_ASCII, IniFileCharCodeFormat);
	Info.BracketR = ConvCharCodeInline(']', DX_CHARCODEFORMAT_ASCII, IniFileCharCodeFormat);
	Info.Equal = ConvCharCodeInline('=', DX_CHARCODEFORMAT_ASCII, IniFileCharCodeFormat);
	Info.Space = ConvCharCodeInline(' ', DX_CHARCODEFORMAT_ASCII, IniFileCharCodeFormat);
	Info.Tab = ConvCharCodeInline('\t', DX_CHARCODEFORMAT_ASCII, IniFileCharCodeFormat);
	Info.CR = ConvCharCodeInline('\r', DX_CHARCODEFORMAT_ASCII, IniFileCharCodeFormat);
	Info.LF = ConvCharCodeInline('\n', DX_CHARCODEFORMAT_ASCII, IniFileCharCodeFormat);

	// セクションとキーのバイト数
	const size_t IniUnit = IniUnitBytes(IniFileCharCodeFormat);
	const size_t AppNameBytes = UseAppName != nullptr ? IniStringLength(UseAppName, IniUnit) * IniUnit : 0;
	const size_t KeyNameBytes = UseKeyName != nullptr ? IniStringLength(UseKeyName, IniUnit) * IniUnit : 0;

	// セクションの一覧の場合
	if (UseAppName == nullptr) return IniListSections(Info);

	// セクションの検索
	while (Info.FileAddr < Info.FileSize)
	{
		int CharBytes;
		const unsigned int CharCode = IniNextChar(Info, &CharBytes, true, false);
		if (Info.FileAddr >= Info.FileSize) return IniPutDefault(Info, UseDefault);

		if (CharCode == Info.BracketL)
		{
			Info.FileAddr += CharBytes;

			IniNextChar(Info, &CharBytes, false, true);
			if (Info.FileAddr >= Info.FileSize) return IniPutDefault(Info, UseDefault);

			if (CharBytes > 0)
			{
				size_t NameBytes;
				IniGetName(Info, NameBytes, false);
				if (AppNameBytes == NameBytes && memcmp(Info.FileBuffer + Info.FileAddr, UseAppName, NameBytes) == 0)
				{
					break;
				}
				Info.FileAddr += NameBytes;
			}
		}

		IniNextLine(Info);
	}
	if (Info.FileAddr >= Info.FileSize) return IniPutDefault(Info, UseDefault);
	IniNextLine(Info);

	if (UseKeyName == nullptr) return IniListKeys(Info);

	return IniGetValue(Info, UseKeyName, KeyNameBytes, UseDefault);
}

// ファイルを開く
static FILE* IniOpenFile(const char* Path)
{
	const int Format = GetUseCharCodeFormat();
#ifdef _WIN32
	const int PathFormat = DX_CHARCODEFORMAT_UTF16LE;
#else
	const int PathFormat = DX_CHARCODEFORMAT_UTF8;
#endif
	const int Bytes = ConvString(Path, -1, Format, nullptr, BUFFERBYTES_CANCEL, PathFormat);
	if (Bytes <= 0) return nullptr;

	std::vector<char> Converted(static_cast<size_t>(Bytes) + INI_PADDING_BYTES, 0);
	ConvString(Path, -1, Format, Converted.data(), static_cast<size_t>(Bytes), PathFormat);

#ifdef _WIN32
	std::vector<wchar_t> Wide(Converted.size() / sizeof(wchar_t) + 1, L'\0');
	memcpy(Wide.data(), Converted.data(), static_cast<size_t>(Bytes));
	FILE* fp = nullptr;
	if (_wfopen_s(&fp, Wide.data(), L"rb") != 0) return nullptr;
	return fp;
#else
	return fopen(Converted.data(), "rb");
#endif
}

// ファイルを丸ごと読み込む
static bool IniLoadFile(const char* Path, std::vector<unsigned char>& Data)
{
	if (Path == nullptr) return false;

	FILE* fp = IniOpenFile(Path);
	if (fp == nullptr) return false;

	bool Result = false;
	if (fseek(fp, 0, SEEK_END) == 0)
	{
		const long Size = ftell(fp);
		if (Size >= 0 && fseek(fp, 0, SEEK_SET) == 0)
		{
			// 大きさが 0 でも data() が NULL にならないように、1 バイト多く確保する
			Data.assign(static_cast<size_t>(Size) + 1, 0);
			Result = fread(Data.data(), 1, static_cast<size_t>(Size), fp) == static_cast<size_t>(Size);
		}
	}

	fclose(fp);
	return Result;
}

int GetPrivateProfileStringDx(const char* AppName, const char* KeyName, const char* Default, char* ReturnedStringBuffer, size_t ReturnedStringBufferBytes, const char* IniFilePath, int IniFileCharCodeFormat)
{
	std::vector<unsigned char> Data;
	if (!IniLoadFile(IniFilePath, Data)) return -1;

	return GetPrivateProfileStringDxForMem(AppName, KeyName, Default, ReturnedStringBuffer, ReturnedStringBufferBytes, Data.data(), Data.size() - 1, IniFileCharCodeFormat);
}

// 文字列を数値にする( 本家の CL_atoi。範囲を超えたら、int の最大値か最小値 )
static int IniStringToInt(const char* String, int CharCodeFormat)
{
	int CharBytes;
	unsigned int Code = IniGetCharCode(String, CharCodeFormat, &CharBytes);
	auto Next = [&]()
	{
		String += CharBytes;
		Code = IniGetCharCode(String, CharCodeFormat, &CharBytes);
	};

	while (Code == ' ' || Code == '\n' || Code == '\r' || Code == '\t' || Code == '\v' || Code == '\f') Next();

	const bool Minus = Code == '-';
	if (Code == '-' || Code == '+') Next();

	const long long Limit = Minus ? -static_cast<long long>(INT_MIN) : INT_MAX;
	long long Total = 0;
	while (Code >= '0' && Code <= '9')
	{
		Total = Total * 10 + (Code - '0');
		if (Total > Limit) Total = Limit;
		Next();
	}

	return static_cast<int>(Minus ? -Total : Total);
}

// 取得した文字列を数値にする( 取得できなければ Default )
static int IniResultToInt(int Size, const char* String, int Default)
{
	if (Size <= 0) return Default;
	return IniStringToInt(String, GetUseCharCodeFormat());
}

int GetPrivateProfileIntDx(const char* AppName, const char* KeyName, int Default, const char* IniFilePath, int IniFileCharCodeFormat)
{
	if (AppName == nullptr || KeyName == nullptr) return Default;

	char TempString[INI_INT_BUFFER_BYTES + INI_PADDING_BYTES] = {};
	const int Size = GetPrivateProfileStringDx(AppName, KeyName, nullptr, TempString, INI_INT_BUFFER_BYTES, IniFilePath, IniFileCharCodeFormat);
	return IniResultToInt(Size, TempString, Default);
}

int GetPrivateProfileIntDxForMem(const char* AppName, const char* KeyName, int Default, const void* IniFileImage, size_t IniFileImageBytes, int IniFileCharCodeFormat)
{
	if (AppName == nullptr || KeyName == nullptr) return Default;

	char TempString[INI_INT_BUFFER_BYTES + INI_PADDING_BYTES] = {};
	const int Size = GetPrivateProfileStringDxForMem(AppName, KeyName, nullptr, TempString, INI_INT_BUFFER_BYTES, IniFileImage, IniFileImageBytes, IniFileCharCodeFormat);
	return IniResultToInt(Size, TempString, Default);
}

// ------------------------------------------------------------------------------------------------
// 長さを指定する版
// ------------------------------------------------------------------------------------------------

// Length( コード単位の数 )までをコピーして、ヌル文字を付ける( NULL は NULL のまま )
static const char* IniCopyWithStrLen(const char* String, size_t Length, std::string& Buffer)
{
	if (String == nullptr) return nullptr;

	const size_t Unit = IniUnitBytes(GetUseCharCodeFormat());
	static const char Zero[4] = {};
	size_t Count = 0;
	while (Count < Length && memcmp(String + Count * Unit, Zero, Unit) != 0) Count++;

	Buffer.assign(String, Count * Unit);
	Buffer.append(INI_PADDING_BYTES, '\0');
	return Buffer.data();
}

int GetPrivateProfileStringDxWithStrLen(const char* AppName, size_t AppNameLength, const char* KeyName, size_t KeyNameLength, const char* Default, size_t DefaultLength, char* ReturnedStringBuffer, size_t ReturnedStringBufferBytes, const char* IniFilePath, size_t IniFilePathLength, int IniFileCharCodeFormat)
{
	// 本家通り、Default はそのまま渡す
	(void)DefaultLength;

	std::string App;
	std::string Key;
	std::string Path;
	const char* UseApp = IniCopyWithStrLen(AppName, AppNameLength, App);
	const char* UseKey = IniCopyWithStrLen(KeyName, KeyNameLength, Key);
	const char* UsePath = IniCopyWithStrLen(IniFilePath, IniFilePathLength, Path);
	return GetPrivateProfileStringDx(UseApp, UseKey, Default, ReturnedStringBuffer, ReturnedStringBufferBytes, UsePath, IniFileCharCodeFormat);
}

int GetPrivateProfileIntDxWithStrLen(const char* AppName, size_t AppNameLength, const char* KeyName, size_t KeyNameLength, int Default, const char* IniFilePath, size_t IniFilePathLength, int IniFileCharCodeFormat)
{
	std::string App;
	std::string Key;
	std::string Path;
	const char* UseApp = IniCopyWithStrLen(AppName, AppNameLength, App);
	const char* UseKey = IniCopyWithStrLen(KeyName, KeyNameLength, Key);
	const char* UsePath = IniCopyWithStrLen(IniFilePath, IniFilePathLength, Path);
	return GetPrivateProfileIntDx(UseApp, UseKey, Default, UsePath, IniFileCharCodeFormat);
}

int GetPrivateProfileStringDxForMemWithStrLen(const char* AppName, size_t AppNameLength, const char* KeyName, size_t KeyNameLength, const char* Default, size_t DefaultLength, char* ReturnedStringBuffer, size_t ReturnedStringBufferBytes, const void* IniFileImage, size_t IniFileImageBytes, int IniFileCharCodeFormat)
{
	// 本家通り、Default はそのまま渡す
	(void)DefaultLength;

	std::string App;
	std::string Key;
	const char* UseApp = IniCopyWithStrLen(AppName, AppNameLength, App);
	const char* UseKey = IniCopyWithStrLen(KeyName, KeyNameLength, Key);
	return GetPrivateProfileStringDxForMem(UseApp, UseKey, Default, ReturnedStringBuffer, ReturnedStringBufferBytes, IniFileImage, IniFileImageBytes, IniFileCharCodeFormat);
}

int GetPrivateProfileIntDxForMemWithStrLen(const char* AppName, size_t AppNameLength, const char* KeyName, size_t KeyNameLength, int Default, const void* IniFileImage, size_t IniFileImageBytes, int IniFileCharCodeFormat)
{
	std::string App;
	std::string Key;
	const char* UseApp = IniCopyWithStrLen(AppName, AppNameLength, App);
	const char* UseKey = IniCopyWithStrLen(KeyName, KeyNameLength, Key);
	return GetPrivateProfileIntDxForMem(UseApp, UseKey, Default, IniFileImage, IniFileImageBytes, IniFileCharCodeFormat);
}

