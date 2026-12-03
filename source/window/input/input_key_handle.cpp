// 文字列の入力ハンドル（本家 DxInputString.cpp のキー入力データ）。
// 文字列は、本家の wchar_t（Windows）と同じく UTF-16 の単位で持つ。
// 引数と戻り値の文字列の形式は SetUseCharCodeFormat で、文字の位置もその形式で数える。
// 入力の編集は input_key_handle_edit.cpp。描画は、まだ無い。
#include "input.h"
#include "input_internal.h"
#include "../../graphic/draw_setting/draw_setting.h"    // GetColor
#include "../../system/charcode/charcode.h"
#include "../../system/clock.h"
#include "../../system/system.h"                // TRUE, FALSE
#include "../../system/handle/handle_internal.h"        // ハンドル値の形

#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define KEYINPUT_MAX_NUM            256     // 同時に持てるハンドルの数
#define KEYINPUT_HANDLETYPE         9       // 本家の DX_HANDLETYPE_KEYINPUT
#define KEYINPUT_CURSOR_BRINK_WAIT  500     // カーソル点滅の間隔（ミリ秒）

static InputKeyInputData g_KeyInput[KEYINPUT_MAX_NUM];
static int g_KeyInputID = 0;                // 次のハンドルの照合 ID
static InputKeyInputSetting g_Setting = { {}, {}, 0, 0, 0, 0, 0, -1 };
// IME を使うか。本家は初期化で消さない（InitializeInputCharBuf が引き継ぐ）ので、g_Setting とは別に持つ
static int g_IMEUseFlag = FALSE;
// キー入力ハンドルがあるあいだ IME を使う、内部用の使用状態（本家 IMEUseFlag_System。初期化で消える）
static int g_IMEUseFlagSystem = FALSE;

// IME を使うかの状態を更新する（本家 RefreshIMEFlag）
static void RefreshIMEFlag(void)
{
    Input_IME_Refresh(g_IMEUseFlag || g_IMEUseFlagSystem, FALSE);
}

// ハンドルのデータを得る（無効なら nullptr）
static InputKeyInputData* GetKeyInput(int InputHandle)
{
    if (HandleValue_HasError(InputHandle)) return nullptr;
    if (HandleValue_GetType(InputHandle) != KEYINPUT_HANDLETYPE) return nullptr;

    const int Index = HandleValue_GetIndex(InputHandle);
    if (Index >= KEYINPUT_MAX_NUM) return nullptr;

    InputKeyInputData* Input = &g_KeyInput[Index];
    if (!Input->UseFlag || Input->ID != HandleValue_GetCheckID(InputHandle)) return nullptr;
    return Input;
}

// カーソル点滅の処理を最初に戻す
static void ResetCursorBrinkCount(void)
{
    g_Setting.CBrinkCount = GetNowCount();
    g_Setting.CBrinkDrawFlag = 1;
}

// UTF-16 の単位の長さ
static int UnitLength(const unsigned short* String)
{
    int Length = 0;
    while (String[Length] != 0) Length++;
    return Length;
}

// UTF-16 の単位の列を、UTF-16LE のバイト列にする（末尾に 0 を足す）
static std::vector<char> ToUTF16LEBytes(const unsigned short* String, int Length)
{
    std::vector<char> Bytes((size_t)(Length + 1) * 2, 0);
    for (int i = 0; i < Length; i++)
    {
        Bytes[(size_t)i * 2] = (char)(String[i] & 0xff);
        Bytes[(size_t)i * 2 + 1] = (char)(String[i] >> 8);
    }
    return Bytes;
}

// Position の位置の1文字を、設定中の形式にしたときのバイト数を返す。UnitNum には UTF-16 の単位の数が入る
static int CharBytesAt(const unsigned short* String, int Position, int* UnitNum)
{
    *UnitNum = ((String[Position] & 0xfc00) == 0xd800 && String[Position + 1] != 0) ? 2 : 1;

    const std::vector<char> Src = ToUTF16LEBytes(String + Position, *UnitNum);
    const int Format = GetUseCharCodeFormat();
    char Dest[32] = {};
    const int Size = ConvString(Src.data(), -1, DX_CHARCODEFORMAT_UTF16LE, Dest, sizeof(Dest), Format);

    // 戻り値は末尾の 0 を含むので、その分を引く
    const char Empty[4] = {};
    const int NullSize = ConvString(Empty, -1, DX_CHARCODEFORMAT_UTF16LE, Dest, sizeof(Dest), Format);
    return Size - NullSize;
}

// 設定中の形式の1単位のバイト数
static int FormatUnitSize(void)
{
    switch (GetUseCharCodeFormat())
    {
    case DX_CHARCODEFORMAT_UTF16LE:
    case DX_CHARCODEFORMAT_UTF16BE: return 2;
    case DX_CHARCODEFORMAT_UTF32LE:
    case DX_CHARCODEFORMAT_UTF32BE: return 4;
    default:                        return 1;
    }
}

// UTF-16 の位置を、設定中の形式の位置にする（本家の Conv_wchar_t_Pos_To_char_Pos。負の位置は 0）
static int ToCharPos(const unsigned short* String, int Position)
{
    int Bytes = 0;
    for (int i = 0; i < Position && String[i] != 0; )
    {
        int UnitNum;
        Bytes += CharBytesAt(String, i, &UnitNum);
        i += UnitNum;
    }
    return Bytes / FormatUnitSize();
}

// 設定中の形式の位置を、UTF-16 の位置にする。
// 本家の Conv_char_Pos_To_wchar_t_Pos と同じく、位置はバイト数と比べる
static int FromCharPos(const unsigned short* String, int CharPosition)
{
    int Position = 0;
    for (int Bytes = 0; Bytes < CharPosition && String[Position] != 0; )
    {
        int UnitNum;
        Bytes += CharBytesAt(String, Position, &UnitNum);
        Position += UnitNum;
    }
    return Position;
}

// 文字列を入れる（長すぎる分は、UTF-16 の単位で切り捨てる）
static void SetBuffer(InputKeyInputData* Input, const unsigned short* String, int Length)
{
    if (Length > Input->MaxStrLength) Length = Input->MaxStrLength;

    std::memcpy(Input->Buffer, String, (size_t)Length * sizeof(unsigned short));
    Input->Buffer[Length] = 0;
    Input->StrLength = Length;
    Input->Point = Length;
    Input->SelectStart = -1;
    Input->SelectEnd = -1;
    if (Input->StrLength < Input->DrawStartPos) Input->DrawStartPos = Input->StrLength;

    ResetCursorBrinkCount();
}

// 引数の文字列を UTF-16 にして入れる。SrcLength は、元の形式の単位の数（-1 で 0 まで）
static int SetStringCommon(const char* String, int SrcLength, int InputHandle)
{
    InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr || String == nullptr) return -1;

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
    SetBuffer(Input, Units.data(), UnitLength(Units.data()));
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 数値の変換（本家は独自の処理なので、同じ手順にする）
// ------------------------------------------------------------------------------------------------
static int IsSpaceUnit(unsigned short Code)
{
    return (Code == ' ' || Code == '\n' || Code == '\r' || Code == '\t' || Code == '\v' || Code == '\f') ? 1 : 0;
}

static int IsDigitUnit(unsigned short Code)
{
    return (Code >= '0' && Code <= '9') ? 1 : 0;
}

// 本家の CL_atoi（int の範囲を超える値は、範囲の端にする）
static int ToInt(const unsigned short* String)
{
    while (IsSpaceUnit(*String)) String++;

    const int IsMinus = *String == '-' ? 1 : 0;
    if (*String == '-' || *String == '+') String++;

    long long Total = 0;
    for (; IsDigitUnit(*String); String++)
    {
        Total = Total * 10 + (*String - '0');
        if (Total > (long long)INT_MAX + 1) Total = (long long)INT_MAX + 1;
    }
    if (IsMinus) return (int)(-Total);
    return Total > INT_MAX ? INT_MAX : (int)Total;
}

// 本家の CL_atof
static double ToDouble(const unsigned short* String)
{
    while (IsSpaceUnit(*String)) String++;

    int IsMinus = 0;
    if (*String == '-' || *String == '+')
    {
        IsMinus = *String == '-' ? 1 : 0;
        String++;
    }

    std::string IntStr, FloatStr, IndexStr;
    int HasDot = 0, HasIndex = 0, IsIndexMinus = 0;
    for (; *String != 0; String++)
    {
        const unsigned short Code = *String;
        if (Code == '.')
        {
            if (HasDot) return 0.0;
            HasDot = 1;
        }
        else if (Code == 'e' || Code == 'E')
        {
            if (HasIndex) return 0.0;
            HasIndex = 1;
        }
        else if (Code == '-' || Code == '+')
        {
            if (!HasIndex || !IndexStr.empty()) return 0.0;
            if (Code == '-') IsIndexMinus = 1;
        }
        else if (IsDigitUnit(Code))
        {
            std::string& Target = HasIndex ? IndexStr : (HasDot ? FloatStr : IntStr);
            if (Target.size() >= 255) return 0.0;
            Target.push_back((char)Code);
        }
        else break;
    }
    if (IntStr.empty() && FloatStr.empty()) return 0.0;

    double IntNum = 0.0;
    double Scale = 1.0;
    for (size_t i = IntStr.size(); i > 0; i--, Scale *= 10.0)
    {
        if (IntStr[i - 1] != '0') IntNum += (IntStr[i - 1] - '0') * Scale;
    }
    double FloatNum = 0.0;
    Scale = 0.1;
    for (size_t i = 0; i < FloatStr.size(); i++, Scale /= 10.0)
    {
        if (FloatStr[i] != '0') FloatNum += (FloatStr[i] - '0') * Scale;
    }
    if (IsMinus)
    {
        IntNum = -IntNum;
        FloatNum = -FloatNum;
    }

    // 指数は、結果が変わらない大きさで打ち切る（本家は打ち切らない）
    int Index = 0;
    for (char Digit : IndexStr)
    {
        Index = Index * 10 + (Digit - '0');
        if (Index > 10000) Index = 10000;
    }
    double IndexNum = 1.0;
    for (int i = 0; i < Index; i++)
    {
        if (IsIndexMinus) IndexNum /= 10.0;
        else IndexNum *= 10.0;
    }
    return (IntNum + FloatNum) * IndexNum;
}

// 本家の "%f"（小数点以下 6 桁。次の桁が 5 を超えたときだけ繰り上げる）
static std::string FormatFloat(double Number)
{
    if (std::isnan(Number)) return "1.#QNAN0";

    const std::string Sign = Number < 0.0 ? "-" : "";
    if (std::isinf(Number)) return Sign + "1.#INF00";
    if (Number < 0.0) Number = -Number;

    const int Precision = 6;
    for (int Loop = 0; ; Loop++)
    {
        std::string IntStr;
        if (Number < 1.0)
        {
            IntStr = "0";
        }
        else
        {
            double Temp = Number - std::fmod(Number, 1.0);
            do
            {
                const int Digit = (int)std::fmod(Temp, 10.0);
                IntStr.insert(IntStr.begin(), (char)('0' + Digit));
                Temp -= Digit;
                Temp /= 10.0;
            } while (Temp >= 1.0);
        }

        double Temp = std::fmod(Number, 1.0);
        double LastOne = 1.0;
        std::string FloatStr;
        for (int i = 0; i < Precision; i++)
        {
            LastOne /= 10.0;
            Temp *= 10.0;
            const int Digit = (int)std::fmod(Temp, 10.0);
            Temp -= Digit;
            FloatStr.push_back((char)('0' + Digit));
        }

        if (Loop == 0 && std::fmod(Temp * 10.0, 10.0) > 5.0)
        {
            Number += LastOne;
            continue;
        }
        return Sign + IntStr + "." + FloatStr;
    }
}

// ------------------------------------------------------------------------------------------------
// 内部用
// ------------------------------------------------------------------------------------------------
static void FreeKeyInput(InputKeyInputData* Input)
{
    std::free(Input->Buffer);
    std::memset(Input, 0, sizeof(*Input));
}

void InputKeyInput_Reset(void)
{
    for (InputKeyInputData& Input : g_KeyInput) FreeKeyInput(&Input);
    g_KeyInputID = 0;

    std::memset(&g_Setting, 0, sizeof(g_Setting));
    g_IMEUseFlagSystem = FALSE;
    g_Setting.ActiveInputHandle = -1;
    g_Setting.CBrinkWait = KEYINPUT_CURSOR_BRINK_WAIT;
    g_Setting.CBrinkDrawFlag = 1;
    for (int i = 0; i < DX_KEYINPSTRCOLOR_NUM; i++) ResetKeyInputStringColor2(i);
}

const InputKeyInputSetting* InputKeyInput_GetSetting(void)
{
    return &g_Setting;
}

InputKeyInputData* InputKeyInput_GetData(int InputHandle)
{
    return GetKeyInput(InputHandle);
}

void InputKeyInput_ResetCursorBrinkCount(void)
{
    ResetCursorBrinkCount();
}

void InputKeyInput_ClearActive(void)
{
    g_Setting.ActiveInputHandle = -1;
}

// ------------------------------------------------------------------------------------------------
// ハンドルの作成と削除
// ------------------------------------------------------------------------------------------------
int InitKeyInput(void)
{
    for (int i = 0; i < KEYINPUT_MAX_NUM; i++)
    {
        if (g_KeyInput[i].UseFlag) DeleteKeyInput(HandleValue_Make(KEYINPUT_HANDLETYPE, i, g_KeyInput[i].ID));
    }
    g_Setting.ActiveInputHandle = -1;
    return 0;
}

int MakeKeyInput(size_t MaxStrLength, int CancelValidFlag, int SingleCharOnlyFlag, int NumCharOnlyFlag,
                 int DoubleCharOnlyFlag, int EnableNewLineFlag)
{
    if (MaxStrLength == 0 || MaxStrLength >= (size_t)INT_MAX) return -1;

    int Index = 0;
    while (Index < KEYINPUT_MAX_NUM && g_KeyInput[Index].UseFlag) Index++;
    if (Index == KEYINPUT_MAX_NUM) return -1;

    unsigned short* Buffer = (unsigned short*)std::calloc(MaxStrLength + 2, sizeof(unsigned short));    // +1 は、削除の処理が読む分
    if (Buffer == nullptr) return -1;

    InputKeyInputData* Input = &g_KeyInput[Index];
    std::memset(Input, 0, sizeof(*Input));
    Input->Buffer             = Buffer;
    Input->MaxStrLength       = (int)MaxStrLength;
    Input->CancelValidFlag    = CancelValidFlag;
    Input->SingleCharOnlyFlag = SingleCharOnlyFlag;
    Input->NumCharOnlyFlag    = NumCharOnlyFlag;
    Input->DoubleCharOnlyFlag = DoubleCharOnlyFlag;
    Input->EnableNewLineFlag  = EnableNewLineFlag;
    Input->UseFlag            = 1;
    Input->ID                 = g_KeyInputID;
    Input->SelectStart        = -1;
    Input->SelectEnd          = -1;

    g_KeyInputID++;
    if (g_KeyInputID >= (HANDLEVALUE_CHECK_MASK >> HANDLEVALUE_CHECK_ADDRESS)) g_KeyInputID = 0;

    // 半角文字のみではない場合は IME を有効にする
    g_IMEUseFlagSystem = SingleCharOnlyFlag ? FALSE : TRUE;
    RefreshIMEFlag();

    ClearInputCharBuf();
    return HandleValue_Make(KEYINPUT_HANDLETYPE, Index, Input->ID);
}

int DeleteKeyInput(int InputHandle)
{
    InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    FreeKeyInput(Input);
    if (g_Setting.ActiveInputHandle == InputHandle) g_Setting.ActiveInputHandle = -1;

    // すべてのキー入力が無効になっていれば IME は無効にする
    bool AllUnused = true;
    for (const InputKeyInputData& Data : g_KeyInput)
    {
        if (Data.UseFlag) { AllUnused = false; break; }
    }
    if (AllUnused)
    {
        g_IMEUseFlagSystem = FALSE;
        RefreshIMEFlag();
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 入力の状態
// ------------------------------------------------------------------------------------------------
int SetActiveKeyInput(int InputHandle)
{
    // 本家は 0 を渡すと落ちるので、無効なハンドルとして扱う
    InputKeyInputData* Input = nullptr;
    if (InputHandle >= 0)
    {
        Input = GetKeyInput(InputHandle);
        if (Input == nullptr) return -1;
    }

    ResetCursorBrinkCount();

    if (InputHandle == g_Setting.ActiveInputHandle && Input != nullptr && !Input->EndFlag) return 0;

    // 今までアクティブだったハンドルの選択を解除する
    if (g_Setting.ActiveInputHandle != -1)
    {
        InputKeyInputData* Active = GetKeyInput(g_Setting.ActiveInputHandle);
        if (Active == nullptr) return -1;
        Active->SelectStart = -1;
        Active->SelectEnd = -1;
    }

    if (Input == nullptr)
    {
        g_Setting.ActiveInputHandle = -1;

        // IME を無効にする
        g_IMEUseFlagSystem = FALSE;
        RefreshIMEFlag();
    }
    else
    {
        ClearInputCharBuf();
        g_Setting.ActiveInputHandle = InputHandle;
        Input->EndFlag = 0;
        Input->CancellFlag = 0;

        // 半角文字限定ではない場合は IME を有効にする
        g_IMEUseFlagSystem = Input->SingleCharOnlyFlag ? FALSE : TRUE;
        RefreshIMEFlag();
    }
    return 0;
}

int GetActiveKeyInput(void)
{
    return g_Setting.ActiveInputHandle;
}

int CheckKeyInput(int InputHandle)
{
    const InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    return Input->CancellFlag ? 2 : (Input->EndFlag ? 1 : 0);
}

int ReStartKeyInput(int InputHandle)
{
    InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    Input->EndFlag = 0;
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 文字列と数値
// ------------------------------------------------------------------------------------------------
int SetKeyInputString(const char* String, int InputHandle)
{
    return SetStringCommon(String, -1, InputHandle);
}

int SetKeyInputStringWithStrLen(const char* String, size_t StringLength, int InputHandle)
{
    if (StringLength > (size_t)INT_MAX) return -1;
    return SetStringCommon(String, (int)StringLength, InputHandle);
}

int GetKeyInputString(char* StrBuffer, int InputHandle)
{
    const InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr || StrBuffer == nullptr) return -1;

    const std::vector<char> Src = ToUTF16LEBytes(Input->Buffer, UnitLength(Input->Buffer));
    ConvString(Src.data(), -1, DX_CHARCODEFORMAT_UTF16LE, StrBuffer, BUFFERBYTES_CANCEL, GetUseCharCodeFormat());
    return 0;
}

int SetKeyInputNumber(int Number, int InputHandle)
{
    InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    const std::string Text = std::to_string(Number);
    const std::vector<unsigned short> Units(Text.begin(), Text.end());
    SetBuffer(Input, Units.data(), (int)Units.size());
    return 0;
}

int GetKeyInputNumber(int InputHandle)
{
    const InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    for (const unsigned short* P = Input->Buffer; *P != 0; P++)
    {
        if (*P == '.')
        {
            // 範囲外は、本家の _FTOL（x86 の変換）と同じく INT_MIN にする
            const float Value = (float)ToDouble(Input->Buffer);
            if (!(Value > -2147483904.0f && Value < 2147483648.0f)) return INT_MIN;
            return (int)Value;
        }
    }
    return ToInt(Input->Buffer);
}

int SetKeyInputNumberToFloat(float Number, int InputHandle)
{
    InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    const std::string Text = FormatFloat((double)Number);
    const std::vector<unsigned short> Units(Text.begin(), Text.end());
    SetBuffer(Input, Units.data(), (int)Units.size());
    return 0;
}

float GetKeyInputNumberToFloat(int InputHandle)
{
    const InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    for (const unsigned short* P = Input->Buffer; *P != 0; P++)
    {
        if (*P == '.') return (float)ToDouble(Input->Buffer);
    }
    return (float)ToInt(Input->Buffer);
}

// ------------------------------------------------------------------------------------------------
// 位置（引数と戻り値は、設定中の形式の位置）
// ------------------------------------------------------------------------------------------------
// 位置を 0 から文字列の終わりまでに収める
static int ClampCharPos(const InputKeyInputData* Input, int CharPosition)
{
    const int Length = ToCharPos(Input->Buffer, Input->StrLength);
    if (CharPosition < 0) CharPosition = 0;
    if (CharPosition > Length) CharPosition = Length;
    return CharPosition;
}

int SetKeyInputSelectArea(int SelectStart, int SelectEnd, int InputHandle)
{
    InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    if (SelectStart == -1 && SelectEnd == -1)
    {
        Input->SelectStart = -1;
        Input->SelectEnd = -1;
    }
    else
    {
        Input->SelectStart = FromCharPos(Input->Buffer, ClampCharPos(Input, SelectStart));
        Input->SelectEnd = FromCharPos(Input->Buffer, ClampCharPos(Input, SelectEnd));
    }
    return 0;
}

int GetKeyInputSelectArea(int* SelectStart, int* SelectEnd, int InputHandle)
{
    const InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    // 本家と同じく、選択していないとき（-1）は 0 になる
    if (SelectStart != nullptr) *SelectStart = ToCharPos(Input->Buffer, Input->SelectStart);
    if (SelectEnd != nullptr) *SelectEnd = ToCharPos(Input->Buffer, Input->SelectEnd);
    return 0;
}

int SetKeyInputDrawStartPos(int DrawStartPos, int InputHandle)
{
    InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    DrawStartPos = ClampCharPos(Input, DrawStartPos);
    Input->DrawStartPos = FromCharPos(Input->Buffer, DrawStartPos);
    return DrawStartPos;
}

int GetKeyInputDrawStartPos(int InputHandle)
{
    const InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    return ToCharPos(Input->Buffer, Input->DrawStartPos);
}

int SetKeyInputCursorPosition(int Position, int InputHandle)
{
    InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    Input->Point = FromCharPos(Input->Buffer, ClampCharPos(Input, Position));
    return 0;
}

int GetKeyInputCursorPosition(int InputHandle)
{
    const InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    return ToCharPos(Input->Buffer, Input->Point);
}

// ------------------------------------------------------------------------------------------------
// 設定（描画の関数ができるまでは、覚えるだけ）
// ------------------------------------------------------------------------------------------------
int SetKeyInputDrawArea(int x1, int y1, int x2, int y2, int InputHandle)
{
    InputKeyInputData* Input = GetKeyInput(InputHandle);
    if (Input == nullptr) return -1;

    Input->DrawAreaValidFlag = 1;
    Input->DrawAreaX1 = x1;
    Input->DrawAreaY1 = y1;
    Input->DrawAreaX2 = x2;
    Input->DrawAreaY2 = y2;
    return 0;
}

int SetKeyInputCursorBrinkTime(int Time)
{
    g_Setting.CBrinkWait = Time;
    ResetCursorBrinkCount();
    return 0;
}

int SetKeyInputCursorBrinkFlag(int Flag)
{
    g_Setting.CBrinkFlag = Flag;
    ResetCursorBrinkCount();
    return 0;
}

int SetKeyInputStringEndCharaMode(int EndCharaMode)
{
    g_Setting.EndCharaMode = EndCharaMode;
    return 0;
}

int SetKeyInputStringColor2(int TargetColor, unsigned int Color)
{
    if (TargetColor < 0 || TargetColor >= DX_KEYINPSTRCOLOR_NUM) return -1;

    g_Setting.Color[TargetColor] = Color;
    g_Setting.ColorEnable[TargetColor] = 1;
    return 0;
}

// まとめて色を設定する（本家 NS_SetKeyInputStringColor）。下位 32 ビットを使う
static void SetColorValue(int Target, unsigned long long Color)
{
    g_Setting.Color[Target] = (unsigned int)Color;
    g_Setting.ColorEnable[Target] = TRUE;
}

int SetKeyInputStringColor(unsigned long long NmlStr, unsigned long long NmlCur, unsigned long long IMEStrBack, unsigned long long IMECur,
                           unsigned long long IMELine, unsigned long long IMESelectStr, unsigned long long IMEModeStr, unsigned long long NmlStrE,
                           unsigned long long IMESelectStrE, unsigned long long IMEModeStrE, unsigned long long IMESelectWinE,
                           unsigned long long IMESelectWinF, unsigned long long SelectStrBackColor, unsigned long long SelectStrColor,
                           unsigned long long SelectStrEdgeColor, unsigned long long IMEStr, unsigned long long IMEStrE)
{
    const unsigned long long NoChange = (unsigned long long)-1;

    if (NmlStr != NoChange)
    {
        SetColorValue(DX_KEYINPSTRCOLOR_NORMAL_STR, NmlStr);
        SetColorValue(DX_KEYINPSTRCOLOR_IME_CONV_WIN_STR, NmlStr);
    }
    if (NmlCur != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_NORMAL_CURSOR, NmlCur);
    if (IMEStrBack != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_IME_STR_BACK, IMEStrBack);
    if (IMECur != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_IME_CURSOR, IMECur);
    if (IMELine != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_IME_LINE, IMELine);
    if (IMESelectStr != NoChange)
    {
        // 本家は、選択対象の「背景」と変換候補ウインドウの選択文字列に入れる
        SetColorValue(DX_KEYINPSTRCOLOR_IME_SELECT_STR_BACK, IMESelectStr);
        SetColorValue(DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR, IMESelectStr);
    }
    if (IMEModeStr != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_IME_MODE_STR, IMEModeStr);
    if (NmlStrE != NoChange)
    {
        SetColorValue(DX_KEYINPSTRCOLOR_NORMAL_STR_EDGE, NmlStrE);
        SetColorValue(DX_KEYINPSTRCOLOR_IME_CONV_WIN_STR_EDGE, NmlStrE);
    }
    if (IMESelectStrE != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR_EDGE, IMESelectStrE);
    if (IMEModeStrE != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_IME_MODE_STR_EDGE, IMEModeStrE);

    if (IMESelectWinE != NoChange)
    {
        SetColorValue(DX_KEYINPSTRCOLOR_IME_CONV_WIN_EDGE, IMESelectWinE);
    }
    else if (IMEStrBack != NoChange)
    {
        g_Setting.Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_EDGE] = g_Setting.Color[DX_KEYINPSTRCOLOR_IME_STR_BACK];
    }

    // 次の 4 つは、指定が無いと既定の色になる
    if (IMESelectWinF != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_IME_CONV_WIN_BACK, IMESelectWinF);
    else g_Setting.Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_BACK] = GetColor(0, 0, 0);

    if (SelectStrBackColor != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_SELECT_STR_BACK, SelectStrBackColor);
    else g_Setting.Color[DX_KEYINPSTRCOLOR_SELECT_STR_BACK] = GetColor(255, 255, 255);

    if (SelectStrColor != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_SELECT_STR, SelectStrColor);
    else g_Setting.Color[DX_KEYINPSTRCOLOR_SELECT_STR] = GetColor(0, 0, 0);

    if (SelectStrEdgeColor != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_SELECT_STR_EDGE, SelectStrEdgeColor);
    else g_Setting.Color[DX_KEYINPSTRCOLOR_SELECT_STR_EDGE] = GetColor(128, 128, 128);

    if (IMEStr != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_IME_STR, IMEStr);
    if (IMEStrE != NoChange) SetColorValue(DX_KEYINPSTRCOLOR_IME_STR_EDGE, IMEStrE);   // 縁を使うようにもなる
    return 0;
}

int ResetKeyInputStringColor2(int TargetColor)
{
    // 本家の既定の色（DX_KEYINPSTRCOLOR_* の順。赤、緑、青）
    static const unsigned char Table[DX_KEYINPSTRCOLOR_NUM][3] =
    {
        { 255, 255, 255 }, {   0,   0,   0 }, { 255, 255, 255 },    // 入力文字列、縁、カーソル
        {   0,   0,   0 }, { 128, 128, 128 }, { 255, 255, 255 },    // 選択部分
        {   0,   0,   0 }, {   0,   0,   0 }, { 255, 255,   0 },    // IME の文字列、縁、周り
        {   0, 255, 255 }, { 255, 255, 255 },                       // IME のカーソル、下線
        {   0,   0,   0 }, {   0,   0,   0 }, { 255,   0,   0 },    // IME の選択対象
        { 255, 255, 255 }, {   0,   0,   0 },                       // 変換候補ウインドウの文字列
        { 255,   0,   0 }, {   0,   0,   0 }, {   0,   0,   0 },    // 同、選択している文字列
        { 255, 255,   0 }, {   0,   0,   0 },                       // 同、縁と下地
        { 255, 255,  20 }, {   0,   0,   0 },                       // 入力モードの文字列
    };
    if (TargetColor < 0 || TargetColor >= DX_KEYINPSTRCOLOR_NUM) return -1;

    g_Setting.Color[TargetColor] = GetColor(Table[TargetColor][0], Table[TargetColor][1], Table[TargetColor][2]);

    // 次の3つは、設定するまで使わない
    g_Setting.ColorEnable[TargetColor] =
        (TargetColor == DX_KEYINPSTRCOLOR_IME_STR_EDGE ||
         TargetColor == DX_KEYINPSTRCOLOR_IME_SELECT_STR_EDGE ||
         TargetColor == DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR_BACK) ? 0 : 1;
    return 0;
}

// IME を使うかどうかを設定する
int SetUseIMEFlag(int UseFlag)
{
    g_IMEUseFlag = UseFlag;
    RefreshIMEFlag();
    return 0;
}

int GetUseIMEFlag(void)
{
    return g_IMEUseFlag;
}

int SetInputStringMaxLengthIMESync(int Flag)
{
    g_Setting.IMEInputStringMaxLengthIMESync = Flag;
    return 0;
}

int SetIMEInputStringMaxLength(int Length)
{
    g_Setting.IMEInputMaxLength = Length;
    return 0;
}

