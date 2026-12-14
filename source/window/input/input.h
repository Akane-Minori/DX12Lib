#pragma once

#include <stddef.h>



// CheckHitKeyAll で調べる入力タイプ
#define DX_CHECKINPUT_KEY 0x0001 // キー入力を調べる
#define DX_CHECKINPUT_PAD 0x0002 // パッド入力を調べる
#define DX_CHECKINPUT_MOUSE 0x0004 // マウスボタン入力を調べる
#define DX_CHECKINPUT_ALL (DX_CHECKINPUT_KEY | DX_CHECKINPUT_PAD | DX_CHECKINPUT_MOUSE) // すべての入力を調べる

// パッド入力取得パラメータ
#define DX_INPUT_KEY_PAD1 0x1001 // キー入力とパッド１入力
#define DX_INPUT_PAD1 0x0001 // パッド１入力
#define DX_INPUT_PAD2 0x0002 // パッド２入力
#define DX_INPUT_PAD3 0x0003 // パッド３入力
#define DX_INPUT_PAD4 0x0004 // パッド４入力
#define DX_INPUT_PAD5 0x0005 // パッド５入力
#define DX_INPUT_PAD6 0x0006 // パッド６入力
#define DX_INPUT_PAD7 0x0007 // パッド７入力
#define DX_INPUT_PAD8 0x0008 // パッド８入力
#define DX_INPUT_PAD9 0x0009 // パッド９入力
#define DX_INPUT_PAD10 0x000a // パッド１０入力
#define DX_INPUT_PAD11 0x000b // パッド１１入力
#define DX_INPUT_PAD12 0x000c // パッド１２入力
#define DX_INPUT_PAD13 0x000d // パッド１３入力
#define DX_INPUT_PAD14 0x000e // パッド１４入力
#define DX_INPUT_PAD15 0x000f // パッド１５入力
#define DX_INPUT_PAD16 0x0010 // パッド１６入力
#define DX_INPUT_KEY 0x1000 // キー入力

// 入力文字列の色の種類
#define DX_KEYINPSTRCOLOR_NORMAL_STR 0
#define DX_KEYINPSTRCOLOR_NORMAL_STR_EDGE 1
#define DX_KEYINPSTRCOLOR_NORMAL_CURSOR 2
#define DX_KEYINPSTRCOLOR_SELECT_STR 3
#define DX_KEYINPSTRCOLOR_SELECT_STR_EDGE 4
#define DX_KEYINPSTRCOLOR_SELECT_STR_BACK 5
#define DX_KEYINPSTRCOLOR_IME_STR 6
#define DX_KEYINPSTRCOLOR_IME_STR_EDGE 7
#define DX_KEYINPSTRCOLOR_IME_STR_BACK 8
#define DX_KEYINPSTRCOLOR_IME_CURSOR 9
#define DX_KEYINPSTRCOLOR_IME_LINE 10
#define DX_KEYINPSTRCOLOR_IME_SELECT_STR 11
#define DX_KEYINPSTRCOLOR_IME_SELECT_STR_EDGE 12
#define DX_KEYINPSTRCOLOR_IME_SELECT_STR_BACK 13
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_STR 14
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_STR_EDGE 15
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR 16
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR_EDGE 17
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR_BACK 18
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_EDGE 19
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_BACK 20
#define DX_KEYINPSTRCOLOR_IME_MODE_STR 21
#define DX_KEYINPSTRCOLOR_IME_MODE_STR_EDGE 22
#define DX_KEYINPSTRCOLOR_NUM 23

// 文字数が限界のときに、末尾で入力した場合の処理
#define DX_KEYINPSTR_ENDCHARAMODE_OVERWRITE 0 // 最後の文字を上書き（既定）
#define DX_KEYINPSTR_ENDCHARAMODE_NOTCHANGE 1 // 何も変えない

// ゲームコントローラータイプ
#define DX_PADTYPE_OTHER 0 
#define DX_PADTYPE_XBOX_360 1 
#define DX_PADTYPE_XBOX_ONE 2 
#define DX_PADTYPE_DUAL_SHOCK_3 3 
#define DX_PADTYPE_DUAL_SHOCK_4 4 
#define DX_PADTYPE_DUAL_SENSE 5 
#define DX_PADTYPE_SWITCH_JOY_CON_L 6 
#define DX_PADTYPE_SWITCH_JOY_CON_R 7 
#define DX_PADTYPE_SWITCH_PRO_CTRL 8 
#define DX_PADTYPE_SWITCH_HORI_PAD 9 
#define DX_PADTYPE_NUM 10 

// タッチの同時接触検出対応最大数
#define TOUCHINPUTPOINT_MAX 16 

// パッド入力定義
#define PAD_INPUT_DOWN 0x00000001 // ↓チェックマスク
#define PAD_INPUT_LEFT 0x00000002 // ←チェックマスク
#define PAD_INPUT_RIGHT 0x00000004 // →チェックマスク
#define PAD_INPUT_UP 0x00000008 // ↑チェックマスク
#define PAD_INPUT_A 0x00000010 // Ａボタンチェックマスク
#define PAD_INPUT_B 0x00000020 // Ｂボタンチェックマスク
#define PAD_INPUT_C 0x00000040 // Ｃボタンチェックマスク
#define PAD_INPUT_X 0x00000080 // Ｘボタンチェックマスク
#define PAD_INPUT_Y 0x00000100 // Ｙボタンチェックマスク
#define PAD_INPUT_Z 0x00000200 // Ｚボタンチェックマスク
#define PAD_INPUT_L 0x00000400 // Ｌボタンチェックマスク
#define PAD_INPUT_R 0x00000800 // Ｒボタンチェックマスク
#define PAD_INPUT_START 0x00001000 // ＳＴＡＲＴボタンチェックマスク
#define PAD_INPUT_M 0x00002000 // Ｍボタンチェックマスク
#define PAD_INPUT_D 0x00004000 
#define PAD_INPUT_F 0x00008000 
#define PAD_INPUT_G 0x00010000 
#define PAD_INPUT_H 0x00020000 
#define PAD_INPUT_I 0x00040000 
#define PAD_INPUT_J 0x00080000 
#define PAD_INPUT_K 0x00100000 
#define PAD_INPUT_LL 0x00200000 
#define PAD_INPUT_N 0x00400000 
#define PAD_INPUT_O 0x00800000 
#define PAD_INPUT_P 0x01000000 
#define PAD_INPUT_RR 0x02000000 
#define PAD_INPUT_S 0x04000000 
#define PAD_INPUT_T 0x08000000 
#define PAD_INPUT_U 0x10000000 
#define PAD_INPUT_V 0x20000000 
#define PAD_INPUT_W 0x40000000 
#define PAD_INPUT_XX 0x80000000 

#define PAD_INPUT_1 0x00000010 
#define PAD_INPUT_2 0x00000020 
#define PAD_INPUT_3 0x00000040 
#define PAD_INPUT_4 0x00000080 
#define PAD_INPUT_5 0x00000100 
#define PAD_INPUT_6 0x00000200 
#define PAD_INPUT_7 0x00000400 
#define PAD_INPUT_8 0x00000800 
#define PAD_INPUT_9 0x00001000 
#define PAD_INPUT_10 0x00002000 
#define PAD_INPUT_11 0x00004000 
#define PAD_INPUT_12 0x00008000 
#define PAD_INPUT_13 0x00010000 
#define PAD_INPUT_14 0x00020000 
#define PAD_INPUT_15 0x00040000 
#define PAD_INPUT_16 0x00080000 
#define PAD_INPUT_17 0x00100000 
#define PAD_INPUT_18 0x00200000 
#define PAD_INPUT_19 0x00400000 
#define PAD_INPUT_20 0x00800000 
#define PAD_INPUT_21 0x01000000 
#define PAD_INPUT_22 0x02000000 
#define PAD_INPUT_23 0x04000000 
#define PAD_INPUT_24 0x08000000 
#define PAD_INPUT_25 0x10000000 
#define PAD_INPUT_26 0x20000000 
#define PAD_INPUT_27 0x40000000 
#define PAD_INPUT_28 0x80000000 

// XInputボタン入力定義
#define XINPUT_BUTTON_DPAD_UP 0 // デジタル方向ボタン上
#define XINPUT_BUTTON_DPAD_DOWN 1 // デジタル方向ボタン下
#define XINPUT_BUTTON_DPAD_LEFT 2 // デジタル方向ボタン左
#define XINPUT_BUTTON_DPAD_RIGHT 3 // デジタル方向ボタン右
#define XINPUT_BUTTON_START 4 // STARTボタン
#define XINPUT_BUTTON_BACK 5 // BACKボタン
#define XINPUT_BUTTON_LEFT_THUMB 6 // 左スティック押し込み
#define XINPUT_BUTTON_RIGHT_THUMB 7 // 右スティック押し込み
#define XINPUT_BUTTON_LEFT_SHOULDER 8 // LBボタン
#define XINPUT_BUTTON_RIGHT_SHOULDER 9 // RBボタン
#define XINPUT_BUTTON_A 12 // Aボタン
#define XINPUT_BUTTON_B 13 // Bボタン
#define XINPUT_BUTTON_X 14 // Xボタン
#define XINPUT_BUTTON_Y 15 // Yボタン

// マウス入力定義
#define MOUSE_INPUT_LEFT 0x0001 // マウス左ボタン
#define MOUSE_INPUT_RIGHT 0x0002 // マウス右ボタン
#define MOUSE_INPUT_MIDDLE 0x0004 // マウス中央ボタン
#define MOUSE_INPUT_1 0x0001 // マウス１ボタン
#define MOUSE_INPUT_2 0x0002 // マウス２ボタン
#define MOUSE_INPUT_3 0x0004 // マウス３ボタン
#define MOUSE_INPUT_4 0x0008 // マウス４ボタン
#define MOUSE_INPUT_5 0x0010 // マウス５ボタン
#define MOUSE_INPUT_6 0x0020 // マウス６ボタン
#define MOUSE_INPUT_7 0x0040 // マウス７ボタン
#define MOUSE_INPUT_8 0x0080 // マウス８ボタン

// マウスのログ情報タイプ
#define MOUSE_INPUT_LOG_DOWN 0 // ボタンを押した
#define MOUSE_INPUT_LOG_UP 1 // ボタンを離した

// キー定義
#define KEY_INPUT_BACK 0x0E // BackSpaceキーD_DIK_BACK
#define KEY_INPUT_TAB 0x0F // TabキーD_DIK_TAB
#define KEY_INPUT_RETURN 0x1C // EnterキーD_DIK_RETURN

#define KEY_INPUT_LSHIFT 0x2A // 左ShiftキーD_DIK_LSHIFT
#define KEY_INPUT_RSHIFT 0x36 // 右ShiftキーD_DIK_RSHIFT
#define KEY_INPUT_LCONTROL 0x1D // 左CtrlキーD_DIK_LCONTROL
#define KEY_INPUT_RCONTROL 0x9D // 右CtrlキーD_DIK_RCONTROL
#define KEY_INPUT_ESCAPE 0x01 // EscキーD_DIK_ESCAPE
#define KEY_INPUT_SPACE 0x39 // スペースキーD_DIK_SPACE
#define KEY_INPUT_PGUP 0xC9 // PageUpキーD_DIK_PGUP
#define KEY_INPUT_PGDN 0xD1 // PageDownキーD_DIK_PGDN
#define KEY_INPUT_END 0xCF // EndキーD_DIK_END
#define KEY_INPUT_HOME 0xC7 // HomeキーD_DIK_HOME
#define KEY_INPUT_LEFT 0xCB // 左キーD_DIK_LEFT
#define KEY_INPUT_UP 0xC8 // 上キーD_DIK_UP
#define KEY_INPUT_RIGHT 0xCD // 右キーD_DIK_RIGHT
#define KEY_INPUT_DOWN 0xD0 // 下キーD_DIK_DOWN
#define KEY_INPUT_INSERT 0xD2 // InsertキーD_DIK_INSERT
#define KEY_INPUT_DELETE 0xD3 // DeleteキーD_DIK_DELETE

#define KEY_INPUT_MINUS 0x0C // －キーD_DIK_MINUS
#define KEY_INPUT_YEN 0x7D // ￥キーD_DIK_YEN
#define KEY_INPUT_PREVTRACK 0x90 // ＾キーD_DIK_PREVTRACK
#define KEY_INPUT_PERIOD 0x34 // ．キーD_DIK_PERIOD
#define KEY_INPUT_SLASH 0x35 // ／キーD_DIK_SLASH
#define KEY_INPUT_LALT 0x38 // 左AltキーD_DIK_LALT
#define KEY_INPUT_RALT 0xB8 // 右AltキーD_DIK_RALT
#define KEY_INPUT_SCROLL 0x46 // ScrollLockキーD_DIK_SCROLL
#define KEY_INPUT_SEMICOLON 0x27 // ；キーD_DIK_SEMICOLON
#define KEY_INPUT_COLON 0x92 // ：キーD_DIK_COLON
#define KEY_INPUT_LBRACKET 0x1A // ［キーD_DIK_LBRACKET
#define KEY_INPUT_RBRACKET 0x1B // ］キーD_DIK_RBRACKET
#define KEY_INPUT_AT 0x91 // ＠キーD_DIK_AT
#define KEY_INPUT_BACKSLASH 0x2B // ＼キーD_DIK_BACKSLASH
#define KEY_INPUT_COMMA 0x33 // ，キーD_DIK_COMMA
#define KEY_INPUT_KANJI 0x94 // 漢字キーD_DIK_KANJI
#define KEY_INPUT_CONVERT 0x79 // 変換キーD_DIK_CONVERT
#define KEY_INPUT_NOCONVERT 0x7B // 無変換キーD_DIK_NOCONVERT
#define KEY_INPUT_KANA 0x70 // カナキーD_DIK_KANA
#define KEY_INPUT_APPS 0xDD // アプリケーションメニューキーD_DIK_APPS
#define KEY_INPUT_CAPSLOCK 0x3A // CaspLockキーD_DIK_CAPSLOCK
#define KEY_INPUT_SYSRQ 0xB7 // PrintScreenキーD_DIK_SYSRQ
#define KEY_INPUT_PAUSE 0xC5 // PauseBreakキーD_DIK_PAUSE
#define KEY_INPUT_LWIN 0xDB // 左WinキーD_DIK_LWIN
#define KEY_INPUT_RWIN 0xDC // 右WinキーD_DIK_RWIN

#define KEY_INPUT_NUMLOCK 0x45 // テンキーNumLockキーD_DIK_NUMLOCK
#define KEY_INPUT_NUMPAD0 0x52 // テンキー０D_DIK_NUMPAD0
#define KEY_INPUT_NUMPAD1 0x4F // テンキー１D_DIK_NUMPAD1
#define KEY_INPUT_NUMPAD2 0x50 // テンキー２D_DIK_NUMPAD2
#define KEY_INPUT_NUMPAD3 0x51 // テンキー３D_DIK_NUMPAD3
#define KEY_INPUT_NUMPAD4 0x4B // テンキー４D_DIK_NUMPAD4
#define KEY_INPUT_NUMPAD5 0x4C // テンキー５D_DIK_NUMPAD5
#define KEY_INPUT_NUMPAD6 0x4D // テンキー６D_DIK_NUMPAD6
#define KEY_INPUT_NUMPAD7 0x47 // テンキー７D_DIK_NUMPAD7
#define KEY_INPUT_NUMPAD8 0x48 // テンキー８D_DIK_NUMPAD8
#define KEY_INPUT_NUMPAD9 0x49 // テンキー９D_DIK_NUMPAD9
#define KEY_INPUT_MULTIPLY 0x37 // テンキー＊キーD_DIK_MULTIPLY
#define KEY_INPUT_ADD 0x4E // テンキー＋キーD_DIK_ADD
#define KEY_INPUT_SUBTRACT 0x4A // テンキー－キーD_DIK_SUBTRACT
#define KEY_INPUT_DECIMAL 0x53 // テンキー．キーD_DIK_DECIMAL
#define KEY_INPUT_DIVIDE 0xB5 // テンキー／キーD_DIK_DIVIDE
#define KEY_INPUT_NUMPADENTER 0x9C // テンキーのエンターキーD_DIK_NUMPADENTER

#define KEY_INPUT_F1 0x3B // Ｆ１キーD_DIK_F1
#define KEY_INPUT_F2 0x3C // Ｆ２キーD_DIK_F2
#define KEY_INPUT_F3 0x3D // Ｆ３キーD_DIK_F3
#define KEY_INPUT_F4 0x3E // Ｆ４キーD_DIK_F4
#define KEY_INPUT_F5 0x3F // Ｆ５キーD_DIK_F5
#define KEY_INPUT_F6 0x40 // Ｆ６キーD_DIK_F6
#define KEY_INPUT_F7 0x41 // Ｆ７キーD_DIK_F7
#define KEY_INPUT_F8 0x42 // Ｆ８キーD_DIK_F8
#define KEY_INPUT_F9 0x43 // Ｆ９キーD_DIK_F9
#define KEY_INPUT_F10 0x44 // Ｆ１０キーD_DIK_F10
#define KEY_INPUT_F11 0x57 // Ｆ１１キーD_DIK_F11
#define KEY_INPUT_F12 0x58 // Ｆ１２キーD_DIK_F12

#define KEY_INPUT_A 0x1E // ＡキーD_DIK_A
#define KEY_INPUT_B 0x30 // ＢキーD_DIK_B
#define KEY_INPUT_C 0x2E // ＣキーD_DIK_C
#define KEY_INPUT_D 0x20 // ＤキーD_DIK_D
#define KEY_INPUT_E 0x12 // ＥキーD_DIK_E
#define KEY_INPUT_F 0x21 // ＦキーD_DIK_F
#define KEY_INPUT_G 0x22 // ＧキーD_DIK_G
#define KEY_INPUT_H 0x23 // ＨキーD_DIK_H
#define KEY_INPUT_I 0x17 // ＩキーD_DIK_I
#define KEY_INPUT_J 0x24 // ＪキーD_DIK_J
#define KEY_INPUT_K 0x25 // ＫキーD_DIK_K
#define KEY_INPUT_L 0x26 // ＬキーD_DIK_L
#define KEY_INPUT_M 0x32 // ＭキーD_DIK_M
#define KEY_INPUT_N 0x31 // ＮキーD_DIK_N
#define KEY_INPUT_O 0x18 // ＯキーD_DIK_O
#define KEY_INPUT_P 0x19 // ＰキーD_DIK_P
#define KEY_INPUT_Q 0x10 // ＱキーD_DIK_Q
#define KEY_INPUT_R 0x13 // ＲキーD_DIK_R
#define KEY_INPUT_S 0x1F // ＳキーD_DIK_S
#define KEY_INPUT_T 0x14 // ＴキーD_DIK_T
#define KEY_INPUT_U 0x16 // ＵキーD_DIK_U
#define KEY_INPUT_V 0x2F // ＶキーD_DIK_V
#define KEY_INPUT_W 0x11 // ＷキーD_DIK_W
#define KEY_INPUT_X 0x2D // ＸキーD_DIK_X
#define KEY_INPUT_Y 0x15 // ＹキーD_DIK_Y
#define KEY_INPUT_Z 0x2C // ＺキーD_DIK_Z

#define KEY_INPUT_0  0x0B // ０キーD_DIK_0
#define KEY_INPUT_1 0x02 // １キーD_DIK_1
#define KEY_INPUT_2 0x03 // ２キーD_DIK_2
#define KEY_INPUT_3 0x04 // ３キーD_DIK_3
#define KEY_INPUT_4 0x05 // ４キーD_DIK_4
#define KEY_INPUT_5 0x06 // ５キーD_DIK_5
#define KEY_INPUT_6 0x07 // ６キーD_DIK_6
#define KEY_INPUT_7 0x08 // ７キーD_DIK_7
#define KEY_INPUT_8 0x09 // ８キーD_DIK_8
#define KEY_INPUT_9 0x0A // ９キーD_DIK_9

// アスキーコントロールキーコード
#define CTRL_CODE_BS 0x08 // バックスペース
#define CTRL_CODE_TAB 0x09 // タブ
#define CTRL_CODE_CR 0x0d // 改行
#define CTRL_CODE_DEL 0x10 // ＤＥＬキー

#define CTRL_CODE_COPY 0x03 // コピー
#define CTRL_CODE_PASTE 0x16 // ペースト
#define CTRL_CODE_CUT 0x18 // カット
#define CTRL_CODE_ALL 0x01 // 全て選択

#define CTRL_CODE_LEFT 0x1d // ←キー
#define CTRL_CODE_RIGHT 0x1c // →キー
#define CTRL_CODE_UP 0x1e // ↑キー
#define CTRL_CODE_DOWN 0x1f // ↓キー

#define CTRL_CODE_HOME 0x1a // ＨＯＭＥボタン
#define CTRL_CODE_END 0x19 // ＥＮＤボタン
#define CTRL_CODE_PAGE_UP 0x17 // ＰＡＧＥ ＵＰ
#define CTRL_CODE_PAGE_DOWN 0x15 // ＰＡＧＥ ＤＯＷＮ

#define CTRL_CODE_ESC 0x1b // ＥＳＣキー
#define CTRL_CODE_CMP 0x20 // 制御コード敷居値


// ------------------------------------------------------------------------------------------------
// 公開関数（DxLib互換）
// ------------------------------------------------------------------------------------------------

// キーボード
int CheckHitKey(int KeyCode);                                   // 特定キーの入力状態を得る（押されていれば 1）
int CheckHitKeyAll(int CheckType = DX_CHECKINPUT_ALL);          // どれかの入力があれば、キーコード（マウスなら -1）。なければ 0
int GetHitKeyStateAll(char* KeyStateArray);                     // 256個分の押下状態（0 か 1）を取得する
// 256個分の押下の回数を更新する（配列は、初回に全て 0 にする。正:押され続けている回数  負:離されてからの回数）
int GetHitKeyStateAllEx(int* KeyStateArray);

// マウス
// タッチの情報( 本家の TOUCHINPUTPOINT、TOUCHINPUTDATA )。Windows の WM_TOUCH から入る値は、Device( 0 )、ID、座標、時間だけ
struct TOUCHINPUTPOINT
{
    unsigned long Device;
    unsigned long ID;
    int PositionX;
    int PositionY;
    float Pressure;
    float Orientation;
    float Tilt;
    int ToolType;
};
struct TOUCHINPUTDATA
{
    long long Time;
    unsigned int Source;
    int PointNum;
    TOUCHINPUTPOINT Point[TOUCHINPUTPOINT_MAX];
};

// タッチの履歴( 古いものから最大 120 件 )。PeekFlag が TRUE なら、取り出しても消さない
int GetTouchInputLogNum(void);
int ClearTouchInputLog(void);
TOUCHINPUTDATA GetTouchInputLogOne(int PeekFlag = 0);                        // 無ければ全て 0
int GetTouchInputLog(TOUCHINPUTDATA* TouchData, int GetNum, int PeekFlag = 0);   // 戻り値は取り出した数
// 触れ始めた点の履歴
int GetTouchInputDownLogNum(void);
int ClearTouchInputDownLog(void);
TOUCHINPUTPOINT GetTouchInputDownLogOne(int PeekFlag = 0);
int GetTouchInputDownLog(TOUCHINPUTPOINT* PointData, int GetNum, int PeekFlag = 0);
// 離した点の履歴
int GetTouchInputUpLogNum(void);
int ClearTouchInputUpLog(void);
TOUCHINPUTPOINT GetTouchInputUpLogOne(int PeekFlag = 0);
int GetTouchInputUpLog(TOUCHINPUTPOINT* PointData, int GetNum, int PeekFlag = 0);

int GetMousePoint(int* XBuf, int* YBuf);                        // ウィンドウ内の座標を取得する
int SetMousePoint(int PointX, int PointY);                      // ウィンドウ内の座標を設定する
int GetMouseInput(void);                                        // ボタンの状態（MOUSE_INPUT_* のビット）
int GetMouseInputLog2(int* Button, int* ClickX, int* ClickY, int* LogType, int LogDelete = 1);   // 押した・離した履歴を1件取得する（なければ -1）
int GetMouseInputLog(int* Button, int* ClickX, int* ClickY, int LogDelete = 1);                  // 押した履歴を1件取得する（なければ -1）
int GetMouseWheelRotVol(int CounterReset = 1);                  // 垂直ホイールの回転量（1ノッチ = 1）
int GetMouseHWheelRotVol(int CounterReset = 1);                 // 水平ホイールの回転量（右が正）
float GetMouseWheelRotVolF(int CounterReset = 1);               // 垂直ホイールの回転量（端数あり。リセットは 0 にする）
float GetMouseHWheelRotVolF(int CounterReset = 1);              // 水平ホイールの回転量（端数あり。リセットは 0 にする）
int SetMouseDispIgnoreMenuFlag(int IgnoreMenuFlag);             // メニューの表示状態を無視するか（メニューが無いので、表示状態は変わらない）
int SetMouseDispFlag(int DispFlag);                             // マウスカーソルの表示（1:表示 0:非表示 -1:変更せず現状を反映）

// XInput のジョイパッド入力情報
typedef struct tagXINPUT_STATE
{
    unsigned char Buttons[16];      // 添字は XINPUT_BUTTON_*（0:押されていない 1:押されている）
    unsigned char LeftTrigger;      // 左トリガー（0 ～ 255）
    unsigned char RightTrigger;     // 右トリガー（0 ～ 255）
    short ThumbLX;                  // 左スティックの横軸（-32768 ～ 32767）
    short ThumbLY;                  // 左スティックの縦軸（-32768 ～ 32767。上が正）
    short ThumbRX;                  // 右スティックの横軸（-32768 ～ 32767）
    short ThumbRY;                  // 右スティックの縦軸（-32768 ～ 32767。上が正）
} XINPUT_STATE;

// DirectInput 形式のジョイパッド入力情報
typedef struct tagDINPUT_JOYSTATE
{
    int X;                          // スティックの X 軸（-1000 ～ 1000）
    int Y;                          // スティックの Y 軸（-1000 ～ 1000）
    int Z;                          // スティックの Z 軸（-1000 ～ 1000）
    int Rx;                         // スティックの X 軸回転（-1000 ～ 1000）
    int Ry;                         // スティックの Y 軸回転（-1000 ～ 1000）
    int Rz;                         // スティックの Z 軸回転（-1000 ～ 1000）
    int Slider[2];                  // スライダー（0 ～ 65535）
    unsigned int POV[4];            // ハット（0xffffffff:入力なし 0:上 9000:右 18000:下 27000:左。斜めは中間の値）
    unsigned char Buttons[32];      // ボタン（押されていれば 128）
} DINPUT_JOYSTATE;

// ジョイパッド（InputType は DX_INPUT_PAD1 ～ DX_INPUT_PAD16。番号は XInput のパッドが先）
int GetJoypadNum(void);                                         // 接続されている数
int GetJoypadButtonNum(int InputType);                          // ボタンの数（XInput は 16）。番号が範囲外なら -1
int CheckJoypadXInput(int InputType);                           // XInput のパッドなら TRUE、違えば FALSE。番号が範囲外なら -1
int GetJoypadType(int InputType);                               // DX_PADTYPE_*（XInput は DX_PADTYPE_XBOX_ONE）。番号が範囲外なら -1
int GetJoypadXInputState(int InputType, XINPUT_STATE* XInputState);     // XInput の生の値。XInput でなければ -1（取得先は 0 で埋める）
int ReSetupJoypad(void);                                        // ジョイパッドを調べ直す（接続が変わると ProcessMessage の中で自動で行う）
int ReSetupInputSystem(void);                                   // 入力システムを初期化し直す（ホイールとマウスの履歴を空にして、パッドを調べ直す。常に 0）
int GetJoypadDirectInputState(int InputType, DINPUT_JOYSTATE* DInputState);  // DirectInput 形式の値。番号が範囲外か、取得先が NULL なら -1
int GetJoypadInputState(int InputType);                         // 方向とボタンの状態（PAD_INPUT_* のビット）。DX_INPUT_KEY を付けるとキーも反映する
int GetJoypadAnalogInput(int* XBuf, int* YBuf, int InputType);          // 左スティック（-1000 ～ 1000）
int GetJoypadAnalogInputRight(int* XBuf, int* YBuf, int InputType);     // 右スティック（XInput は Rx、Ry。他は Z、Rz）
int GetJoypadPOVState(int InputType, int POVNumber);            // ハットの角度（入力なし、エラーは -1）
// PadInput（PAD_INPUT_* のビット）に対応するキーを設定する（使わない所は -1）
// 振動（XInput のパッドだけ。Power は 0 ～ 1000、負なら前の強さ。Time はミリ秒で、負なら止めるまで）
// EffectIndex は 0:左 1:右。-1 は両方で、左は Power の 2 倍、右は 500 を超えた分の 2 倍の強さになる
int StartJoypadVibration(int InputType, int Power, int Time, int EffectIndex = -1);    // 振動できないパッドは -1
int StopJoypadVibration(int InputType, int EffectIndex = -1);
int SetUseJoypadVibrationFlag(int Flag);                        // 振動を使うか（既定 TRUE）

int SetJoypadInputToKeyInput(int InputType, int PadInput, int KeyInput1, int KeyInput2 = -1, int KeyInput3 = -1, int KeyInput4 = -1);

// ジョイパッドのデッドゾーン（方向入力の無効範囲。0.0 ～ 1.0 で、範囲外の値は収める。既定値は 0.35）
int SetJoypadDeadZone(int InputType, double Zone);              // 番号が範囲外でも 0
double GetJoypadDeadZone(int InputType);                        // 番号が範囲外なら -1.0
int SetJoypadDefaultDeadZoneAll(double Zone);                   // 全体の既定値。個別に変更したパッドは変えない
double GetJoypadDefaultDeadZoneAll(void);                       // 一度も設定されていなければ 0.0

// 待ち
int WaitKey(void);                                              // キー入力待ち（押されたキーのコード）

// 文字入力（文字コード形式は SetUseCharCodeFormat。2バイト以上の文字は、1バイトずつ返る）
// 本家と同じく、1文字分のバイトの後に 0 が 1 回返る。0 は「文字がない」と同じ値
char GetInputChar(int DeleteFlag);                              // 1バイト取り出す（なければ 0）
char GetInputCharWait(int DeleteFlag);                          // 0 以外が取れるまで待つ（終了要求が出たら 0）
// 1文字分を CharBuffer に取り出し、バイト数を返す（なければ 0。CharBuffer が NULL なら -1）。CharBuffer は 16 バイト以上
// 本家と同じ動き：2バイト以上の文字は、バイト数に末尾の 0 を含み、DeleteFlag が FALSE でなければ全部を取り除く。
// 1バイトの文字は 1 を返し、末尾に 0 は書かない。取り除いた後に 0 が残り、GetInputChar(TRUE) で取り除くまで 0 を返し続ける
int GetOneChar(char* CharBuffer, int DeleteFlag);
int GetOneCharWait(char* CharBuffer, int DeleteFlag);           // 取れるまで待つ（終了要求が出たら 0）
int ClearInputCharBuf(void);                                    // たまっている文字を捨てる
int StockInputChar(char CharCode);                              // 文字を1バイトずつ追加する（満杯なら捨てる。戻り値は常に 0）
int GetCtrlCodeCmp(char Char);                                  // 矢印、DEL、HOME、END、PAGE UP / DOWN の制御コードなら 1

// 文字列の入力ハンドル（入力の編集と描画は、まだ無い）
// 文字列の形式は SetUseCharCodeFormat。位置も、その形式で数える。最大の長さは UTF-16 の単位。無効なハンドルは -1
int InitKeyInput(void);                                         // 全部のハンドルを消す
int MakeKeyInput(size_t MaxStrLength, int CancelValidFlag, int SingleCharOnlyFlag, int NumCharOnlyFlag,
                 int DoubleCharOnlyFlag = 0, int EnableNewLineFlag = 0);
int DeleteKeyInput(int InputHandle);
int SetActiveKeyInput(int InputHandle);                         // 負の値で、アクティブをなくす
int GetActiveKeyInput(void);                                    // 無ければ -1
int CheckKeyInput(int InputHandle);                             // 0:入力中 1:終了 2:キャンセル
int ReStartKeyInput(int InputHandle);                           // 終了した入力を、入力中に戻す
int ProcessActKeyInput(void);                                   // アクティブな入力の編集（ProcessMessage が呼ぶ）

int SetKeyInputString(const char* String, int InputHandle);
int SetKeyInputStringWithStrLen(const char* String, size_t StringLength, int InputHandle);
int GetKeyInputString(char* StrBuffer, int InputHandle);
int SetKeyInputNumber(int Number, int InputHandle);             // 10 進の文字列にする
int GetKeyInputNumber(int InputHandle);                         // '.' があれば小数として読み、切り捨てる
int SetKeyInputNumberToFloat(float Number, int InputHandle);    // 小数点以下 6 桁の文字列にする
float GetKeyInputNumberToFloat(int InputHandle);

int SetKeyInputSelectArea(int SelectStart, int SelectEnd, int InputHandle);     // 両方 -1 で解除
int GetKeyInputSelectArea(int* SelectStart, int* SelectEnd, int InputHandle);   // 選択していないときは 0
int SetKeyInputDrawStartPos(int DrawStartPos, int InputHandle);                 // 戻り値は、収めた後の位置
int GetKeyInputDrawStartPos(int InputHandle);
int SetKeyInputCursorPosition(int Position, int InputHandle);
int GetKeyInputCursorPosition(int InputHandle);

// 次の設定は、描画の関数ができるまで、覚えるだけ
int SetKeyInputDrawArea(int x1, int y1, int x2, int y2, int InputHandle);
int SetKeyInputCursorBrinkTime(int Time);
int SetKeyInputCursorBrinkFlag(int Flag);
int SetKeyInputStringEndCharaMode(int EndCharaMode);            // DX_KEYINPSTR_ENDCHARAMODE_*
int SetKeyInputStringColor2(int TargetColor, unsigned int Color);   // DX_KEYINPSTRCOLOR_*
// まとめて設定する。-1 の引数は変えない（ただし IMESelectWinF、SelectStrBackColor、SelectStrColor、SelectStrEdgeColor は -1 だと既定値に戻る）。下位 32 ビットを使う
int SetKeyInputStringColor(unsigned long long NmlStr, unsigned long long NmlCur, unsigned long long IMEStrBack, unsigned long long IMECur,
                           unsigned long long IMELine, unsigned long long IMESelectStr, unsigned long long IMEModeStr, unsigned long long NmlStrE,
                           unsigned long long IMESelectStrE, unsigned long long IMEModeStrE, unsigned long long IMESelectWinE,
                           unsigned long long IMESelectWinF, unsigned long long SelectStrBackColor, unsigned long long SelectStrColor,
                           unsigned long long SelectStrEdgeColor, unsigned long long IMEStr, unsigned long long IMEStrE);
int ResetKeyInputStringColor2(int TargetColor);

// 日本語入力（input_key_handle.cpp）
int SetUseIMEFlag(int UseFlag);                                 // IME を使うか（既定 FALSE。初期化をまたいで残る）
int GetUseIMEFlag(void);
int SetInputStringMaxLengthIMESync(int Flag);                   // IME の最大文字数を MakeKeyInput に合わせるか
int SetIMEInputStringMaxLength(int Length);                     // IME で一度に入力できる最大文字数（0 は制限なし）
int GetIMEInputModeStr(char* GetBuffer);                        // IME の入力モードの文字列（IME を使っていなければ -1）
int SetIMEInputString(const char* String);                      // IME で入力中の文字列を変える（入力中でなければ何もしない）
int SetIMEInputStringWithStrLen(const char* String, size_t StringLength);

// IME で入力中の文字列の情報（文字列と位置は SetUseCharCodeFormat の形式。位置はバイト単位）
struct IMEINPUTCLAUSEDATA
{
    int Position;                       // 何バイト目から
    int Length;                         // 何バイトか
};
struct IMEINPUTDATA
{
    const char* InputString;            // 入力中の文字列
    int CursorPosition;                 // カーソルの位置（バイト単位）
    const IMEINPUTCLAUSEDATA* ClauseData;   // 文節の情報
    int ClauseNum;                      // 文節の数
    int SelectClause;                   // 選択中の文節（-1 はどの文節にも属さない）
    int CandidateNum;                   // 変換候補の数（0 は変換中ではない）
    const char** CandidateList;         // 変換候補の文字列
    int SelectCandidate;                // 選択中の変換候補
    int ConvertFlag;                    // 文字変換中か
};
// 入力中でなければ nullptr。次に呼ぶまで有効
const IMEINPUTDATA* GetIMEInputData(void);

