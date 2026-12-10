#pragma once
// Visual Studio のプロジェクトから使うときは、必要な .lib をここで指定する
#if defined(_MSC_VER) && !defined(DX12LIB_NO_AUTOLINK)
#ifdef _DEBUG
#pragma comment(lib, "DX12Library_d.lib")
#pragma comment(lib, "glfw3_d.lib")
#else
#pragma comment(lib, "DX12Library.lib")
#pragma comment(lib, "glfw3.lib")
#endif
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "ole32.lib")
#endif

#include "system/system.h"

#include "graphic/graphic.h"

#include "window/window.h"

#include "sound/sound.h"
