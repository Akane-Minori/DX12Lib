// 入力ハンドルの編集（本家 DxInputString.cpp の ProcessActKeyInput）。
// 式と順序は本家通り。位置と長さは UTF-16 の単位。IME の処理は、まだ無い。
#include "input.h"
#include "input_internal.h"
#include "../../system/charcode/charcode.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <cstring>
#include <string>
#include <vector>

// position の文字の単位の数。対になっていないサロゲートは 1（本家は 2 にするので、範囲外を読むことがある）
static int CharUnitsAt(const InputKeyInputData* Input, int Position)
{
    if ((Input->Buffer[Position] & 0xfc00) == 0xd800 && Position + 1 < Input->StrLength) return 2;
    return 1;
}

// position の前の文字の単位の数（本家の CheckWCharType が 2 を返すときが 2）
static int CharUnitsBefore(const InputKeyInputData* Input, int Position)
{
    if (Position <= 1) return 1;

    for (int i = 0; i < Input->StrLength; )
    {
        const int Units = CharUnitsAt(Input, i);
        if (Units == 2 && i + 1 == Position - 1) return 2;
        i += Units;
    }
    return 1;
}

static int IsShiftDown(void)
{
    return CheckHitKey(KEY_INPUT_LSHIFT) || CheckHitKey(KEY_INPUT_RSHIFT);
}

static int IsControlDown(void)
{
    return CheckHitKey(KEY_INPUT_LCONTROL) || CheckHitKey(KEY_INPUT_RCONTROL);
}

static void ClearSelect(InputKeyInputData* Input)
{
    Input->SelectStart = -1;
    Input->SelectEnd = -1;
}

// カーソルを動かした後の選択範囲（Shift があれば NewPos まで広げ、なければ解除）
static void UpdateSelect(InputKeyInputData* Input, int OldPos, int NewPos)
{
    if (!IsShiftDown())
    {
        ClearSelect(Input);
        return;
    }
    if (Input->SelectStart == -1) Input->SelectStart = OldPos;
    Input->SelectEnd = NewPos;
}

static void DeleteSelectArea(InputKeyInputData* Input)
{
    if (Input->SelectStart == -1) return;

    const int Min = Input->SelectStart > Input->SelectEnd ? Input->SelectEnd : Input->SelectStart;
    const int Max = Input->SelectStart > Input->SelectEnd ? Input->SelectStart : Input->SelectEnd;

    Input->Point = Min;
    if (Max != Input->StrLength)
    {
        std::memmove(&Input->Buffer[Min], &Input->Buffer[Max], (size_t)(Input->StrLength - Max) * sizeof(unsigned short));
    }
    Input->StrLength -= Max - Min;
    Input->Buffer[Input->StrLength] = 0;
    ClearSelect(Input);
    if (Input->StrLength < Input->DrawStartPos) Input->DrawStartPos = Input->StrLength;
}

// ------------------------------------------------------------------------------------------------
// クリップボード（GLFW は UTF-8）
// ------------------------------------------------------------------------------------------------
static void CopySelectArea(const InputKeyInputData* Input)
{
    const int Min = Input->SelectStart > Input->SelectEnd ? Input->SelectEnd : Input->SelectStart;
    const int Max = Input->SelectStart > Input->SelectEnd ? Input->SelectStart : Input->SelectEnd;

    std::vector<char> Source;
    for (int i = Min; i < Max; i++)
    {
        Source.push_back((char)(Input->Buffer[i] & 0xff));
        Source.push_back((char)(Input->Buffer[i] >> 8));
    }
    Source.push_back(0);
    Source.push_back(0);

    std::vector<char> Dest((size_t)(Max - Min) * 4 + 4, 0);
    ConvString(Source.data(), -1, DX_CHARCODEFORMAT_UTF16LE, Dest.data(), Dest.size(), DX_CHARCODEFORMAT_UTF8);
    glfwSetClipboardString(nullptr, Dest.data());
}

// クリップボードの文字を、文字バッファの後ろに足す
static void PasteClipboard(const InputKeyInputData* Input)
{
    const char* Text = glfwGetClipboardString(nullptr);
    if (Text == nullptr) return;

    std::vector<char> Bytes(std::strlen(Text) * 4 + 4, 0);
    ConvString(Text, -1, DX_CHARCODEFORMAT_UTF8, Bytes.data(), Bytes.size(), DX_CHARCODEFORMAT_UTF16LE);

    for (size_t i = 0; i + 1 < Bytes.size(); i += 2)
    {
        const unsigned short Code =
            (unsigned short)((unsigned char)Bytes[i] | ((unsigned char)Bytes[i + 1] << 8));
        if (Code == 0) break;

        // サロゲートペアは、そのまま2つとも足す
        const int IsPair = (Code & 0xfc00) == 0xd800;
        if (IsPair || Input->EnableNewLineFlag || (Code != '\r' && Code != '\n'))
        {
            InputString_StockUTF16(Code);
        }
    }
}

// ------------------------------------------------------------------------------------------------
// 上下の移動
// ------------------------------------------------------------------------------------------------
static void MoveUp(InputKeyInputData* Input)
{
    if (Input->Point <= 0) return;

    const unsigned short* Buffer = Input->Buffer;
    const int OldPos = Input->Point;

    if (Buffer[Input->Point - 1] == '\n')
    {
        if (Input->Point == 1)
        {
            Input->Point = 0;
        }
        else if (Buffer[Input->Point - 2] == '\n')
        {
            Input->Point--;
        }
        else
        {
            Input->Point--;
            do
            {
                Input->Point -= CharUnitsBefore(Input, Input->Point);
            } while (Input->Point >= 0 && Buffer[Input->Point] != '\n');
            Input->Point++;
        }
        if (Input->DrawStartPos > Input->Point) Input->DrawStartPos = Input->Point;
    }
    else
    {
        // 今の行の、何文字目かを数える
        int CharPos = 0;
        int MoveLength = 0;
        do
        {
            MoveLength += CharUnitsBefore(Input, Input->Point - MoveLength);
            CharPos++;
        } while (Input->Point - MoveLength >= 0 && Buffer[Input->Point - MoveLength] != '\n');

        // 一番上の行
        if (Input->Point - MoveLength < 0)
        {
            if (!IsShiftDown()) ClearSelect(Input);
            return;
        }

        // 1つ上の行の先頭へ
        Input->Point -= MoveLength;
        do
        {
            Input->Point -= CharUnitsBefore(Input, Input->Point);
        } while (Input->Point > 0 && Buffer[Input->Point] != '\n');
        if (Input->Point != 0) Input->Point++;

        if (Input->DrawStartPos > Input->Point) Input->DrawStartPos = Input->Point;

        CharPos--;
        for (int i = 0; i < CharPos && Buffer[Input->Point] != '\n'; i++)
        {
            Input->Point += CharUnitsAt(Input, Input->Point);
        }
    }

    UpdateSelect(Input, OldPos, Input->Point);
}

static void MoveDown(InputKeyInputData* Input)
{
    if (Input->Point >= Input->StrLength) return;

    const unsigned short* Buffer = Input->Buffer;
    const int OldPos = Input->Point;

    int CharPos = 0;
    int MoveLength = 0;
    do
    {
        MoveLength += CharUnitsBefore(Input, Input->Point - MoveLength);
        CharPos++;
    } while (Input->Point - MoveLength > 0 && Buffer[Input->Point - MoveLength] != '\n');

    if (Input->Point - MoveLength == 0) CharPos++;

    MoveLength = 0;
    while (Input->Point + MoveLength < Input->StrLength && Buffer[Input->Point + MoveLength] != '\n')
    {
        MoveLength += CharUnitsAt(Input, Input->Point + MoveLength);
    }

    // 下の行がない
    if (Input->Point + MoveLength == Input->StrLength)
    {
        if (!IsShiftDown()) ClearSelect(Input);
        return;
    }

    // 1つ下の行の、同じ文字数の位置へ
    Input->Point += MoveLength;
    Input->Point++;
    CharPos--;
    for (int i = 0; i < CharPos && Input->Point < Input->StrLength && Buffer[Input->Point] != '\n'; i++)
    {
        Input->Point += CharUnitsAt(Input, Input->Point);
    }

    UpdateSelect(Input, OldPos, Input->Point);
}

// ------------------------------------------------------------------------------------------------
// 削除
// ------------------------------------------------------------------------------------------------
// カーソルの位置の DelNum 単位を消す。移動する数は本家の式で、終端の1つ先まで読むことがある
// （MakeKeyInput が、その分を多く確保している）
static void RemoveAtPoint(InputKeyInputData* Input, int DelNum)
{
    std::memmove(&Input->Buffer[Input->Point], &Input->Buffer[Input->Point + DelNum],
                 (size_t)(Input->StrLength - Input->Point) * sizeof(unsigned short));
    Input->StrLength -= DelNum;
}

// 描画開始位置を、行の先頭まで戻す
static void MoveDrawStartToLineHead(InputKeyInputData* Input)
{
    while (Input->DrawStartPos > 0)
    {
        const int Units = CharUnitsBefore(Input, Input->DrawStartPos);
        if (Units == 1 && Input->Buffer[Input->DrawStartPos - Units] == '\n') break;
        Input->DrawStartPos -= Units;
    }
}

static void BackSpace(InputKeyInputData* Input)
{
    if (Input->SelectStart != -1)
    {
        DeleteSelectArea(Input);
        return;
    }
    if (Input->Point <= 0) return;

    const int DelNum = CharUnitsBefore(Input, Input->Point);
    const int DelNewLine = Input->Buffer[Input->Point - DelNum] == '\n';

    Input->Point -= DelNum;
    RemoveAtPoint(Input, DelNum);

    if (DelNewLine && Input->Point <= Input->DrawStartPos) MoveDrawStartToLineHead(Input);
}

// ------------------------------------------------------------------------------------------------
// 文字の追加
// ------------------------------------------------------------------------------------------------
// SetUseCharCodeFormat の形式にしたときの、コード単位の数
static int CharCodeLength(const unsigned short* Char, int UnitNum)
{
    char Source[6] = {};
    for (int i = 0; i < UnitNum; i++)
    {
        Source[i * 2] = (char)(Char[i] & 0xff);
        Source[i * 2 + 1] = (char)(Char[i] >> 8);
    }

    const int Format = GetUseCharCodeFormat();
    int UnitSize = 1;
    if (Format == DX_CHARCODEFORMAT_UTF16LE || Format == DX_CHARCODEFORMAT_UTF16BE) UnitSize = 2;
    if (Format == DX_CHARCODEFORMAT_UTF32LE || Format == DX_CHARCODEFORMAT_UTF32BE) UnitSize = 4;

    char Dest[32] = {};
    const int Bytes = ConvString(Source, -1, DX_CHARCODEFORMAT_UTF16LE, Dest, sizeof(Dest), Format);
    return Bytes / UnitSize - 1;
}

static void AddChar(InputKeyInputData* Input, const unsigned short* Char, int CharLen)
{
    DeleteSelectArea(Input);

    if (Input->NumCharOnlyFlag && (Char[0] < '0' || Char[0] > '9'))
    {
        // '-' は先頭だけ、'.' は1つだけ
        if (Char[0] != '-' || Input->Point != 0)
        {
            if (Char[0] != '.') return;
            for (int i = 0; i < Input->StrLength; i++)
            {
                if (Input->Buffer[i] == '.') return;
            }
        }
    }

    const int CodeLength = CharCodeLength(Char, CharLen);
    if (Input->SingleCharOnlyFlag && CodeLength != 1) return;
    if (Input->DoubleCharOnlyFlag && CodeLength == 1) return;

    // 本家は、最大長より長い1文字で無限ループになるので、捨てる
    if (CharLen > Input->MaxStrLength) return;

    if (InputKeyInput_GetSetting()->EndCharaMode == DX_KEYINPSTR_ENDCHARAMODE_NOTCHANGE &&
        Input->StrLength + CharLen > Input->MaxStrLength &&
        Input->Point + CharLen > Input->StrLength) return;

    // 空きがなければ、最後の文字を削る
    while (Input->StrLength + CharLen > Input->MaxStrLength || Input->Point + CharLen > Input->MaxStrLength)
    {
        int Position = 0;
        int Units = 0;
        while (Position < Input->StrLength)
        {
            Units = CharUnitsAt(Input, Position);
            Position += Units;
        }
        Input->Buffer[Position - Units] = 0;
        Input->StrLength -= Units;
        if (Input->Point == Position) Input->Point -= Units;
    }

    std::memmove(&Input->Buffer[Input->Point + CharLen], &Input->Buffer[Input->Point],
                 (size_t)(Input->StrLength - Input->Point + 1) * sizeof(unsigned short));
    std::memcpy(&Input->Buffer[Input->Point], Char, (size_t)CharLen * sizeof(unsigned short));
    Input->Point += CharLen;
    Input->StrLength += CharLen;
}

// ------------------------------------------------------------------------------------------------
// アクティブなハンドルの入力処理
// ------------------------------------------------------------------------------------------------
int ProcessActKeyInput(void)
{
    const int Handle = InputKeyInput_GetSetting()->ActiveInputHandle;
    if (Handle == -1) return 0;

    InputKeyInputData* Input = InputKeyInput_GetData(Handle);
    if (Input == nullptr) return -1;

    while (!Input->EndFlag)
    {
        unsigned short Char[2] = { 0, 0 };
        int CharLen = InputString_GetOneCharUTF16(Char);
        if (CharLen == 0) break;

        InputKeyInput_ResetCursorBrinkCount();

        switch (Char[0])
        {
        case CTRL_CODE_TAB:
            break;

        case CTRL_CODE_HOME:
            if (IsControlDown())
            {
                if (IsShiftDown())
                {
                    if (Input->SelectStart == -1) Input->SelectStart = Input->Point;
                    Input->SelectEnd = 0;
                }
                else
                {
                    ClearSelect(Input);
                }
                Input->Point = 0;
            }
            else if (Input->Point > 0)
            {
                const int OldPos = Input->Point;
                do
                {
                    Input->Point -= CharUnitsBefore(Input, Input->Point);
                } while (Input->Point > 0 && Input->Buffer[Input->Point] != '\n');
                if (Input->Buffer[Input->Point] == '\n') Input->Point++;
                UpdateSelect(Input, OldPos, Input->Point);
            }
            break;

        case CTRL_CODE_END:
            if (IsControlDown())
            {
                UpdateSelect(Input, Input->Point, Input->StrLength);
                Input->Point = Input->StrLength;
            }
            else
            {
                const int OldPos = Input->Point;
                while (Input->Point < Input->StrLength && Input->Buffer[Input->Point] != '\n')
                {
                    Input->Point += CharUnitsAt(Input, Input->Point);
                }
                UpdateSelect(Input, OldPos, Input->Point);
            }
            break;

        case CTRL_CODE_CUT:
            if (Input->SelectStart != -1)
            {
                CopySelectArea(Input);
                DeleteSelectArea(Input);
            }
            break;

        case CTRL_CODE_COPY:
            if (Input->SelectStart != -1) CopySelectArea(Input);
            break;

        case CTRL_CODE_PASTE:
            PasteClipboard(Input);
            break;

        case CTRL_CODE_CR:
            if (Input->EnableNewLineFlag)
            {
                Char[0] = '\n';
                AddChar(Input, Char, CharLen);
            }
            else
            {
                Input->EndFlag = 1;
                InputKeyInput_ClearActive();
            }
            break;

        case CTRL_CODE_ESC:
            if (Input->CancelValidFlag)
            {
                Input->CancellFlag = 1;
                Input->EndFlag = 1;
                InputKeyInput_ClearActive();
            }
            break;

        case CTRL_CODE_DEL:
            if (Input->SelectStart == -1)
            {
                if (Input->Point != Input->StrLength) RemoveAtPoint(Input, CharUnitsAt(Input, Input->Point));
            }
            else
            {
                // Shift+Delete は切り取り
                if (IsShiftDown()) CopySelectArea(Input);
                DeleteSelectArea(Input);
            }
            break;

        case CTRL_CODE_BS:
            BackSpace(Input);
            break;

        case CTRL_CODE_LEFT:
            if (Input->Point > 0)
            {
                const int Units = CharUnitsBefore(Input, Input->Point);
                const int MoveNewLine = Input->Buffer[Input->Point - Units] == '\n';
                UpdateSelect(Input, Input->Point, Input->Point - Units);
                Input->Point -= Units;
                if (MoveNewLine && Input->Point <= Input->DrawStartPos)
                {
                    Input->DrawStartPos = Input->Point;
                    MoveDrawStartToLineHead(Input);
                }
            }
            break;

        case CTRL_CODE_RIGHT:
            if (Input->Point < Input->StrLength)
            {
                const int Units = CharUnitsAt(Input, Input->Point);
                UpdateSelect(Input, Input->Point, Input->Point + Units);
                Input->Point += Units;
            }
            break;

        case CTRL_CODE_UP:
            MoveUp(Input);
            break;

        case CTRL_CODE_DOWN:
            MoveDown(Input);
            break;

        default:
            // 本家と同じく、上にない制御コード（Ctrl+A など）も文字として入る
            AddChar(Input, Char, CharLen);
            break;
        }
    }
    return 0;
}
