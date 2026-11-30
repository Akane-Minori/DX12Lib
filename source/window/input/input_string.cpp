// 文字入力の共通部分（文字バッファと、取り出す関数）。OS に依存する型や処理は入れない。
// 文字は UTF-16 の単位でためる。受け口は OS ごと（Windows は input_string_win.cpp）。
#include "input.h"
#include "input_internal.h"
#include "../../system/system.h"
#include "../../system/system_internal.h"
#include "../../system/charcode/charcode.h"

#include <chrono>
#include <cstring>
#include <thread>

#define CHARBUFFER_SIZE     (1024)          // 文字コードバッファ容量

static unsigned short g_CharBuffer[CHARBUFFER_SIZE + 1];
static int g_StPoint = 0;                   // 次に取り出す位置
static int g_EdPoint = 0;                   // 次に追加する位置

// StockInputChar に渡された、1文字に足りないバイト
static char g_TempStock[16];
static int g_TempStockNum = 0;

// GetInputChar でまだ返していないバイト（変換結果の末尾の 0 も含む。本家と同じ）
static char g_TempGetStock[16];
static int g_TempGetStockNum = 0;

// 位置を1つ進める
static int NextPoint(int Point)
{
    return Point == CHARBUFFER_SIZE ? 0 : Point + 1;
}

// 上位サロゲートかどうか
static int IsHighSurrogate(unsigned short Code)
{
    return (Code & 0xfc00) == 0xd800 ? 1 : 0;
}

void InputString_Reset(void)
{
    std::memset(g_CharBuffer, 0, sizeof(g_CharBuffer));
    g_StPoint = 0;
    g_EdPoint = 0;
    std::memset(g_TempStock, 0, sizeof(g_TempStock));
    g_TempStockNum = 0;
    std::memset(g_TempGetStock, 0, sizeof(g_TempGetStock));
    g_TempGetStockNum = 0;

    InputKeyInput_Reset();     // 入力ハンドルと、その設定
}

int InputString_IsFull(void)
{
    return NextPoint(g_EdPoint) == g_StPoint ? 1 : 0;
}

int InputString_StockUTF16(unsigned short Code)
{
    if (InputString_IsFull()) return -1;

    g_CharBuffer[g_EdPoint] = Code;
    g_EdPoint = NextPoint(g_EdPoint);
    return 0;
}

int StockInputChar(char CharCode)
{
    g_TempStock[g_TempStockNum] = CharCode;
    g_TempStock[g_TempStockNum + 1] = 0;
    g_TempStockNum++;

    const int CharCodeFormat = GetUseCharCodeFormat();
    const int CharBytes = GetCharBytes(CharCodeFormat, g_TempStock);
    if (CharBytes == 1)
    {
        // 本家と同じく、符号付きのまま広げる
        InputString_StockUTF16((unsigned short)(signed char)CharCode);
        g_TempStockNum = 0;
    }
    else if (g_TempStockNum >= CharBytes)
    {
        // UTF-16 などのヌル文字のために、後ろも 0 にする
        std::memset(g_TempStock + g_TempStockNum, 0, sizeof(g_TempStock) - g_TempStockNum);

        // 変換結果は UTF-16LE のバイト列。CPU の並びに依存しないように組み立てる
        unsigned char Dest[32] = {};
        const int Bytes = ConvString(g_TempStock, -1, CharCodeFormat, reinterpret_cast<char*>(Dest), sizeof(Dest), DX_CHARCODEFORMAT_UTF16LE);
        for (int i = 0; i < Bytes / 2 - 1; i++)
        {
            InputString_StockUTF16((unsigned short)(Dest[i * 2] | (Dest[i * 2 + 1] << 8)));
        }
        g_TempStockNum = 0;
    }
    return 0;
}

// バッファから UTF-16 の1単位を取り出す（なければ 0）
static unsigned short GetInputCharUTF16(int DeleteFlag)
{
    if (g_EdPoint == g_StPoint) return 0;

    const unsigned short Code = g_CharBuffer[g_StPoint];
    if (DeleteFlag) g_StPoint = NextPoint(g_StPoint);
    return Code;
}

int InputString_GetOneCharUTF16(unsigned short* Char)
{
    Char[0] = 0;
    Char[1] = 0;
    if (g_EdPoint == g_StPoint) return 0;

    const int First = g_StPoint;
    Char[0] = GetInputCharUTF16(1);
    if (!IsHighSurrogate(Char[0])) return 1;

    if (g_EdPoint == g_StPoint)
    {
        g_StPoint = First;
        Char[0] = 0;
        return 0;
    }
    Char[1] = GetInputCharUTF16(1);
    return 2;
}

char GetInputChar(int DeleteFlag)
{
    if (g_TempGetStockNum == 0)
    {
        // DeleteFlag が FALSE でも、1文字分は取り出して保存しておく（本家と同じ）
        do
        {
            unsigned short Code[2] = { 0, 0 };
            Code[0] = GetInputCharUTF16(TRUE);
            if (Code[0] == 0) return 0;
            if (IsHighSurrogate(Code[0])) Code[1] = GetInputCharUTF16(TRUE);

            unsigned char Src[6] = {};
            for (int i = 0; i < 2; i++)
            {
                Src[i * 2] = (unsigned char)(Code[i] & 0xff);
                Src[i * 2 + 1] = (unsigned char)(Code[i] >> 8);
            }
            g_TempGetStockNum = ConvString(reinterpret_cast<const char*>(Src), -1, DX_CHARCODEFORMAT_UTF16LE,
                                           g_TempGetStock, sizeof(g_TempGetStock), GetUseCharCodeFormat());
        } while (g_TempGetStockNum <= 0);
    }

    const char Result = g_TempGetStock[0];
    if (DeleteFlag)
    {
        g_TempGetStockNum--;
        if (g_TempGetStockNum > 0) std::memmove(g_TempGetStock, g_TempGetStock + 1, (size_t)g_TempGetStockNum);
    }
    return Result;
}

int GetOneChar(char* CharBuffer, int DeleteFlag)
{
    if (CharBuffer == nullptr) return -1;

    CharBuffer[0] = GetInputChar(FALSE);
    if (CharBuffer[0] == 0) return 0;

    // UTF-16 の長さは2バイトを見て調べるので、続きのバイトも渡す
    char Head[2] = { CharBuffer[0], g_TempGetStockNum > 1 ? g_TempGetStock[1] : (char)0 };
    if (GetCharBytes(GetUseCharCodeFormat(), Head) == 1)
    {
        if (DeleteFlag) GetInputChar(TRUE);
        return 1;
    }

    const int Result = g_TempGetStockNum;
    std::memcpy(CharBuffer, g_TempGetStock, (size_t)g_TempGetStockNum);
    if (DeleteFlag) g_TempGetStockNum = 0;
    return Result;
}

// メッセージ処理をして、終了要求が出ていなければ 1（初期化していないときは 0）
static int ProcessWait(void)
{
    if (DxLib_InitializeFlag != TRUE) return 0;
    return ProcessMessage() == 0 ? 1 : 0;
}

char GetInputCharWait(int DeleteFlag)
{
    char Result = 0;
    while (ProcessWait())
    {
        Result = GetInputChar(DeleteFlag);
        if (Result != 0) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return Result;
}

int GetOneCharWait(char* CharBuffer, int DeleteFlag)
{
    if (CharBuffer == nullptr) return -1;

    int Result = 0;
    while (ProcessWait())
    {
        Result = GetOneChar(CharBuffer, DeleteFlag);
        if (Result != 0) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return Result;
}

int ClearInputCharBuf(void)
{
    // 届いているメッセージを処理しながら読み捨てる
    while (ProcessWait())
    {
        if (GetInputChar(TRUE) == 0) break;
    }

    g_TempStockNum = 0;
    g_TempGetStockNum = 0;
    g_StPoint = 0;
    g_EdPoint = 0;
    return 0;
}

int GetCtrlCodeCmp(char Char)
{
    static const int Table[] =
    {
        CTRL_CODE_DEL, CTRL_CODE_LEFT, CTRL_CODE_RIGHT, CTRL_CODE_UP, CTRL_CODE_DOWN,
        CTRL_CODE_HOME, CTRL_CODE_END, CTRL_CODE_PAGE_UP, CTRL_CODE_PAGE_DOWN,
    };
    for (int Code : Table)
    {
        if (Code == Char) return 1;
    }
    return 0;
}

