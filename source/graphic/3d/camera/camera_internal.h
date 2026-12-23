#pragma once

#include "../../../system/types.h"

// カメラの内部用の関数

// DxLib_Init のとき：設定を初期値にする
void Camera_Initialize();
// 描画先が変わったとき：カメラを既定の状態にする( 本家の SetDrawScreen、SetGraphMode と同じ )
void Camera_SetupDefault();

// 2D 描画の変換行列。Out には、設定が無ければ単位行列が入る。戻り値は、SetTransformTo2D で設定されているか
bool Camera_Get2DMatrix( MATRIX *Out );

// ワールド、ビュー、射影、ビューポートの行列を設定するたびに変わる番号( 3D の描画のバッチを分けるため )
unsigned int Camera_GetMatrixSerial();
