#pragma once

// 現在のブレンドモードを取得する(内部専用、primitive.cpp/image.cppから呼ぶ)
int DrawSetting_GetBlendMode();
// 現在のブレンドパラメータ(0~255)を取得する(内部専用)
int DrawSetting_GetBlendParam();
