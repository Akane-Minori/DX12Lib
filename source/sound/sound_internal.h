#pragma once

#include "miniaudio.h"

// オーディオエンジン（sound.cpp で定義）
// 使えるのは、Sound_Init が成功してから Sound_End までの間だけ
extern ma_engine g_SoundEngine;

int Sound_Init();
int Sound_End();
