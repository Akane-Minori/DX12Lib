#pragma once

struct TOUCHINPUTDATA;

// 入力の内部用。GLFW に依存する部分は「バックエンド」の関数ポインタ経由にして、
// ロジック（履歴・ホイール・キー判定）は GLFW なしで単体テストできるようにする。

struct InputBackend
{
    int  (*GetKeyState)(int DikCode);               // 1:押されている（DirectInput のキーコードで聞く）
    int  (*GetMouseButtons)(void);                  // MOUSE_INPUT_* のビット
    void (*GetCursorPos)(int* X, int* Y);           // ウィンドウ内の座標
    void (*SetCursorPos)(int X, int Y);
    void (*SetCursorVisible)(int Visible);          // 1:表示 0:非表示
    int  (*IsMouseInClient)(void);                  // ウィンドウがアクティブで、カーソルがウィンドウ内なら 1
};

// バックエンドを設定する（nullptr で解除。解除中は、すべて「入力なし」を返す）
void Input_SetBackend(const InputBackend* Backend);

// 履歴・ホイール・表示フラグを初期状態に戻す
void Input_Reset(void);

// イベントの受け口（GLFW のコールバックから呼ぶ）。Button は MOUSE_INPUT_LEFT / RIGHT / MIDDLE
void Input_OnMouseButton(int Button, int IsDown, int X, int Y);
// タッチの今の状態を追加する( 離れた点は含めない )。履歴はここで作る
void Input_AddTouchData(const TOUCHINPUTDATA& Data);
// Offset はノッチ単位（1.0 = WHEEL_DELTA）。向きは Windows のメッセージと同じ（上と右が正）
void Input_OnScroll(double YOffset);
void Input_OnHScroll(double XOffset);

// ------------------------------------------------------------------------------------------------
// ジョイパッド（input_joypad.cpp）
// ------------------------------------------------------------------------------------------------
// 装置の読み取り口。Id は 0 ～ INPUT_JOYPAD_ID_NUM-1（装置側の番号で、公開関数のパッド番号とは別）。
// 返したポインタは、次の呼び出しで無効になることがある（読み取り中に切断が分かる場合がある）。
#define INPUT_JOYPAD_ID_NUM 16

// 軸の種類（値の順は、GLFW が軸を並べる順）
#define INPUT_JOYPAD_AXIS_X         0
#define INPUT_JOYPAD_AXIS_Y         1
#define INPUT_JOYPAD_AXIS_Z         2
#define INPUT_JOYPAD_AXIS_RX        3
#define INPUT_JOYPAD_AXIS_RY        4
#define INPUT_JOYPAD_AXIS_RZ        5
#define INPUT_JOYPAD_AXIS_SLIDER    6
#define INPUT_JOYPAD_AXIS_MAX       32      // 種類を扱う軸の数の上限

struct InputJoypadBackend
{
    int (*IsPresent)(int Id);                                   // 接続されていれば 1
    const char* (*GetGUID)(int Id);                             // GLFW 形式の GUID（32 文字）
    const float* (*GetAxes)(int Id, int* Count);                // GLFW 形式の軸の値（-1.0 ～ 1.0）
    const unsigned char* (*GetButtons)(int Id, int* Count);     // Count は、ハットの分を含まないボタンの数
    const unsigned char* (*GetHats)(int Id, int* Count);        // GLFW_HAT_* と同じビット（上:1 右:2 下:4 左:8）
    unsigned int (*GetTimeMs)(void);                            // ミリ秒単位の時刻
    // GetAxes の順の軸の種類（INPUT_JOYPAD_AXIS_*）。戻り値は軸の数で、分からなければ 0。nullptr でもよい
    int (*GetAxisKinds)(int Id, int* Kinds, int MaxNum);
    // XInput のパッドの振動（値は 0 ～ 65535）。以下の 3 つは nullptr でもよい
    void (*SetVibration)(int Id, unsigned short LeftMotorSpeed, unsigned short RightMotorSpeed);
    int (*IsActive)(void);                                      // ウィンドウがアクティブなら 1
    int (*GetAlwaysRun)(void);                                  // SetAlwaysRunFlag が TRUE なら 1
};

// 読み取り口を設定して、パッドを調べ直す（nullptr で解除。解除中は、パッドの数が 0 になる）
void Input_SetJoypadBackend(const InputJoypadBackend* Backend);
// 今の読み取り口を得る（設定されていれば 1。テストで、差し替えた後に戻すために使う）
int Input_GetJoypadBackend(InputJoypadBackend* Backend);
// 接続が変わった通知。フラグを立てるだけで、調べ直しは Input_ProcessJoypadChange で行う
void Input_OnJoypadConnectionChange(void);
// 通知が来ていたら ReSetupJoypad を呼ぶ（ProcessMessage の中で呼ぶ。本家と同じ）
void Input_ProcessJoypadChange(void);
// 振動の時間切れと、装置への反映（ProcessMessage の中で呼ぶ）
void Input_ProcessJoypadVibration(void);

// XInput のパッドのうち、Order 番目（0 から）の装置を振動させる（input_joypad_axis_win.cpp）
void Input_SetXInputVibration(int Order, unsigned short LeftMotorSpeed, unsigned short RightMotorSpeed);

// 名前と GUID（GLFW の形式）が同じ装置の軸の種類を、GLFW の軸の順で得る（input_joypad_axis_win.cpp）。
// 戻り値は軸の数。分からなければ 0
int Input_FindJoypadAxisKinds(const char* Name, const char* Guid, int* Kinds, int MaxNum);

// ------------------------------------------------------------------------------------------------
// 文字入力（input_string.cpp）
// ------------------------------------------------------------------------------------------------
// 文字バッファを空にする
void InputString_Reset(void);
// UTF-16 の1単位を文字バッファに追加する（満杯なら -1）。受け口はこれで渡す
int InputString_StockUTF16(unsigned short Code);
// 文字バッファが満杯なら 1
int InputString_IsFull(void);
// 1文字を取り出す（戻り値は単位の数 0～2。サロゲートペアが片方だけなら、取り出さずに 0）
int InputString_GetOneCharUTF16(unsigned short* Char);

// ------------------------------------------------------------------------------------------------
// 文字列の入力ハンドル（input_key_handle.cpp）
// ------------------------------------------------------------------------------------------------
// 1つのハンドルのデータ（位置と長さは UTF-16 の単位）
struct InputKeyInputData
{
    int UseFlag;
    int ID;                             // 照合 ID
    int EndFlag;                        // 入力が終了していれば 1
    int CancellFlag;                    // 入力がキャンセルされていれば 1
    int StrLength;
    int MaxStrLength;
    int SelectStart;                    // 選択していないときは -1
    int SelectEnd;
    int DrawStartPos;
    int Point;                          // カーソルの位置
    unsigned short* Buffer;
    int CancelValidFlag;
    int SingleCharOnlyFlag;
    int NumCharOnlyFlag;
    int DoubleCharOnlyFlag;
    int EnableNewLineFlag;
    int DrawAreaValidFlag;
    int DrawAreaX1, DrawAreaY1, DrawAreaX2, DrawAreaY2;
};

// 全部のハンドルに共通の設定
struct InputKeyInputSetting
{
    unsigned int Color[23];             // DX_KEYINPSTRCOLOR_* の順
    int ColorEnable[23];
    int EndCharaMode;
    int CBrinkFlag;
    int CBrinkCount;
    int CBrinkWait;
    int CBrinkDrawFlag;
    int ActiveInputHandle;              // アクティブなハンドル（無ければ -1）
    int IMEInputMaxLength;              // IME で一度に入力できる最大文字数（0 は制限なし）
    int IMEInputStringMaxLengthIMESync; // IME の最大文字数を MakeKeyInput に合わせるか
};

// 全部のハンドルを消して、設定を既定値にする
void InputKeyInput_Reset(void);
// 今の設定と、ハンドルのデータ（無効なハンドルは nullptr）。描画の関数とテストが使う
const InputKeyInputSetting* InputKeyInput_GetSetting(void);
InputKeyInputData* InputKeyInput_GetData(int InputHandle);
// カーソル点滅の処理を最初に戻す／アクティブなハンドルをなくす（編集の処理が使う）
void InputKeyInput_ResetCursorBrinkCount(void);
void InputKeyInput_ClearActive(void);

// IME の状態（OS ごとに実装する。Windows は input_string_win.cpp。Windows 以外は input_string.cpp が未使用として返す）
struct InputIMEState
{
    const unsigned short* InputString;          // 入力中の文字列（UTF-16、終端 0）
    int InputPoint;                             // カーソルの位置（文字単位）
    const int* ClauseData;                      // 文節の位置
    int ClauseNum;
    const unsigned char* CharAttr;              // 文字の属性
    int CharAttrNum;
    int CandidateNum;                           // 変換候補の数
    const unsigned short* const* CandidateStrings;
    int CandidateSelection;
};
// IME を使うかの状態を OS に反映する（本家 RefreshIMEFlag）
void Input_IME_Refresh(int NewUseFlag, int Always);
// OS に設定している IME の使用状態（テスト用）
int Input_IME_IsEnabled(void);
// IME を使っていなければ nullptr
const InputIMEState* Input_IME_GetState(void);
// 入力モードの文字列（UTF-16、128 単位以内）。IME を使っていなければ -1
int Input_IME_GetModeStr(unsigned short* Buffer);
// 入力中の文字列を変える
void Input_IME_SetCompositionString(const unsigned short* String);

// 文字の受け口。OS ごとに実装する（Windows は input_string_win.cpp）
void Input_AttachCharReceiver(void* GlfwWindow);
void Input_DetachCharReceiver(void);

// ウィンドウ側の組み込み（input_glfw.cpp）
void Input_AttachWindow(void* GlfwWindow);   // Window_Init の後に呼ぶ
void Input_DetachWindow(void);               // Window_End の前に呼ぶ






