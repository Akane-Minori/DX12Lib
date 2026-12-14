// stb_vorbis の実装を置くファイル（実装は、このファイルだけに置く）
//   他のファイルは、STB_VORBIS_HEADER_ONLY を定義して、宣言だけを読む
//   ファイルは使わない（メモリから開く）ので、STB_VORBIS_NO_STDIO を、宣言側と同じく定義する
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif

#define STB_VORBIS_NO_STDIO
#include "stb_vorbis.c"

#if defined(_MSC_VER)
#pragma warning(pop)
#endif
