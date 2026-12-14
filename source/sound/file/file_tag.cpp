#include "../sound.h"
#include "../sound_internal.h"
#include "../../system/charcode/charcode.h"
#include "../../graphic/image/image_internal.h"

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

// Ogg Vorbis として開く
//   ファイルが読めなければ -1。読めたら 0（Ogg Vorbis でなければ、*ppVorbis は nullptr）
//   Data は、stb_vorbis を閉じるまで生かしておく
static int Tag_OpenOggVorbis(const char* FileName, std::vector<unsigned char>* Data, stb_vorbis** ppVorbis)
{
    *ppVorbis = nullptr;
    if (File_ReadWholeFile(FileName, Data) != 0) return -1;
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


// ------------------------------------------------------------------------------------------------
// MP3 ファイルのタグ情報( 本家の GetMP3TagInfo )
// ------------------------------------------------------------------------------------------------
namespace
{
    struct Mp3Text
    {
        char* Buffer;
        size_t Bytes;
    };

    // ID3v2 の文字列。Data[0] が文字コードで、Offset から文字列。戻り値は、終端を含めて読んだバイト数
    //   Data の後ろには、0 が 2 つ以上あること
    size_t Mp3_ReadText(const unsigned char* Data, size_t Size, const Mp3Text& Out, size_t Offset)
    {
        if (Offset > Size) return 0;

        int format = 0;
        size_t unit = 1, bom = 0;
        switch (Data[0])
        {
        case 0: format = DX_CHARCODEFORMAT_ASCII; break;
        case 1:
            format = (Offset + 1 < Size && Data[Offset] == 0xfe && Data[Offset + 1] == 0xff)
                ? DX_CHARCODEFORMAT_UTF16BE : DX_CHARCODEFORMAT_UTF16LE;
            unit = 2;
            bom = 2;
            break;
        case 2: format = DX_CHARCODEFORMAT_UTF16BE; unit = 2; break;
        case 3: format = DX_CHARCODEFORMAT_UTF8; break;
        default: return 0;
        }

        // ヌル終端までの長さ( Data の外は読まない )
        const size_t start = Offset + bom;
        std::vector<unsigned char> text;
        for (size_t i = start; i + unit <= Size; i += unit)
        {
            if (Data[i] == 0 && (unit == 1 || Data[i + 1] == 0)) break;
            text.insert(text.end(), Data + i, Data + i + unit);
        }
        const size_t length = text.size();
        text.push_back(0);
        text.push_back(0);

        if (Out.Buffer != nullptr && Out.Bytes > 0)
            ConvString((const char*)text.data(), -1, format, Out.Buffer, Out.Bytes, GetUseCharCodeFormat());
        return bom + length + unit;
    }

    // ID3v1 の固定長の項目( シフトJIS )
    void Mp3_ReadFixed(const unsigned char* Src, size_t Length, const Mp3Text& Out)
    {
        if (Out.Buffer == nullptr || Out.Bytes == 0) return;
        char text[31] = {};
        std::memcpy(text, Src, Length);
        ConvString(text, -1, DX_CHARCODEFORMAT_SHIFTJIS, Out.Buffer, Out.Bytes, GetUseCharCodeFormat());
    }

    size_t Mp3_Synchsafe(const unsigned char* p)
    {
        return ((size_t)(p[0] & 0x7f) << 21) | ((size_t)(p[1] & 0x7f) << 14) | ((size_t)(p[2] & 0x7f) << 7) | (size_t)(p[3] & 0x7f);
    }
}

int GetMP3TagInfo(const char* FileName, char* TitleBuffer, size_t TitleBufferBytes, char* ArtistBuffer, size_t ArtistBufferBytes,
    char* AlbumBuffer, size_t AlbumBufferBytes, char* YearBuffer, size_t YearBufferBytes, char* CommentBuffer, size_t CommentBufferBytes,
    char* TrackBuffer, size_t TrackBufferBytes, char* GenreBuffer, size_t GenreBufferBytes, int* PictureGrHandle)
{
    std::vector<unsigned char> file;
    if (File_ReadWholeFile(FileName, &file) != 0) return -1;
    if (PictureGrHandle != nullptr) *PictureGrHandle = -1;

    const Mp3Text title = { TitleBuffer, TitleBufferBytes };
    const Mp3Text artist = { ArtistBuffer, ArtistBufferBytes };
    const Mp3Text album = { AlbumBuffer, AlbumBufferBytes };
    const Mp3Text year = { YearBuffer, YearBufferBytes };
    const Mp3Text comment = { CommentBuffer, CommentBufferBytes };
    const Mp3Text track = { TrackBuffer, TrackBufferBytes };
    const Mp3Text genre = { GenreBuffer, GenreBufferBytes };

    bool found = false;

    // ID3v1( 末尾の 128 バイト )。本家と同じく、トラック番号とジャンルは書かない
    if (file.size() > 128)
    {
        const unsigned char* v1 = &file[file.size() - 128];
        if (std::memcmp(v1, "TAG", 3) == 0)
        {
            found = true;
            Mp3_ReadFixed(v1 + 3, 30, title);
            Mp3_ReadFixed(v1 + 33, 30, artist);
            Mp3_ReadFixed(v1 + 63, 30, album);
            // 本家は、年のバッファの大きさに、コメントのバッファの大きさを使う( 領域外に書かないように、小さいほうにする )
            const Mp3Text year1 = { YearBuffer, YearBufferBytes < CommentBufferBytes ? YearBufferBytes : CommentBufferBytes };
            Mp3_ReadFixed(v1 + 93, 4, year1);
            Mp3_ReadFixed(v1 + 97, 30, comment);
        }
    }

    // ID3v2( 先頭。v1 より優先する )
    if (file.size() >= 10 && std::memcmp(&file[0], "ID3", 3) == 0)
    {
        found = true;
        const int version = file[3];
        const unsigned char flags = file[5];
        const size_t tagSize = Mp3_Synchsafe(&file[6]) + 10;
        const size_t headSize = version >= 3 ? 10 : 6;
        const size_t idSize = version == 2 ? 3 : 4;

        size_t pos = 10;
        size_t readSize = 0;
        if ((flags & 0x40) != 0 && pos + 4 <= file.size())
        {
            const unsigned char* p = &file[pos];
            const size_t extSize = version == 4 ? Mp3_Synchsafe(p)
                : ((size_t)p[0] << 24) | ((size_t)p[1] << 16) | ((size_t)p[2] << 8) | (size_t)p[3];
            pos += extSize > 4 ? extSize : 4;
            readSize = extSize;
        }

        while (readSize + headSize + 1 < tagSize && pos + headSize <= file.size())
        {
            const unsigned char* head = &file[pos];
            char id[5] = {};
            std::memcpy(id, head, idSize);

            size_t frameSize;
            if (version == 2)
                frameSize = ((size_t)head[3] << 16) | ((size_t)head[4] << 8) | (size_t)head[5];
            else if (version == 4)
                frameSize = Mp3_Synchsafe(head + 4);
            else
                frameSize = ((size_t)head[4] << 24) | ((size_t)head[5] << 16) | ((size_t)head[6] << 8) | (size_t)head[7];

            const size_t headBytes = version == 2 ? 6 : 10;
            pos += headBytes;
            readSize += frameSize + headBytes;
            if (pos > file.size() || frameSize > file.size() - pos) break;

            // 後ろに 0 を足した複製( 先頭の数バイトを読んでも、はみ出さないように、多めに足す )
            std::vector<unsigned char> frame(file.begin() + pos, file.begin() + pos + frameSize);
            frame.resize(frameSize + 8, 0);
            pos += frameSize;

            const auto is = [&id](const char* v2, const char* v3, int ver) { return std::strcmp(id, ver == 2 ? v2 : v3) == 0; };
            if (is("TT2", "TIT2", version)) Mp3_ReadText(&frame[0], frameSize, title, 1);
            else if (is("TP1", "TPE1", version)) Mp3_ReadText(&frame[0], frameSize, artist, 1);
            else if (is("TAL", "TALB", version)) Mp3_ReadText(&frame[0], frameSize, album, 1);
            else if (is("TYE", "TYER", version)) Mp3_ReadText(&frame[0], frameSize, year, 1);
            else if (is("TCO", "TCON", version)) Mp3_ReadText(&frame[0], frameSize, genre, 1);
            else if (is("TRK", "TRCK", version)) Mp3_ReadText(&frame[0], frameSize, track, 1);
            // コメント：本家は言語の判定をしていないので、最後のものが残る
            else if (is("COM", "COMM", version)) Mp3_ReadText(&frame[0], frameSize, comment, 4);
            else if (is("PIC", "APIC", version) && PictureGrHandle != nullptr)
            {
                // 画像：文字コード、形式( v2.2 は 3 文字、他は MIME の文字列 )、種類、説明、画像データ
                size_t descTop = 5;
                if (version != 2)
                {
                    size_t mime = 1;
                    while (mime < frameSize && frame[mime] != 0) mime++;
                    descTop = mime + 2;
                }
                const Mp3Text none = { nullptr, 0 };
                const size_t dataTop = descTop + Mp3_ReadText(&frame[0], frameSize, none, descTop);
                if (dataTop < frameSize)
                    *PictureGrHandle = GraphicImage_CreateFromMemory(&frame[dataTop], (int)(frameSize - dataTop));
            }
        }
    }

    return found ? 0 : -1;
}

int GetMP3TagInfoWithStrLen(const char* FileName, size_t FileNameLength, char* TitleBuffer, size_t TitleBufferBytes, char* ArtistBuffer, size_t ArtistBufferBytes,
    char* AlbumBuffer, size_t AlbumBufferBytes, char* YearBuffer, size_t YearBufferBytes, char* CommentBuffer, size_t CommentBufferBytes,
    char* TrackBuffer, size_t TrackBufferBytes, char* GenreBuffer, size_t GenreBufferBytes, int* PictureGrHandle)
{
    if (FileName == nullptr) return -1;
    const std::string name(FileName, FileNameLength);
    return GetMP3TagInfo(name.c_str(), TitleBuffer, TitleBufferBytes, ArtistBuffer, ArtistBufferBytes, AlbumBuffer, AlbumBufferBytes,
        YearBuffer, YearBufferBytes, CommentBuffer, CommentBufferBytes, TrackBuffer, TrackBufferBytes, GenreBuffer, GenreBufferBytes,
        PictureGrHandle);
}
