#include "../sound.h"
#include "../sound_internal.h"
#include <cstdio>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif


// ------------------------------------------------------------------------------------------------
// 読み込み
// ------------------------------------------------------------------------------------------------

// ファイルを丸ごと読む（パスは UTF-8。Windows ではワイド文字に直して開く）
int Music_ReadWholeFile(const char* Path, std::vector<unsigned char>* Out)
{
    if (Path == nullptr) return -1;

    FILE* fp = nullptr;
#ifdef _WIN32
    const int count = MultiByteToWideChar(CP_UTF8, 0, Path, -1, nullptr, 0);
    if (count <= 0) return -1;
    std::wstring wide((size_t)count, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, Path, -1, &wide[0], count);
    fp = _wfopen(wide.c_str(), L"rb");
#else
    fp = std::fopen(Path, "rb");
#endif
    if (fp == nullptr) return -1;

    std::fseek(fp, 0, SEEK_END);
    const long size = std::ftell(fp);
    std::fseek(fp, 0, SEEK_SET);
    if (size < 0)
    {
        std::fclose(fp);
        return -1;
    }

    Out->resize((size_t)size);
    if (size > 0 && std::fread(&(*Out)[0], 1, (size_t)size, fp) != (size_t)size)
    {
        std::fclose(fp);
        return -1;
    }
    std::fclose(fp);
    return 0;
}
