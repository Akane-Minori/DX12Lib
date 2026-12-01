#pragma once

#include <stddef.h>                 // size_t

// ------------------------------------------------------------------------------------------------
// INI ファイルの読み取り( 本家の GetPrivateProfile～Dx 系 )
//   文字列の引数と出力の文字コード形式は SetUseCharCodeFormat の形式
//   IniFileCharCodeFormat は INI の文字コード形式( -1 は SetUseCharCodeFormat の形式 )
//   WithStrLen 版の長さはコード単位の数( 本家通り、DefaultLength は使わない )
// ------------------------------------------------------------------------------------------------

// 文字列を取得する。戻り値は取得した長さ( コード単位 )、失敗は -1
//   AppName が NULL ならセクション名の一覧、KeyName が NULL ならキー名の一覧
int GetPrivateProfileStringDx(const char* AppName, const char* KeyName, const char* Default, char* ReturnedStringBuffer, size_t ReturnedStringBufferBytes, const char* IniFilePath, int IniFileCharCodeFormat = -1);
int GetPrivateProfileStringDxWithStrLen(const char* AppName, size_t AppNameLength, const char* KeyName, size_t KeyNameLength, const char* Default, size_t DefaultLength, char* ReturnedStringBuffer, size_t ReturnedStringBufferBytes, const char* IniFilePath, size_t IniFilePathLength, int IniFileCharCodeFormat = -1);

// 数値を取得する
int GetPrivateProfileIntDx(const char* AppName, const char* KeyName, int Default, const char* IniFilePath, int IniFileCharCodeFormat = -1);
int GetPrivateProfileIntDxWithStrLen(const char* AppName, size_t AppNameLength, const char* KeyName, size_t KeyNameLength, int Default, const char* IniFilePath, size_t IniFilePathLength, int IniFileCharCodeFormat = -1);

// メモリ上の INI から読み込む版
int GetPrivateProfileStringDxForMem(const char* AppName, const char* KeyName, const char* Default, char* ReturnedStringBuffer, size_t ReturnedStringBufferBytes, const void* IniFileImage, size_t IniFileImageBytes, int IniFileCharCodeFormat = -1);
int GetPrivateProfileStringDxForMemWithStrLen(const char* AppName, size_t AppNameLength, const char* KeyName, size_t KeyNameLength, const char* Default, size_t DefaultLength, char* ReturnedStringBuffer, size_t ReturnedStringBufferBytes, const void* IniFileImage, size_t IniFileImageBytes, int IniFileCharCodeFormat = -1);
int GetPrivateProfileIntDxForMem(const char* AppName, const char* KeyName, int Default, const void* IniFileImage, size_t IniFileImageBytes, int IniFileCharCodeFormat = -1);
int GetPrivateProfileIntDxForMemWithStrLen(const char* AppName, size_t AppNameLength, const char* KeyName, size_t KeyNameLength, int Default, const void* IniFileImage, size_t IniFileImageBytes, int IniFileCharCodeFormat = -1);
