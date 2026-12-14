// 文字入力の共通部分（文字バッファと、取り出す関数）。OS に依存する型や処理は入れない。
// 文字は UTF-16 の単位でためる。受け口は OS ごと（Windows は input_string_win.cpp）。
#include "input.h"
#include "input_internal.h"
#include "../../system/system.h"
#include "../../system/system_internal.h"
#include "../../system/charcode/charcode.h"

#include <chrono>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#define CHARBUFFER_SIZE     (1024)          // 文字コードバッファ容量
#define IME_ATTR_INPUT      (0)             // 文字の属性：入力中（本家 ATTR_INPUT）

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

// ------------------------------------------------------------------------------------------------
// 日本語入力（IME の状態は OS ごとの受け口が持つ。Windows は input_string_win.cpp）
// ------------------------------------------------------------------------------------------------
#ifndef _WIN32
void Input_IME_Refresh(int, int) {}
int Input_IME_IsEnabled(void) { return 0; }
const InputIMEState* Input_IME_GetState(void) { return nullptr; }
int Input_IME_GetModeStr(unsigned short*) { return -1; }
void Input_IME_SetCompositionString(const unsigned short*) {}
#endif

// UTF-16 の先頭から Point 単位のあいだにある文字数（本家 GetStringPoint2_WCHAR_T）
static int CountCharsInUnits(const unsigned short* String, int Point)
{
    int i = 0;
    int p = 0;
    while (i < Point)
    {
        if (String[i] == 0) break;
        if (String[i] >= 0xD800 && String[i] <= 0xDBFF && String[i + 1] != 0) i += 2;
        else i++;
        p++;
    }
    return p;
}

// UTF-16 の先頭から Units 単位（負なら終端まで）を、SetUseCharCodeFormat の形式の文字列にする。
// 戻り値は終端のバイトも含む
static std::string ConvFromUTF16(const unsigned short* String, int Units)
{
    int Length = 0;
    while (String[Length] != 0 && (Units < 0 || Length < Units)) Length++;

    std::vector<char> Src((size_t)Length * 2 + 2, 0);
    for (int i = 0; i < Length; i++)
    {
        Src[(size_t)i * 2] = (char)(String[i] & 0xff);
        Src[(size_t)i * 2 + 1] = (char)(String[i] >> 8);
    }

    const int Format = GetUseCharCodeFormat();
    const int Size = ConvString(Src.data(), -1, DX_CHARCODEFORMAT_UTF16LE, nullptr, BUFFERBYTES_CANCEL, Format);
    if (Size <= 0) return std::string();

    std::vector<char> Dest((size_t)Size + 4, 0);
    ConvString(Src.data(), -1, DX_CHARCODEFORMAT_UTF16LE, Dest.data(), Dest.size(), Format);
    return std::string(Dest.data(), (size_t)Size);
}

// 変換した文字列の、終端までのバイト数（本家の strlen。UTF-16 や UTF-32 の形式では位置がずれる）
static int ByteLengthOf(const std::string& Converted)
{
    return (int)std::strlen(Converted.c_str());
}

int GetIMEInputModeStr(char* GetBuffer)
{
    if (GetBuffer == nullptr) return -1;

    unsigned short Mode[129] = {};
    if (Input_IME_GetModeStr(Mode) == -1) return -1;

    const std::string Converted = ConvFromUTF16(Mode, -1);
    std::memcpy(GetBuffer, Converted.data(), Converted.size());
    return 0;
}

const IMEINPUTDATA* GetIMEInputData(void)
{
    static IMEINPUTDATA Data;
    static std::string InputString;
    static std::vector<IMEINPUTCLAUSEDATA> Clauses;
    static std::vector<std::string> CandidateStrings;
    static std::vector<const char*> CandidatePointers;

    // IME を使っていない、または入力中ではないときは何も返さない
    const InputIMEState* State = Input_IME_GetState();
    if (State == nullptr || State->InputString[0] == 0) return nullptr;

    std::memset(&Data, 0, sizeof(Data));

    // 文字列とカーソルの位置
    InputString = ConvFromUTF16(State->InputString, -1);
    Data.InputString = InputString.c_str();
    const int CharPositionW = CountCharsInUnits(State->InputString, State->InputPoint);
    Data.CursorPosition = ByteLengthOf(ConvFromUTF16(State->InputString, CharPositionW));

    // 文節の情報
    Clauses.clear();
    Data.SelectClause = -1;
    if (State->ClauseNum > 1)
    {
        Data.ClauseNum = State->ClauseNum - 1;
        Clauses.resize((size_t)Data.ClauseNum);
        for (int i = 0; i < Data.ClauseNum; i++)
        {
            const int CharPosition0 = CountCharsInUnits(State->InputString, State->ClauseData[i]);
            const int CharPosition1 = CountCharsInUnits(State->InputString, State->ClauseData[i + 1]);
            const int BytePosition0 = ByteLengthOf(ConvFromUTF16(State->InputString, CharPosition0));
            const int BytePosition1 = ByteLengthOf(ConvFromUTF16(State->InputString, CharPosition1));
            Clauses[(size_t)i].Position = BytePosition0;
            Clauses[(size_t)i].Length = BytePosition1 - BytePosition0;
            if (CharPosition0 == CharPositionW) Data.SelectClause = i;
        }
        Data.ClauseData = Clauses.data();
    }
    else
    {
        Data.ClauseNum = 0;
        Data.ClauseData = nullptr;
    }

    // 変換候補の情報
    CandidateStrings.clear();
    CandidatePointers.clear();
    if (State->CandidateNum > 0)
    {
        for (int i = 0; i < State->CandidateNum; i++) CandidateStrings.push_back(ConvFromUTF16(State->CandidateStrings[i], -1));
        for (int i = 0; i < State->CandidateNum; i++) CandidatePointers.push_back(CandidateStrings[(size_t)i].c_str());
        Data.CandidateList = CandidatePointers.data();
        Data.CandidateNum = State->CandidateNum;
        Data.SelectCandidate = State->CandidateSelection;
    }
    else
    {
        Data.CandidateList = nullptr;
        Data.CandidateNum = 0;
        Data.SelectCandidate = 0;
    }

    // 文字変換中かどうか（入力中の文字が 1 つも無ければ変換中）
    if (State->CharAttrNum == 0)
    {
        Data.ConvertFlag = FALSE;
    }
    else
    {
        int i = 0;
        while (i < State->CharAttrNum && State->CharAttr[i] != IME_ATTR_INPUT) i++;
        Data.ConvertFlag = i == State->CharAttrNum ? TRUE : FALSE;
    }
    return &Data;
}

static int SetIMEInputStringCommon(const char* String, int SrcLength)
{
    if (String == nullptr) return -1;

    const int Format = GetUseCharCodeFormat();
    const int Size = ConvString(String, SrcLength, Format, nullptr, BUFFERBYTES_CANCEL, DX_CHARCODEFORMAT_UTF16LE);
    if (Size < 2) return -1;

    std::vector<char> Bytes((size_t)Size + 2, 0);
    ConvString(String, SrcLength, Format, Bytes.data(), Bytes.size(), DX_CHARCODEFORMAT_UTF16LE);
    std::vector<unsigned short> Units((size_t)Size / 2 + 1, 0);
    for (size_t i = 0; i < (size_t)Size / 2; i++)
    {
        Units[i] = (unsigned short)((unsigned char)Bytes[i * 2] | ((unsigned char)Bytes[i * 2 + 1] << 8));
    }

    // 入力中でなければ何もしない
    const InputIMEState* State = Input_IME_GetState();
    if (State == nullptr || State->InputString[0] == 0) return 0;

    Input_IME_SetCompositionString(Units.data());
    return 0;
}

int SetIMEInputString(const char* String)
{
    return SetIMEInputStringCommon(String, -1);
}

int SetIMEInputStringWithStrLen(const char* String, size_t StringLength)
{
    return SetIMEInputStringCommon(String, (int)StringLength);
}

