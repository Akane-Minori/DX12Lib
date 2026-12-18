// Ogg Vorbis の読み込み( miniaudio の、独自のデコーダー部品として登録する )
//   miniaudio は、WAV、FLAC、MP3 しか読めない。Ogg Vorbis は、stb_vorbis で読む部品を作って、登録する
//   このファイルには、stb_vorbis の実装も置く( 実装は、このファイルだけに置く )
//   他のファイルは、STB_VORBIS_HEADER_ONLY を定義して、宣言だけを読む
//   ファイルは使わない( メモリから開く )ので、STB_VORBIS_NO_STDIO を、宣言側と同じく定義する
#include "../sound_internal.h"
#include <climits>
#include <cstring>
#include <new>
#include <vector>

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#undef STB_VORBIS_HEADER_ONLY

// ------------------------------------------------------------------------------------------------
// Ogg Vorbis の部品( ma_data_source )
// ------------------------------------------------------------------------------------------------
namespace
{
	struct VorbisBackend
	{
		ma_data_source_base Base;
		stb_vorbis* pVorbis;
		std::vector<unsigned char> Data;
		ma_uint32 Channels;
		ma_uint32 SampleRate;
		// 総サンプル数( 分からないときは 0 )
		ma_uint64 Length;
		// 今の位置( サンプル数 )
		ma_uint64 Cursor;
	};

	// 1 回で読むサンプル数の上限( int の範囲に収めるため )
	const ma_uint64 READ_CHUNK_FRAMES = 4096;

	ma_result Vorbis_OnRead(ma_data_source* pDataSource, void* pFramesOut, ma_uint64 frameCount, ma_uint64* pFramesRead)
	{
		// 読み込み時に、ファイルの中身を全部メモリに持つ( stb_vorbis は、メモリから開く )
		// 出力は、元のチャンネル数、元のサンプルレートの float。形式の変換は、miniaudio の側が行う
		VorbisBackend* b = (VorbisBackend*)pDataSource;
		if (pFramesRead != NULL) *pFramesRead = 0;
		if (b == NULL || b->pVorbis == NULL) return MA_INVALID_ARGS;

		// 読み捨て用( pFramesOut が NULL のとき )
		float skip[4096 * 2];
		ma_uint64 total = 0;
		while (total < frameCount)
		{
			ma_uint64 chunk = frameCount - total;
			if (chunk > READ_CHUNK_FRAMES) chunk = READ_CHUNK_FRAMES;

			float* dest = NULL;
			if (pFramesOut != NULL)
			{
				dest = (float*)pFramesOut + total * b->Channels;
			}
			else
			{
				// 読み捨て：バッファに入る分だけにする
				const ma_uint64 cap = (sizeof(skip) / sizeof(skip[0])) / b->Channels;
				if (cap == 0) return MA_INVALID_ARGS;
				if (chunk > cap) chunk = cap;
				dest = skip;
			}

			const int got = stb_vorbis_get_samples_float_interleaved(b->pVorbis, (int)b->Channels, dest, (int)(chunk * b->Channels));
			if (got <= 0) break;
			total += (ma_uint64)got;
		}

		b->Cursor += total;
		if (pFramesRead != NULL) *pFramesRead = total;
		if (total == 0 && frameCount > 0) return MA_AT_END;
		return MA_SUCCESS;
	}

	ma_result Vorbis_OnSeek(ma_data_source* pDataSource, ma_uint64 frameIndex)
	{
		VorbisBackend* b = (VorbisBackend*)pDataSource;
		if (b == NULL || b->pVorbis == NULL) return MA_INVALID_ARGS;
		if (b->Length > 0 && frameIndex > b->Length) return MA_INVALID_ARGS;
		if (frameIndex > (ma_uint64)UINT_MAX) return MA_INVALID_ARGS;

		int ok = 0;
		if (frameIndex == 0)
		{
			ok = stb_vorbis_seek_start(b->pVorbis);
		}
		else
		{
			ok = stb_vorbis_seek(b->pVorbis, (unsigned int)frameIndex);
		}
		if (ok == 0) return MA_ERROR;

		b->Cursor = frameIndex;
		return MA_SUCCESS;
	}

	ma_result Vorbis_OnGetDataFormat(ma_data_source* pDataSource, ma_format* pFormat, ma_uint32* pChannels, ma_uint32* pSampleRate, ma_channel* pChannelMap, size_t channelMapCap)
	{
		VorbisBackend* b = (VorbisBackend*)pDataSource;
		if (b == NULL) return MA_INVALID_ARGS;

		if (pFormat != NULL) *pFormat = ma_format_f32;
		if (pChannels != NULL) *pChannels = b->Channels;
		if (pSampleRate != NULL) *pSampleRate = b->SampleRate;
		if (pChannelMap != NULL) ma_channel_map_init_standard(ma_standard_channel_map_vorbis, pChannelMap, channelMapCap, b->Channels);
		return MA_SUCCESS;
	}

	ma_result Vorbis_OnGetCursor(ma_data_source* pDataSource, ma_uint64* pCursor)
	{
		VorbisBackend* b = (VorbisBackend*)pDataSource;
		if (b == NULL || pCursor == NULL) return MA_INVALID_ARGS;
		*pCursor = b->Cursor;
		return MA_SUCCESS;
	}

	ma_result Vorbis_OnGetLength(ma_data_source* pDataSource, ma_uint64* pLength)
	{
		VorbisBackend* b = (VorbisBackend*)pDataSource;
		if (b == NULL || pLength == NULL) return MA_INVALID_ARGS;
		*pLength = b->Length;
		return b->Length > 0 ? MA_SUCCESS : MA_NOT_IMPLEMENTED;
	}

	ma_data_source_vtable g_VorbisDataSourceVTable =
	{
		Vorbis_OnRead,
		Vorbis_OnSeek,
		Vorbis_OnGetDataFormat,
		Vorbis_OnGetCursor,
		Vorbis_OnGetLength,
		// onSetLooping( ループは、miniaudio の側が、Seek( 0 ) で行う )
		NULL,
		0
	};

	// 読み込み用の関数から、ファイルの中身を全部読む。先頭の 4 バイトが "OggS" でなければ失敗( 位置は先頭に戻す )
	bool Vorbis_ReadAll(ma_read_proc onRead, ma_seek_proc onSeek, void* pUserData, std::vector<unsigned char>* pOut)
	{
		unsigned char magic[4];
		size_t n = 0;
		if (onRead(pUserData, magic, sizeof(magic), &n) != MA_SUCCESS || n != sizeof(magic) || memcmp(magic, "OggS", 4) != 0)
		{
			if (onSeek != NULL) onSeek(pUserData, 0, ma_seek_origin_start);
			return false;
		}
		pOut->assign(magic, magic + sizeof(magic));

		unsigned char buffer[65536];
		for (;;)
		{
			n = 0;
			const ma_result r = onRead(pUserData, buffer, sizeof(buffer), &n);
			if (n > 0) pOut->insert(pOut->end(), buffer, buffer + n);
			if (r != MA_SUCCESS || n == 0) break;
		}
		return true;
	}

	ma_result Vorbis_Init(void* pUserData, ma_read_proc onRead, ma_seek_proc onSeek, ma_tell_proc onTell, void* pReadSeekTellUserData,
		const ma_decoding_backend_config* pConfig, const ma_allocation_callbacks* pAllocationCallbacks, ma_data_source** ppBackend)
	{
		(void)pUserData; (void)onTell; (void)pConfig; (void)pAllocationCallbacks;
		if (ppBackend == NULL) return MA_INVALID_ARGS;
		*ppBackend = NULL;
		if (onRead == NULL) return MA_INVALID_ARGS;

		VorbisBackend* b = new (std::nothrow) VorbisBackend();
		if (b == NULL) return MA_OUT_OF_MEMORY;
		b->pVorbis = NULL;
		b->Channels = 0;
		b->SampleRate = 0;
		b->Length = 0;
		b->Cursor = 0;

		if (!Vorbis_ReadAll(onRead, onSeek, pReadSeekTellUserData, &b->Data) || b->Data.size() > (size_t)INT_MAX)
		{
			delete b;
			return MA_INVALID_FILE;
		}

		int error = 0;
		b->pVorbis = stb_vorbis_open_memory(&b->Data[0], (int)b->Data.size(), &error, NULL);
		if (b->pVorbis == NULL)
		{
			// Ogg だが、Vorbis ではない( Opus など )、または壊れている
			if (onSeek != NULL) onSeek(pReadSeekTellUserData, 0, ma_seek_origin_start);
			delete b;
			return MA_INVALID_FILE;
		}

		const stb_vorbis_info info = stb_vorbis_get_info(b->pVorbis);
		b->Channels = (ma_uint32)info.channels;
		b->SampleRate = (ma_uint32)info.sample_rate;
		if (b->Channels == 0 || b->SampleRate == 0)
		{
			stb_vorbis_close(b->pVorbis);
			if (onSeek != NULL) onSeek(pReadSeekTellUserData, 0, ma_seek_origin_start);
			delete b;
			return MA_INVALID_FILE;
		}
		b->Length = (ma_uint64)stb_vorbis_stream_length_in_samples(b->pVorbis);
		stb_vorbis_seek_start(b->pVorbis);

		ma_data_source_config dsConfig = ma_data_source_config_init();
		dsConfig.vtable = &g_VorbisDataSourceVTable;
		if (ma_data_source_init(&dsConfig, &b->Base) != MA_SUCCESS)
		{
			stb_vorbis_close(b->pVorbis);
			delete b;
			return MA_ERROR;
		}

		*ppBackend = (ma_data_source*)b;
		return MA_SUCCESS;
	}

	void Vorbis_Uninit(void* pUserData, ma_data_source* pBackend, const ma_allocation_callbacks* pAllocationCallbacks)
	{
		(void)pUserData; (void)pAllocationCallbacks;
		VorbisBackend* b = (VorbisBackend*)pBackend;
		if (b == NULL) return;
		ma_data_source_uninit(&b->Base);
		if (b->pVorbis != NULL) stb_vorbis_close(b->pVorbis);
		delete b;
	}

	// ファイル名とメモリの読み込みは、省略( 読み込み用の関数を使う方で、同じ処理になる )
	ma_decoding_backend_vtable g_VorbisBackendVTable =
	{
		Vorbis_Init,
		NULL,
		NULL,
		NULL,
		Vorbis_Uninit
	};

	ma_decoding_backend_vtable* g_CustomBackends[1] = { &g_VorbisBackendVTable };
}

// miniaudio に登録する、独自のデコーダー部品の一覧( 配列は、プログラム終了まで有効 )
ma_decoding_backend_vtable** Sound_GetCustomDecodingBackends(ma_uint32* pCount)
{
	*pCount = 1;
	return g_CustomBackends;
}

// ------------------------------------------------------------------------------------------------
// stb_vorbis の実装
// ------------------------------------------------------------------------------------------------
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif

#include "stb_vorbis.c"

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

