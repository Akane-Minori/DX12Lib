// ジョイパッドのロジック（公開関数と値の変換）。
// 装置の読み取りは InputJoypadBackend を通す。GLFW と Windows には依存しない。
#include "input.h"
#include "input_internal.h"
#include "../../system/log/log.h"

#include <cmath>
#include <cstring>

// 扱うパッドの最大数（本家の MAX_JOYPAD_NUM）
#define JOYPAD_MAX_NUM          16
// GUID の文字数
#define JOYPAD_GUID_LENGTH      32

// XInput のパッドのボタンの数（本家と同じ）
#define XINPUT_BUTTON_NUM       16

// 方向入力の最大値
#define DIRINPUT_MAX            1000
// X、Y、Z、Rx、Ry、Rz、スライダー 2 つ
#define JOYPAD_AXIS_NUM         8
// そのうち、スティックの軸の数
#define JOYPAD_STICK_AXIS_NUM   6
#define JOYPAD_BUTTON_MAX       32
#define JOYPAD_POV_MAX          4
#define JOYPAD_POV_CENTER       0xffffffffu

// デッドゾーン（整数の値は 65536 が 1.0）。本家の既定値は 0.35
#define PAD_DEFAULT_DEADZONE_D  0.35
#define PAD_DEFAULT_DEADZONE    ((unsigned int)(PAD_DEFAULT_DEADZONE_D * 65536))
// GLFW が XInput のパッドで返す軸の数
#define XINPUT_GLFW_AXIS_NUM    6
// GLFW が XInput のパッドで返すボタンの数
#define XINPUT_GLFW_BUTTON_NUM  10

// GLFW のハットのビット（GLFW_HAT_* と同じ値）
#define HAT_BIT_UP              1
#define HAT_BIT_RIGHT           2
#define HAT_BIT_DOWN            4
#define HAT_BIT_LEFT            8

// GLFW のボタンの順（A、B、X、Y、LB、RB、BACK、START、左押し込み、右押し込み）。
// 本家の DirectInput 形式のボタンの順と同じ
static const int g_XInputButtonTable[XINPUT_GLFW_BUTTON_NUM] =
{
    XINPUT_BUTTON_A, XINPUT_BUTTON_B, XINPUT_BUTTON_X, XINPUT_BUTTON_Y,
    XINPUT_BUTTON_LEFT_SHOULDER, XINPUT_BUTTON_RIGHT_SHOULDER,
    XINPUT_BUTTON_BACK, XINPUT_BUTTON_START,
    XINPUT_BUTTON_LEFT_THUMB, XINPUT_BUTTON_RIGHT_THUMB,
};

// 振動（本家の DINPUTPAD_MOTOR_*、DX_FFNOMINALMAX）
#define JOYPAD_MOTOR_LEFT       0
#define JOYPAD_MOTOR_RIGHT      1
#define JOYPAD_MOTOR_NUM        2
#define JOYPAD_FFNOMINALMAX     10000

struct JoypadEffect
{
    int PlayFlag;
    // 0 ～ JOYPAD_FFNOMINALMAX
    int Power;
    // 振動する時間（負なら無限）
    int Time;
    // 経過した時間
    int CompTime;
    // 前回調べた時刻
    int BackTime;
    // 装置に設定した時刻（[0] だけを使う）
    int PrevSetTime;
    // 装置に設定した強さ
    int SetPower;
};

struct JoypadData
{
    // 装置側の番号
    int          Id;
    int          IsXInput;
    char         Guid[JOYPAD_GUID_LENGTH + 1];
    int          ButtonNum;
    // 1 回でも読み取ったか
    int          HasRead;
    // 最後に読み取った時刻
    unsigned int ReadTime;
    XINPUT_STATE XInputState;
    // 65536 が 1.0
    unsigned int    DeadZone;
    // 設定された値（取得用）
    double          DeadZoneD;
    // 個別に変更したか
    int             UserChangeDeadZone;
    // 軸の種類が分かる軸の数（分からなければ 0）
    int             AxisKindNum;
    int             AxisKinds[INPUT_JOYPAD_AXIS_MAX];
    DINPUT_JOYSTATE State;
    JoypadEffect    Effect[JOYPAD_MOTOR_NUM];
    // SetLeft、SetRight が有効か
    int             EnableSetVibState;
    // 装置に送った値
    unsigned short  SetLeft;
    unsigned short  SetRight;
};

static InputJoypadBackend g_JoypadBackend;
static int                g_HasJoypadBackend = 0;
static JoypadData         g_Pad[JOYPAD_MAX_NUM];
static int                g_PadNum = 0;
static int                g_ConnectionChanged = 0;
// 再セットアップしても残す
static int                g_NoUseVibration = 0;

// デッドゾーンの全体の既定値。再セットアップや読み取り口の解除では消さない
static int          g_DefaultDeadZoneEnable = 0;
static unsigned int g_DefaultDeadZone = 0;
static double       g_DefaultDeadZoneD = 0.0;

// パッドの入力に対応するキー。再セットアップしても残す
static int g_KeyMap[JOYPAD_MAX_NUM][32][4];
static int g_KeyMapInitialized = 0;

// ------------------------------------------------------------------------------------------------
// セットアップ
// ------------------------------------------------------------------------------------------------
static void ClearPads(void)
{
    std::memset(g_Pad, 0, sizeof(g_Pad));
    g_PadNum = 0;
}

// GUID を調べて、パッドを追加する（WantXInput と種類が違うものは追加しない）
static void AddPad(int Id, int WantXInput)
{
    if (g_PadNum >= JOYPAD_MAX_NUM || g_JoypadBackend.IsPresent(Id) == 0) return;

    const char* Guid = g_JoypadBackend.GetGUID(Id);
    if (Guid == nullptr) return;

    JoypadData Pad;
    std::memset(&Pad, 0, sizeof(Pad));
    for (int i = 0; i < JOYPAD_GUID_LENGTH && Guid[i] != '\0'; i++) Pad.Guid[i] = Guid[i];

    // GLFW は、XInput のパッドの GUID を "xinput" の文字コードで始める
    Pad.IsXInput = std::strncmp(Pad.Guid, "78696e707574", 12) == 0 ? 1 : 0;
    if (Pad.IsXInput != WantXInput) return;

    Pad.Id = Id;
    Pad.DeadZone = g_DefaultDeadZone;
    Pad.DeadZoneD = g_DefaultDeadZoneD;
    for (int i = 0; i < JOYPAD_MOTOR_NUM; i++) Pad.Effect[i].Power = JOYPAD_FFNOMINALMAX;
    if (Pad.IsXInput)
    {
        Pad.ButtonNum = XINPUT_BUTTON_NUM;
    }
    else
    {
        // ボタンが無い装置は、配列が nullptr のことがあるので、数だけを見る
        int Count = 0;
        g_JoypadBackend.GetButtons(Id, &Count);
        Pad.ButtonNum = Count;

        if (g_JoypadBackend.GetAxisKinds != nullptr)
        {
            const int Num = g_JoypadBackend.GetAxisKinds(Id, Pad.AxisKinds, INPUT_JOYPAD_AXIS_MAX);
            Pad.AxisKindNum = (Num > 0 && Num <= INPUT_JOYPAD_AXIS_MAX) ? Num : 0;
        }
    }

    g_Pad[g_PadNum] = Pad;
    g_PadNum++;
}

int ReSetupJoypad(void)
{
    if (!g_HasJoypadBackend) return -1;

    // 調べている間に切断が分かった場合は、次の機会にもう一度調べ直すので、フラグは先に倒す
    g_ConnectionChanged = 0;
    ClearPads();

    // 本家と同じく、XInput のパッドを先に登録する
    for (int Id = 0; Id < INPUT_JOYPAD_ID_NUM; Id++) AddPad(Id, 1);
    for (int Id = 0; Id < INPUT_JOYPAD_ID_NUM; Id++) AddPad(Id, 0);
    return 0;
}

// ジョイパッドの初期化の結果を、本家の Log.txt と同じ形式で書く
static void LogJoypadSetup(void)
{
    LogFileFmtAdd("ジョイパッドの初期化... ");
    LogFileTabAdd();

    // XInput のパッドは、先に登録されている( 番号は XInput のパッドの中での順番 )
    LogFileFmtAdd("XInput 対応コントローラーのチェックを開始します");
    LogFileTabAdd();
    int XInputOrder = 0;
    for (int i = 0; i < 4; i++)
    {
        LogFileFmtAdd("XInput 対応コントローラー No.%d をチェック", i);
        if (XInputOrder < g_PadNum && g_Pad[XInputOrder].IsXInput)
        {
            LogFileFmtAdd("XInput 対応コントローラー No.%d の接続を確認しました", i);
            LogFileFmtAdd("XInput 対応コントローラー No.%d を入力ナンバー %d で登録します", i, XInputOrder);
            XInputOrder++;
        }
        else
        {
            LogFileFmtAdd("XInput 対応コントローラー No.%d の接続は確認できませんでした", i);
        }
    }
    LogFileTabSub();
    LogFileFmtAdd("XInput 対応コントローラーのチェック完了");

    LogFileFmtAdd("DirectInput 対応ジョイパッドの列挙を開始します");
    LogFileTabAdd();
    LogFileTabSub();
    LogFileFmtAdd("DirectInput 対応ジョイパッドの列挙終了");

    LogFileTabSub();
    LogFileFmtAdd("ジョイパッドの初期化は正常に終了しました");
}

void Input_SetJoypadBackend(const InputJoypadBackend* Backend)
{
    if (Backend == nullptr)
    {
        std::memset(&g_JoypadBackend, 0, sizeof(g_JoypadBackend));
        g_HasJoypadBackend = 0;
        g_ConnectionChanged = 0;
        ClearPads();
        return;
    }
    g_JoypadBackend = *Backend;
    g_HasJoypadBackend = 1;

    // 本家の入力の初期化と同じく、既定値が未設定なら、ここで入れる
    if (!g_DefaultDeadZoneEnable)
    {
        g_DefaultDeadZoneEnable = 1;
        g_DefaultDeadZone = PAD_DEFAULT_DEADZONE;
        g_DefaultDeadZoneD = PAD_DEFAULT_DEADZONE_D;
    }
    ReSetupJoypad();
    LogJoypadSetup();
}

int Input_GetJoypadBackend(InputJoypadBackend* Backend)
{
    if (!g_HasJoypadBackend) return 0;
    if (Backend != nullptr) *Backend = g_JoypadBackend;
    return 1;
}

void Input_OnJoypadConnectionChange(void)
{
    g_ConnectionChanged = 1;
}

void Input_ProcessJoypadChange(void)
{
    if (g_ConnectionChanged) ReSetupJoypad();
}

// InputType からパッドを得る（範囲外なら nullptr）
static JoypadData* GetPad(int InputType)
{
    const int Index = (InputType & ~DX_INPUT_KEY) - 1;
    if (Index < 0 || Index >= g_PadNum) return nullptr;
    return &g_Pad[Index];
}

// ------------------------------------------------------------------------------------------------
// デッドゾーン
// ------------------------------------------------------------------------------------------------
static double ClampDeadZone(double Zone)
{
    if (Zone < 0.0) return 0.0;
    if (Zone > 1.0) return 1.0;
    return Zone;
}

int SetJoypadDeadZone(int InputType, double Zone)
{
    Zone = ClampDeadZone(Zone);

    // 本家と同じく、番号が範囲外でも 0 を返す
    JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr) return 0;

    // 整数の値が同じ場合は、取得用の値だけを更新して、個別の変更とはみなさない
    const unsigned int ZoneI = (unsigned int)(Zone * 65536);
    if (Pad->DeadZone == ZoneI)
    {
        Pad->DeadZoneD = Zone;
        return 0;
    }

    Pad->DeadZone = ZoneI;
    Pad->DeadZoneD = Zone;
    Pad->UserChangeDeadZone = 1;
    return 0;
}

double GetJoypadDeadZone(int InputType)
{
    const JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr) return -1.0;
    return Pad->DeadZoneD;
}

int SetJoypadDefaultDeadZoneAll(double Zone)
{
    Zone = ClampDeadZone(Zone);

    // 本家と同じく、整数の値が同じ場合は、何も更新しない
    const unsigned int ZoneI = (unsigned int)(Zone * 65536);
    if (g_DefaultDeadZoneEnable && g_DefaultDeadZone == ZoneI) return 0;

    g_DefaultDeadZone = ZoneI;
    g_DefaultDeadZoneD = Zone;
    g_DefaultDeadZoneEnable = 1;

    // 個別に変更していないパッドに適用する
    for (int i = 0; i < g_PadNum; i++)
    {
        if (g_Pad[i].UserChangeDeadZone) continue;
        g_Pad[i].DeadZone = ZoneI;
        g_Pad[i].DeadZoneD = Zone;
    }
    return 0;
}

double GetJoypadDefaultDeadZoneAll(void)
{
    return g_DefaultDeadZoneD;
}

// ------------------------------------------------------------------------------------------------
// XInput のパッドの読み取り
// ------------------------------------------------------------------------------------------------
// GLFW は (値 + 0.5) / 32767.5（縦は符号を反転）に変換して返すので、元の値に戻す
static short ToThumb(float Value)
{
    return (short)std::lround((double)Value * 32767.5 - 0.5);
}

// GLFW は 値 / 127.5 - 1 に変換して返すので、元の値に戻す
static unsigned char ToTrigger(float Value)
{
    return (unsigned char)std::lround(((double)Value + 1.0) * 127.5);
}

// 読み取れなかった場合は、本家と同じく全部 0 にして、0 を返す
static int ReadXInputState(int Id, XINPUT_STATE* State)
{
    std::memset(State, 0, sizeof(*State));

    // 読み取り中に切断されると、先に受け取った配列は使えなくなるので、受け取るたびに写す
    float Axes[XINPUT_GLFW_AXIS_NUM];
    int Count = 0;
    const float* SrcAxes = g_JoypadBackend.GetAxes(Id, &Count);
    if (SrcAxes == nullptr || Count < XINPUT_GLFW_AXIS_NUM) return 0;
    std::memcpy(Axes, SrcAxes, sizeof(Axes));

    unsigned char Buttons[XINPUT_GLFW_BUTTON_NUM];
    Count = 0;
    const unsigned char* SrcButtons = g_JoypadBackend.GetButtons(Id, &Count);
    if (SrcButtons == nullptr || Count < XINPUT_GLFW_BUTTON_NUM) return 0;
    std::memcpy(Buttons, SrcButtons, sizeof(Buttons));

    Count = 0;
    const unsigned char* SrcHats = g_JoypadBackend.GetHats(Id, &Count);
    if (SrcHats == nullptr || Count < 1) return 0;
    const unsigned char Hat = SrcHats[0];

    for (int i = 0; i < XINPUT_GLFW_BUTTON_NUM; i++)
    {
        State->Buttons[g_XInputButtonTable[i]] = Buttons[i] != 0 ? 1 : 0;
    }
    State->Buttons[XINPUT_BUTTON_DPAD_UP]    = (Hat & HAT_BIT_UP)    != 0 ? 1 : 0;
    State->Buttons[XINPUT_BUTTON_DPAD_DOWN]  = (Hat & HAT_BIT_DOWN)  != 0 ? 1 : 0;
    State->Buttons[XINPUT_BUTTON_DPAD_LEFT]  = (Hat & HAT_BIT_LEFT)  != 0 ? 1 : 0;
    State->Buttons[XINPUT_BUTTON_DPAD_RIGHT] = (Hat & HAT_BIT_RIGHT) != 0 ? 1 : 0;

    State->ThumbLX = ToThumb(Axes[0]);
    State->ThumbLY = ToThumb(-Axes[1]);
    State->ThumbRX = ToThumb(Axes[2]);
    State->ThumbRY = ToThumb(-Axes[3]);
    State->LeftTrigger  = ToTrigger(Axes[4]);
    State->RightTrigger = ToTrigger(Axes[5]);
    return 1;
}

// ------------------------------------------------------------------------------------------------
// DirectInput 形式への変換
// ------------------------------------------------------------------------------------------------
static void CenterPOV(DINPUT_JOYSTATE* State)
{
    for (int i = 0; i < JOYPAD_POV_MAX; i++) State->POV[i] = JOYPAD_POV_CENTER;
}

// XInput のスティックの値を -1000 ～ 1000 にする（本家の式。縦は呼び出し側で符号を反転する）
static int ConvertThumb(int Value, int DeadZone, int ValidRange)
{
    if (Value ==  32767) return  DIRINPUT_MAX;
    if (Value == -32768) return -DIRINPUT_MAX;
    if (Value < -DeadZone) return -((-Value - DeadZone) * DIRINPUT_MAX / ValidRange);
    if (Value >  DeadZone) return   (Value - DeadZone) * DIRINPUT_MAX / ValidRange;
    return 0;
}

static void ConvertXInputState(const XINPUT_STATE& Src, unsigned int Zone, DINPUT_JOYSTATE* State)
{
    const int DeadZone = (int)(32767 * Zone / 65536);
    const int ValidRange = 32767 - DeadZone;
    State->X  =  ConvertThumb(Src.ThumbLX, DeadZone, ValidRange);
    State->Y  = -ConvertThumb(Src.ThumbLY, DeadZone, ValidRange);
    State->Rx =  ConvertThumb(Src.ThumbRX, DeadZone, ValidRange);
    State->Ry = -ConvertThumb(Src.ThumbRY, DeadZone, ValidRange);

    // Z は、左トリガーが正、右トリガーが負
    const int TriggerZone = (int)(255 * Zone / 65536);
    const int TriggerRange = 255 - TriggerZone;
    State->Z = 0;
    if (Src.LeftTrigger  > TriggerZone) State->Z += (Src.LeftTrigger  - TriggerZone) * DIRINPUT_MAX / TriggerRange;
    if (Src.RightTrigger > TriggerZone) State->Z -= (Src.RightTrigger - TriggerZone) * DIRINPUT_MAX / TriggerRange;

    for (int i = 0; i < XINPUT_GLFW_BUTTON_NUM; i++)
    {
        State->Buttons[i] = Src.Buttons[g_XInputButtonTable[i]] != 0 ? 0x80 : 0x00;
    }

    const int Up    = Src.Buttons[XINPUT_BUTTON_DPAD_UP];
    const int Down  = Src.Buttons[XINPUT_BUTTON_DPAD_DOWN];
    const int Left  = Src.Buttons[XINPUT_BUTTON_DPAD_LEFT];
    const int Right = Src.Buttons[XINPUT_BUTTON_DPAD_RIGHT];
    CenterPOV(State);
    if      (!Left && Up && !Right)   State->POV[0] = 0;
    else if (Up && Right)             State->POV[0] = 4500;
    else if (!Up && Right && !Down)   State->POV[0] = 9000;
    else if (Right && Down)           State->POV[0] = 13500;
    else if (!Right && Down && !Left) State->POV[0] = 18000;
    else if (Down && Left)            State->POV[0] = 22500;
    else if (!Down && Left && !Up)    State->POV[0] = 27000;
    else if (Left && Up)              State->POV[0] = 31500;
}

// XInput 以外の軸の値を 0 ～ 65535 にする（GLFW は、-32768 ～ 32767 の値を (値 + 0.5) / 32767.5 にして返す）
static int ToRawAxis(float Value)
{
    int Raw = (int)std::lround((double)Value * 32767.5 - 0.5) + 32768;
    if (Raw < 0) Raw = 0;
    if (Raw > 0xffff) Raw = 0xffff;
    return Raw;
}

// 0 ～ 65535 の値を -1000 ～ 1000 にする（本家の WinMM の式）
static int ConvertStickAxis(int Position, int DeadZone, int ValidRange)
{
    if (Position == 0x7fff) return 0;
    if (Position == 0x0000) return -DIRINPUT_MAX;
    if (Position == 0xffff) return  DIRINPUT_MAX;
    if (Position < 0x8000 - DeadZone) return -(((0x8000 - DeadZone) - Position) * DIRINPUT_MAX / ValidRange);
    if (Position > 0x8000 + DeadZone) return   (Position - (0x8000 + DeadZone)) * DIRINPUT_MAX / ValidRange;
    return 0;
}

// ハットのビットを角度にする
static unsigned int HatToPOV(unsigned char Hat)
{
    switch (Hat)
    {
    case HAT_BIT_UP:                    return 0;
    case HAT_BIT_UP | HAT_BIT_RIGHT:    return 4500;
    case HAT_BIT_RIGHT:                 return 9000;
    case HAT_BIT_DOWN | HAT_BIT_RIGHT:  return 13500;
    case HAT_BIT_DOWN:                  return 18000;
    case HAT_BIT_DOWN | HAT_BIT_LEFT:   return 22500;
    case HAT_BIT_LEFT:                  return 27000;
    case HAT_BIT_UP | HAT_BIT_LEFT:     return 31500;
    }
    return JOYPAD_POV_CENTER;
}

// XInput 以外のパッドを読み取る。切断されていた場合は、本家と同じく 0 で埋めて、POV は入力なしにする
static void ReadOtherState(const JoypadData& Pad, DINPUT_JOYSTATE* State)
{
    const int Id = Pad.Id;
    const unsigned int Zone = Pad.DeadZone;

    std::memset(State, 0, sizeof(*State));
    CenterPOV(State);

    // 読み取り中に切断されると、先に受け取った配列は使えなくなるので、受け取るたびに写す
    float Axes[INPUT_JOYPAD_AXIS_MAX] = {};
    int AxisNum = 0;
    const float* SrcAxes = g_JoypadBackend.GetAxes(Id, &AxisNum);
    if (SrcAxes == nullptr) AxisNum = 0;
    const int SrcAxisNum = AxisNum;
    if (AxisNum > INPUT_JOYPAD_AXIS_MAX) AxisNum = INPUT_JOYPAD_AXIS_MAX;
    for (int i = 0; i < AxisNum; i++) Axes[i] = SrcAxes[i];

    unsigned char Buttons[JOYPAD_BUTTON_MAX] = {};
    int ButtonNum = 0;
    const unsigned char* SrcButtons = g_JoypadBackend.GetButtons(Id, &ButtonNum);
    if (SrcButtons == nullptr) ButtonNum = 0;
    if (ButtonNum > JOYPAD_BUTTON_MAX) ButtonNum = JOYPAD_BUTTON_MAX;
    for (int i = 0; i < ButtonNum; i++) Buttons[i] = SrcButtons[i];

    unsigned char Hats[JOYPAD_POV_MAX] = {};
    int HatNum = 0;
    const unsigned char* SrcHats = g_JoypadBackend.GetHats(Id, &HatNum);
    if (SrcHats == nullptr) HatNum = 0;
    if (HatNum > JOYPAD_POV_MAX) HatNum = JOYPAD_POV_MAX;
    for (int i = 0; i < HatNum; i++) Hats[i] = SrcHats[i];

    // 数が 0 の配列は nullptr のことがあるので、切断は接続の状態で調べる
    if (g_JoypadBackend.IsPresent(Id) == 0) return;

    int* const Dest[JOYPAD_AXIS_NUM] =
    {
        &State->X, &State->Y, &State->Z, &State->Rx, &State->Ry, &State->Rz, &State->Slider[0], &State->Slider[1],
    };
    const int DeadZone = (int)(0x8000 * Zone / 65536);
    const int ValidRange = 0x8000 - DeadZone;

    // 軸の種類が分からないか、数が合わないときは、X、Y、Z、Rx、Ry、Rz、スライダーの順とみなす
    const int HasKinds = Pad.AxisKindNum > 0 && Pad.AxisKindNum == SrcAxisNum;
    if (!HasKinds && AxisNum > JOYPAD_AXIS_NUM) AxisNum = JOYPAD_AXIS_NUM;

    int SliderNum = 0;
    for (int i = 0; i < AxisNum; i++)
    {
        // Dest の番号
        int Index = i;
        if (HasKinds)
        {
            Index = Pad.AxisKinds[i];
            if (Index == INPUT_JOYPAD_AXIS_SLIDER)
            {
                Index += SliderNum;
                SliderNum++;
            }
        }
        // 本家と同じく、スライダーは 2 つまで
        if (Index < 0 || Index >= JOYPAD_AXIS_NUM) continue;

        const int Raw = ToRawAxis(Axes[i]);
        *Dest[Index] = Index < JOYPAD_STICK_AXIS_NUM ? ConvertStickAxis(Raw, DeadZone, ValidRange) : Raw;
    }
    for (int i = 0; i < ButtonNum; i++) State->Buttons[i] = Buttons[i] != 0 ? 0x80 : 0x00;
    for (int i = 0; i < HatNum; i++) State->POV[i] = HatToPOV(Hats[i]);
}

// 入力状態を更新する
static void UpdatePadState(JoypadData* Pad)
{
    if (!Pad->IsXInput)
    {
        ReadOtherState(*Pad, &Pad->State);
        return;
    }

    // 本家と同じく、前回の取得から 1 ミリ秒も経過していない場合は、以前の状態のままにする
    const unsigned int Time = g_JoypadBackend.GetTimeMs();
    if (Pad->HasRead && Pad->ReadTime == Time) return;
    Pad->HasRead = 1;
    Pad->ReadTime = Time;

    if (ReadXInputState(Pad->Id, &Pad->XInputState))
    {
        ConvertXInputState(Pad->XInputState, Pad->DeadZone, &Pad->State);
    }
    else
    {
        // 本家と同じく、他の変換後の値は残す
        CenterPOV(&Pad->State);
    }
}

// ------------------------------------------------------------------------------------------------
// パッドの情報
// ------------------------------------------------------------------------------------------------
int GetJoypadNum(void)
{
    return g_PadNum;
}

int GetJoypadButtonNum(int InputType)
{
    const JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr) return -1;
    return Pad->ButtonNum;
}

int CheckJoypadXInput(int InputType)
{
    const JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr) return -1;
    return Pad->IsXInput ? 1 : 0;
}

// 16 進数の 4 文字（下位バイトが先）を値にする。16 進数でなければ -1
static int ParseHexLE16(const char* Text)
{
    int Digit[4];
    for (int i = 0; i < 4; i++)
    {
        const char C = Text[i];
        if (C >= '0' && C <= '9')      Digit[i] = C - '0';
        else if (C >= 'a' && C <= 'f') Digit[i] = C - 'a' + 10;
        else return -1;
    }
    return (Digit[0] << 4) | Digit[1] | (Digit[2] << 12) | (Digit[3] << 8);
}

int GetJoypadType(int InputType)
{
    const JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr) return -1;
    if (Pad->IsXInput) return DX_PADTYPE_XBOX_ONE;

    // 製品の ID がある装置の GUID は "03000000 VVVV 0000 PPPP 000000000000"（VVVV：ベンダ ID、PPPP：製品 ID）
    const char* Guid = Pad->Guid;
    if (std::strncmp(Guid, "03000000", 8) != 0 || std::strncmp(Guid + 12, "0000", 4) != 0 ||
        std::strcmp(Guid + 20, "000000000000") != 0) return DX_PADTYPE_OTHER;
    const int Vendor = ParseHexLE16(Guid + 8);
    const int Product = ParseHexLE16(Guid + 16);

    // 本家の GUID の表と同じ内容
    static const struct { int Vendor; int Product; int Type; } TypeTable[] =
    {
        { 0x045E, 0x028E, DX_PADTYPE_XBOX_360 },
        { 0x045E, 0x02FF, DX_PADTYPE_XBOX_ONE },
        { 0x054C, 0x0268, DX_PADTYPE_DUAL_SHOCK_3 },
        { 0x054C, 0x05C4, DX_PADTYPE_DUAL_SHOCK_4 },
        { 0x054C, 0x09CC, DX_PADTYPE_DUAL_SHOCK_4 },
        { 0x054C, 0x0CE6, DX_PADTYPE_DUAL_SENSE },
        { 0x057E, 0x2006, DX_PADTYPE_SWITCH_JOY_CON_L },
        { 0x057E, 0x2007, DX_PADTYPE_SWITCH_JOY_CON_R },
        { 0x057E, 0x2009, DX_PADTYPE_SWITCH_PRO_CTRL },
        { 0x0F0D, 0x00C1, DX_PADTYPE_SWITCH_HORI_PAD },
        { 0x0F0D, 0x00DC, DX_PADTYPE_SWITCH_HORI_PAD },
    };
    for (const auto& Entry : TypeTable)
    {
        if (Entry.Vendor == Vendor && Entry.Product == Product) return Entry.Type;
    }
    return DX_PADTYPE_OTHER;
}

int GetJoypadXInputState(int InputType, XINPUT_STATE* XInputState)
{
    JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr || !Pad->IsXInput)
    {
        if (XInputState != nullptr) std::memset(XInputState, 0, sizeof(*XInputState));
        return -1;
    }

    UpdatePadState(Pad);
    if (XInputState != nullptr) *XInputState = Pad->XInputState;
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 入力の取得
// ------------------------------------------------------------------------------------------------
int GetJoypadDirectInputState(int InputType, DINPUT_JOYSTATE* DInputState)
{
    if (DInputState == nullptr) return -1;
    JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr)
    {
        std::memset(DInputState, 0, sizeof(*DInputState));
        CenterPOV(DInputState);
        return -1;
    }

    UpdatePadState(Pad);
    *DInputState = Pad->State;
    return 0;
}

// 本家の初期の割り当て（PAD1 だけ。3、4 番目の 0 と -1 は「割り当てなし」）
static void InitKeyMap(void)
{
    if (g_KeyMapInitialized) return;
    g_KeyMapInitialized = 1;

    for (int i = 0; i < JOYPAD_MAX_NUM; i++)
    {
        for (int j = 0; j < 32; j++)
        {
            g_KeyMap[i][j][0] = -1;
            g_KeyMap[i][j][1] = -1;
        }
    }

    // 下、左、右、上
    static const int DirectionKeys[4][2] =
    {
        { KEY_INPUT_NUMPAD2, KEY_INPUT_DOWN },  { KEY_INPUT_NUMPAD4, KEY_INPUT_LEFT },
        { KEY_INPUT_NUMPAD6, KEY_INPUT_RIGHT }, { KEY_INPUT_NUMPAD8, KEY_INPUT_UP },
    };
    static const int ButtonKeys[10] =
    {
        KEY_INPUT_Z, KEY_INPUT_X, KEY_INPUT_C, KEY_INPUT_A, KEY_INPUT_S,
        KEY_INPUT_D, KEY_INPUT_Q, KEY_INPUT_W, KEY_INPUT_RETURN, KEY_INPUT_SPACE,
    };
    for (int i = 0; i < 4; i++)
    {
        g_KeyMap[0][i][0] = DirectionKeys[i][0];
        g_KeyMap[0][i][1] = DirectionKeys[i][1];
    }
    for (int i = 0; i < 10; i++) g_KeyMap[0][4 + i][0] = ButtonKeys[i];
}

int SetJoypadInputToKeyInput(int InputType, int PadInput, int KeyInput1, int KeyInput2, int KeyInput3, int KeyInput4)
{
    const int Index = (InputType & ~DX_INPUT_KEY) - 1;
    if (Index < 0 || Index >= JOYPAD_MAX_NUM) return 0;

    InitKeyMap();
    for (int i = 0; i < 32; i++)
    {
        if (((unsigned int)PadInput & (1u << i)) == 0) continue;
        g_KeyMap[Index][i][0] = KeyInput1;
        g_KeyMap[Index][i][1] = KeyInput2;
        g_KeyMap[Index][i][2] = KeyInput3;
        g_KeyMap[Index][i][3] = KeyInput4;
    }
    return 0;
}

// 本家と同じ条件：番号が範囲外で、パッドがあり、キーの指定も無いときは、何も調べない
static int IsInvalidInputType(int InputType)
{
    const int Index = (InputType & ~DX_INPUT_KEY) - 1;
    return (Index < -1 || Index >= g_PadNum) && g_PadNum != 0 && (InputType & DX_INPUT_KEY) == 0;
}

int GetJoypadInputState(int InputType)
{
    if (IsInvalidInputType(InputType)) return 0;

    const int Index = (InputType & ~DX_INPUT_KEY) - 1;
    unsigned int Result = 0;
    JoypadData* Pad = GetPad(InputType);
    if (Pad != nullptr)
    {
        UpdatePadState(Pad);
        const DINPUT_JOYSTATE& State = Pad->State;

        if      (State.X < 0) Result |= PAD_INPUT_LEFT;
        else if (State.X > 0) Result |= PAD_INPUT_RIGHT;
        if      (State.Y < 0) Result |= PAD_INPUT_UP;
        else if (State.Y > 0) Result |= PAD_INPUT_DOWN;

        // 1 つ目のハットも、方向に反映する
        switch (State.POV[0])
        {
        case 0:     Result |= PAD_INPUT_UP;                     break;
        case 4500:  Result |= PAD_INPUT_UP | PAD_INPUT_RIGHT;   break;
        case 9000:  Result |= PAD_INPUT_RIGHT;                  break;
        case 13500: Result |= PAD_INPUT_RIGHT | PAD_INPUT_DOWN; break;
        case 18000: Result |= PAD_INPUT_DOWN;                   break;
        case 22500: Result |= PAD_INPUT_DOWN | PAD_INPUT_LEFT;  break;
        case 27000: Result |= PAD_INPUT_LEFT;                   break;
        case 31500: Result |= PAD_INPUT_LEFT | PAD_INPUT_UP;    break;
        }

        for (int i = 0; i < 24; i++)
        {
            if ((State.Buttons[i] & 0x80) != 0) Result |= 1u << (i + 4);
        }
    }

    if (InputType & DX_INPUT_KEY)
    {
        InitKeyMap();
        const int MapIndex = Index < 0 ? 0 : Index;
        if (MapIndex < JOYPAD_MAX_NUM)
        {
            for (int i = 0; i < 32; i++)
            {
                for (int j = 0; j < 4; j++)
                {
                    const int Key = g_KeyMap[MapIndex][i][j];
                    if (Key > 0 && CheckHitKey(Key) != 0)
                    {
                        Result |= 1u << i;
                        break;
                    }
                }
            }
        }
    }
    return (int)Result;
}

int GetJoypadAnalogInput(int* XBuf, int* YBuf, int InputType)
{
    if (XBuf != nullptr) *XBuf = 0;
    if (YBuf != nullptr) *YBuf = 0;
    if (IsInvalidInputType(InputType)) return 0;

    JoypadData* Pad = GetPad(InputType);
    if (Pad != nullptr)
    {
        UpdatePadState(Pad);
        if (XBuf != nullptr) *XBuf = Pad->State.X;
        if (YBuf != nullptr) *YBuf = Pad->State.Y;
    }

    // キーの指定があれば、テンキーと矢印キーを反映する
    if (InputType & DX_INPUT_KEY)
    {
        if (XBuf != nullptr)
        {
            if (CheckHitKey(KEY_INPUT_NUMPAD4) || CheckHitKey(KEY_INPUT_LEFT))  *XBuf = -DIRINPUT_MAX;
            if (CheckHitKey(KEY_INPUT_NUMPAD6) || CheckHitKey(KEY_INPUT_RIGHT)) *XBuf =  DIRINPUT_MAX;
        }
        if (YBuf != nullptr)
        {
            if (CheckHitKey(KEY_INPUT_NUMPAD2) || CheckHitKey(KEY_INPUT_DOWN))  *YBuf =  DIRINPUT_MAX;
            if (CheckHitKey(KEY_INPUT_NUMPAD8) || CheckHitKey(KEY_INPUT_UP))    *YBuf = -DIRINPUT_MAX;
        }
    }
    return 0;
}

int GetJoypadAnalogInputRight(int* XBuf, int* YBuf, int InputType)
{
    if (XBuf != nullptr) *XBuf = 0;
    if (YBuf != nullptr) *YBuf = 0;

    JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr) return 0;

    UpdatePadState(Pad);
    if (XBuf != nullptr) *XBuf = Pad->IsXInput ? Pad->State.Rx : Pad->State.Z;
    if (YBuf != nullptr) *YBuf = Pad->IsXInput ? Pad->State.Ry : Pad->State.Rz;
    return 0;
}

int GetJoypadPOVState(int InputType, int POVNumber)
{
    JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr || POVNumber < 0 || POVNumber >= JOYPAD_POV_MAX) return -1;

    UpdatePadState(Pad);
    const unsigned int POV = Pad->State.POV[POVNumber];
    if ((POV & 0xffff) == 0xffff) return -1;
    return (int)POV;
}

// ------------------------------------------------------------------------------------------------
// 振動（本家の XInput のパッドの処理。XInput 以外のパッドは、振動に対応していない扱い）
// ------------------------------------------------------------------------------------------------
static int GetVibrationTime(void)
{
    return g_JoypadBackend.GetTimeMs != nullptr ? static_cast<int>(g_JoypadBackend.GetTimeMs()) : 0;
}

static void SendVibration(JoypadData* Pad, unsigned short Left, unsigned short Right, int Time)
{
    g_JoypadBackend.SetVibration(Pad->Id, Left, Right);
    Pad->EnableSetVibState = 1;
    Pad->SetLeft = Left;
    Pad->SetRight = Right;
    Pad->Effect[0].PrevSetTime = Time;
}

// 装置の振動を、今の状態に合わせる（本家の RefreshEffectPlayState_PF）
static void RefreshEffectPlayState(int AlwaysRunFlag)
{
    if (!g_HasJoypadBackend) return;
    if (g_NoUseVibration && !AlwaysRunFlag) return;

    const int AlwaysRun = AlwaysRunFlag ||
        (g_JoypadBackend.GetAlwaysRun != nullptr && g_JoypadBackend.GetAlwaysRun() != 0);
    const int Active = g_JoypadBackend.IsActive == nullptr || g_JoypadBackend.IsActive() != 0;
    const int Time = GetVibrationTime();

    for (int i = 0; i < g_PadNum; i++)
    {
        JoypadData* Pad = &g_Pad[i];
        if (!Pad->IsXInput) continue;

        const int Enable = (Active || AlwaysRun) && !g_NoUseVibration;
        unsigned short Speed[JOYPAD_MOTOR_NUM] = { 0, 0 };
        int Changed = 0;
        for (int j = 0; j < JOYPAD_MOTOR_NUM; j++)
        {
            JoypadEffect* Effect = &Pad->Effect[j];
            const int SetPower = (Enable && Effect->PlayFlag) ? Effect->Power : 0;
            Speed[j] = static_cast<unsigned short>(SetPower * 65535 / JOYPAD_FFNOMINALMAX);
            if (Effect->SetPower != SetPower || Time - Pad->Effect[0].PrevSetTime > 1000)
            {
                Changed = 1;
                Effect->SetPower = SetPower;
            }
        }

        if (g_JoypadBackend.SetVibration == nullptr) continue;
        if (!Changed && !(Enable && AlwaysRun)) continue;

        const unsigned short Left = Speed[JOYPAD_MOTOR_LEFT];
        const unsigned short Right = Speed[JOYPAD_MOTOR_RIGHT];
        // 止める値は、前と同じなら送らない
        if (Enable && (Left != 0 || Right != 0))
        {
            SendVibration(Pad, Left, Right, Time);
        }
        else if (!Pad->EnableSetVibState || Pad->SetLeft != Left || Pad->SetRight != Right)
        {
            SendVibration(Pad, Left, Right, Time);
        }
    }
}

int StartJoypadVibration(int InputType, int Power, int Time, int EffectIndex)
{
    if (!g_HasJoypadBackend) return -1;
    JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr) return -1;

    if (EffectIndex < 0)
    {
        // 左は弱い値から、右は半分より上の値から強くなる
        const int Max = JOYPAD_FFNOMINALMAX / 10;
        int LeftPower = 0;
        int RightPower = 0;
        if (Power >= 0)
        {
            LeftPower = Power > Max / 2 ? Max : Power * 2;
            RightPower = Power <= Max / 2 ? 0 : (Power >= Max ? Max : (Power - Max / 2) * 2);
        }

        int Result = 0;
        if (StartJoypadVibration(InputType, Power < 0 ? Pad->Effect[JOYPAD_MOTOR_LEFT].Power : LeftPower,
                                 Time, JOYPAD_MOTOR_LEFT) < 0) Result = -1;
        if (StartJoypadVibration(InputType, Power < 0 ? Pad->Effect[JOYPAD_MOTOR_RIGHT].Power : RightPower,
                                 Time, JOYPAD_MOTOR_RIGHT) < 0) Result = -1;
        return Result;
    }
    if (EffectIndex >= JOYPAD_MOTOR_NUM || !Pad->IsXInput) return -1;

    JoypadEffect* Effect = &Pad->Effect[EffectIndex];
    if (Power < 0)
    {
        Power = Effect->Power;
    }
    else
    {
        Power = Power > JOYPAD_FFNOMINALMAX / 10 ? JOYPAD_FFNOMINALMAX : Power * 10;
    }

    if (Power == 0)
    {
        StopJoypadVibration(InputType, EffectIndex);
        return 0;
    }

    Effect->BackTime = GetVibrationTime();
    Effect->Time = Time;
    Effect->CompTime = 0;
    Effect->PrevSetTime = -1;
    if (Effect->PlayFlag && Effect->Power == Power) return 0;
    Effect->PlayFlag = 1;
    Effect->Power = Power;
    RefreshEffectPlayState(0);
    return 0;
}

int StopJoypadVibration(int InputType, int EffectIndex)
{
    if (!g_HasJoypadBackend) return -1;
    JoypadData* Pad = GetPad(InputType);
    if (Pad == nullptr) return 0;

    if (EffectIndex < 0)
    {
        StopJoypadVibration(InputType, JOYPAD_MOTOR_LEFT);
        StopJoypadVibration(InputType, JOYPAD_MOTOR_RIGHT);
        return 0;
    }
    if (EffectIndex >= JOYPAD_MOTOR_NUM || !Pad->IsXInput || !Pad->Effect[EffectIndex].PlayFlag) return 0;

    Pad->Effect[EffectIndex].PlayFlag = 0;
    Pad->Effect[EffectIndex].Power = JOYPAD_FFNOMINALMAX;
    RefreshEffectPlayState(0);
    return 0;
}

int SetUseJoypadVibrationFlag(int Flag)
{
    g_NoUseVibration = !Flag;
    RefreshEffectPlayState(1);
    return 0;
}

void Input_ProcessJoypadVibration(void)
{
    if (!g_HasJoypadBackend) return;

    const int Time = GetVibrationTime();
    for (int i = 0; i < g_PadNum; i++)
    {
        for (int j = 0; j < JOYPAD_MOTOR_NUM; j++)
        {
            JoypadEffect* Effect = &g_Pad[i].Effect[j];
            if (!g_Pad[i].IsXInput || !Effect->PlayFlag || Effect->Time < 0 || Effect->BackTime == Time) continue;
            if (Time < Effect->BackTime) Effect->BackTime = Time;
            Effect->CompTime += Time - Effect->BackTime;
            Effect->BackTime = Time;
            if (Effect->CompTime >= Effect->Time) StopJoypadVibration(i + 1, j);
        }
    }
    RefreshEffectPlayState(0);
}


