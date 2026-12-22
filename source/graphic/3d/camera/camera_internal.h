#pragma once

// カメラの内部用の関数

// DxLib_Init のとき：設定を初期値にする
void Camera_Initialize();
// 描画先が変わったとき：カメラを既定の状態にする( 本家の SetDrawScreen、SetGraphMode と同じ )
void Camera_SetupDefault();
