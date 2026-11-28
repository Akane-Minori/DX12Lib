#pragma once

// charcode.cpp と charcode_table.cpp だけが使う

// 本家の CHECK_SHIFTJIS_2BYTE
inline bool CheckShiftJis2Byte(unsigned char Byte)
{
	return (unsigned char)((unsigned char)(Byte ^ 0x20) - (unsigned char)0xa1) < 0x3c;
}

// 表を使う文字コード形式( SHIFTJIS、GB2312、UHC、BIG5、WINDOWS_1252、ISO_IEC_8859_15 )かどうか
bool IsCharCodeTableFormat(int CharCodeFormat);

// 文字コード形式の表( 初回に作る )。登録が無いとき、表を使う形式でないときは 0 を返す
//   ToUTF16  ：その形式の文字コード → UTF-16
//   FromUTF16：UTF-16 → その形式の文字コード
unsigned short GetCharCodeTableToUTF16(int CharCodeFormat, unsigned int Code);
unsigned short GetCharCodeTableFromUTF16(int CharCodeFormat, unsigned int UTF16Code);
