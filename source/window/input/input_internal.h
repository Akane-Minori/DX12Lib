#pragma once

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
// Offset はノッチ単位（1.0 = WHEEL_DELTA）。向きは Windows のメッセージと同じ（上と右が正）
void Input_OnScroll(double YOffset);
void Input_OnHScroll(double XOffset);

// ウィンドウ側の組み込み（input_glfw.cpp）
void Input_AttachWindow(void* GlfwWindow);   // Window_Init の後に呼ぶ
void Input_DetachWindow(void);               // Window_End の前に呼ぶ

