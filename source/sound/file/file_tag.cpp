#include "../sound.h"

// stb_vorbis は、宣言だけを読む（実装は sound_vorbis.cpp）
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#undef STB_VORBIS_HEADER_ONLY

#include <climits>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

// ------------------------------------------------------------------------------------------------
// ファイルを丸ごと読む（パスは UTF-8。Windows ではワイド文字に直して開く）
// ------------------------------------------------------------------------------------------------
static int Tag_ReadWholeFile(const char* Path, std::vector<unsigned char>* Out)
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

// Ogg Vorbis として開く
//   ファイルが読めなければ -1。読めたら 0（Ogg Vorbis でなければ、*ppVorbis は nullptr）
//   Data は、stb_vorbis を閉じるまで生かしておく
static int Tag_OpenOggVorbis(const char* FileName, std::vector<unsigned char>* Data, stb_vorbis** ppVorbis)
{
    *ppVorbis = nullptr;
    if (Tag_ReadWholeFile(FileName, Data) != 0) return -1;
    if (Data->empty() || Data->size() > (size_t)INT_MAX) return 0;

    int error = 0;
    *ppVorbis = stb_vorbis_open_memory(&(*Data)[0], (int)Data->size(), &error, nullptr);
    return 0;
}

// 文字列をバッファに入れる（入りきらなければ、UTF-8 の文字の途中で切れないように詰めて、ヌル文字を付ける）
static void Tag_CopyString(const char* Src, size_t Length, char* Buffer, size_t BufferBytes)
{
    if (Buffer == nullptr || BufferBytes == 0) return;

    size_t n = BufferBytes - 1;
    if (Length < n) n = Length;
    if (n < Length)
    {
        while (n > 0 && ((unsigned char)Src[n] & 0xC0) == 0x80) n--;
    }
    if (n > 0) std::memcpy(Buffer, Src, n);
    Buffer[n] = '\0';
}

// ------------------------------------------------------------------------------------------------
// Ogg ファイルのコメント情報
// ------------------------------------------------------------------------------------------------

// コメントの数を取得する（ファイルが開けない、Ogg Vorbis でないときは -1）
int GetOggCommentNum(const char* FileName)
{
    std::vector<unsigned char> data;
    stb_vorbis* vorbis = nullptr;
    if (Tag_OpenOggVorbis(FileName, &data, &vorbis) != 0) return -1;
    if (vorbis == nullptr) return -1;

    const int num = stb_vorbis_get_comment(vorbis).comment_list_length;
    stb_vorbis_close(vorbis);
    return num;
}

// コメントを取得する（「名前=値」の形のコメントを、最初の = で、名前と値に分ける）
//   ファイルが開ければ 0（本家と同じ）。開けなければ -1
//   番号が範囲外のときや、Ogg Vorbis でないときは、バッファを空の文字列にする
int GetOggComment(const char* FileName, int CommentIndex, char* CommentNameBuffer, size_t CommentNameBufferBytes, char* CommentBuffer, size_t CommentBufferBytes)
{
    std::vector<unsigned char> data;
    stb_vorbis* vorbis = nullptr;
    if (Tag_OpenOggVorbis(FileName, &data, &vorbis) != 0) return -1;

    const char* comment = nullptr;
    if (vorbis != nullptr)
    {
        const stb_vorbis_comment info = stb_vorbis_get_comment(vorbis);
        if (CommentIndex >= 0 && CommentIndex < info.comment_list_length) comment = info.comment_list[CommentIndex];
    }

    if (comment == nullptr)
    {
        Tag_CopyString("", 0, CommentNameBuffer, CommentNameBufferBytes);
        Tag_CopyString("", 0, CommentBuffer, CommentBufferBytes);
    }
    else
    {
        const char* equal = std::strchr(comment, '=');
        if (equal == nullptr)
        {
            Tag_CopyString(comment, std::strlen(comment), CommentNameBuffer, CommentNameBufferBytes);
            Tag_CopyString("", 0, CommentBuffer, CommentBufferBytes);
        }
        else
        {
            Tag_CopyString(comment, (size_t)(equal - comment), CommentNameBuffer, CommentNameBufferBytes);
            Tag_CopyString(equal + 1, std::strlen(equal + 1), CommentBuffer, CommentBufferBytes);
        }
    }

    if (vorbis != nullptr) stb_vorbis_close(vorbis);
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 文字列の長さを渡す版（本家と同じく、長さ分だけを切り出して、終わりに 0 を付けた複製を作り、本体を呼ぶ。文字列が NULL なら -1）
// ------------------------------------------------------------------------------------------------
int GetOggCommentNumWithStrLen(const char* FileName, size_t FileNameLength)
{
    if (FileName == nullptr) return -1;
    const std::string name(FileName, FileNameLength);
    return GetOggCommentNum(name.c_str());
}

int GetOggCommentWithStrLen(const char* FileName, size_t FileNameLength, int CommentIndex, char* CommentNameBuffer, size_t CommentNameBufferBytes, char* CommentBuffer, size_t CommentBufferBytes)
{
    if (FileName == nullptr) return -1;
    const std::string name(FileName, FileNameLength);
    return GetOggComment(name.c_str(), CommentIndex, CommentNameBuffer, CommentNameBufferBytes, CommentBuffer, CommentBufferBytes);
}
