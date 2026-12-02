#ifdef _WIN32

#include "../sound.h"
#include "../sound_internal.h"
#include "../../system/log/log.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <cstring>
#include <string>

// Windows の GetObject マクロが、D_IDirectMusicLoader::GetObject の名前を変えてしまうので外す
#ifdef GetObject
#undef GetObject
#endif

// ------------------------------------------------------------------------------------------------
// DirectMusic のインターフェイス定義
//   本家と同じく、自前で定義する（最近の Windows SDK には、dmusici.h がないため）。
//   本家の D_... の定義を、そのまま写している。vtable の順番が大事なので、使わない関数（NonUse..）も、そのまま残す。
// ------------------------------------------------------------------------------------------------
class D_IUnknown
{
public:
	virtual HRESULT	__stdcall QueryInterface			( REFIID riid, void **ppvObject ) = 0 ;
	virtual ULONG	__stdcall AddRef					( void ) = 0 ;
	virtual ULONG	__stdcall Release					( void ) = 0 ;
} ;

class D_IDirectSound ;      // 受け取るだけで、使わない

typedef long									D_MUSIC_TIME ;
typedef LONGLONG								D_REFERENCE_TIME ;

// ＤｉｒｅｃｔＭｕｓｉｃ -----------------------------------------------------

#define D_DMUS_APATH_SHARED_STEREOPLUSREVERB	(1)
#define D_DMUS_APATH_DYNAMIC_3D					(6)
#define D_DMUS_APATH_DYNAMIC_MONO				(7)
#define D_DMUS_APATH_DYNAMIC_STEREO				(8)

#define D_DMUS_AUDIOF_3D						(0x1)
#define D_DMUS_AUDIOF_ENVIRON					(0x2)
#define D_DMUS_AUDIOF_EAX						(0x4)
#define D_DMUS_AUDIOF_DMOS						(0x8)
#define D_DMUS_AUDIOF_STREAMING					(0x10)
#define D_DMUS_AUDIOF_BUFFERS					(0x20)
#define D_DMUS_AUDIOF_ALL						(0x3F)

#define D_DMUS_PC_OUTPUTCLASS					(1)
#define D_DMUS_SEG_REPEAT_INFINITE				(0xFFFFFFFF)

#define D_DMUS_MAX_DESCRIPTION					(128)
#define D_DMUS_MAX_CATEGORY						(64)
#define D_DMUS_MAX_NAME							(64)
#define D_DMUS_MAX_FILENAME						MAX_PATH

#define D_DMUS_AUDIOPARAMS_FEATURES				(0x00000001)
#define D_DMUS_AUDIOPARAMS_SAMPLERATE			(0x00000004)
#define D_DMUS_AUDIOPARAMS_DEFAULTSYNTH			(0x00000008)

#define D_DMUS_OBJ_CLASS						(1 << 1)
#define D_DMUS_OBJ_MEMORY						(1 << 10)

#define D_DMUS_PATH_SEGMENT						(0x1000)
#define D_DMUS_PATH_SEGMENT_TRACK				(0x1100)
#define D_DMUS_PATH_SEGMENT_GRAPH				(0x1200)
#define D_DMUS_PATH_SEGMENT_TOOL				(0x1300)
#define D_DMUS_PATH_AUDIOPATH					(0x2000)
#define D_DMUS_PATH_AUDIOPATH_GRAPH				(0x2200)
#define D_DMUS_PATH_AUDIOPATH_TOOL				(0x2300)
#define D_DMUS_PATH_PERFORMANCE					(0x3000)
#define D_DMUS_PATH_PERFORMANCE_GRAPH			(0x3200)
#define D_DMUS_PATH_PERFORMANCE_TOOL			(0x3300)
#define D_DMUS_PATH_PORT						(0x4000)
#define D_DMUS_PATH_BUFFER						(0x6000)
#define D_DMUS_PATH_BUFFER_DMO					(0x6100)
#define D_DMUS_PATH_MIXIN_BUFFER				(0x7000)
#define D_DMUS_PATH_MIXIN_BUFFER_DMO			(0x7100)
#define D_DMUS_PATH_PRIMARY_BUFFER				(0x8000)

#define D_DMUS_PCHANNEL_ALL						(0xFFFFFFFB)

typedef enum tagD_DMUS_SEGF_FLAGS
{
	D_DMUS_SEGF_REFTIME							= 1 << 6,
} D_DMUS_SEGF_FLAGS ;

typedef struct tagD_DMUS_PORTCAPS
{
	DWORD										dwSize;
	DWORD										dwFlags;
	GUID										guidPort;
	DWORD										dwClass;
	DWORD										dwType;
	DWORD										dwMemorySize;
	DWORD										dwMaxChannelGroups;
	DWORD										dwMaxVoices;	
	DWORD										dwMaxAudioChannels;
	DWORD										dwEffectFlags;
	WCHAR										wszDescription[D_DMUS_MAX_DESCRIPTION];
} D_DMUS_PORTCAPS ;

typedef struct tagD_DMUS_VERSION
{
	DWORD										dwVersionMS;
	DWORD										dwVersionLS;
} D_DMUS_VERSION ;

typedef struct tagD_DMUS_OBJECTDESC
{
	DWORD										dwSize;
	DWORD										dwValidData;
	GUID										guidObject;
	GUID										guidClass;
	FILETIME									ftDate;
	D_DMUS_VERSION								vVersion;
	WCHAR										wszName[D_DMUS_MAX_NAME];
	WCHAR										wszCategory[D_DMUS_MAX_CATEGORY];
	WCHAR										wszFileName[D_DMUS_MAX_FILENAME];
	LONGLONG									llMemLength;
	BYTE										*pbMemData;
	IStream 									*pStream;
} D_DMUS_OBJECTDESC ;

typedef struct tagD_DMUS_AUDIOPARAMS
{
	DWORD										dwSize;
	BOOL										fInitNow;
	DWORD 										dwValidData;
	DWORD										dwFeatures;
	DWORD										dwVoices;
	DWORD										dwSampleRate;
	CLSID										clsidDefaultSynth;
} D_DMUS_AUDIOPARAMS ;

class D_IDirectMusic : public D_IUnknown
{
public :
	virtual HRESULT __stdcall EnumPort					( DWORD dwIndex, D_DMUS_PORTCAPS *pPortCaps ) = 0 ;
	virtual HRESULT __stdcall NonUse00					( void ) = 0 ;				// CreateMusicBuffer( LPDMUS_BUFFERDESC pBufferDesc, LPDIRECTMUSICBUFFER *ppBuffer, D_IUnknown * pUnkOuter ) = 0 ;
	virtual HRESULT __stdcall NonUse01					( void ) = 0 ;				// CreatePort( REFCLSID rclsidPort, LPDMUS_PORTPARAMS pPortParams, LPDIRECTMUSICPORT *ppPort, D_IUnknown * pUnkOuter ) = 0 ;
	virtual HRESULT __stdcall NonUse02					( void ) = 0 ;				// EnumMasterClock( DWORD dwIndex, LPDMUS_CLOCKINFO lpClockInfo ) = 0 ;
	virtual HRESULT __stdcall NonUse03					( void ) = 0 ;				// GetMasterClock( LPGUID pguidClock, IReferenceClock **ppReferenceClock ) = 0 ;
	virtual HRESULT __stdcall NonUse04					( void ) = 0 ;				// SetMasterClock( REFGUID rguidClock ) = 0 ;
	virtual HRESULT __stdcall NonUse05					( void ) = 0 ;				// Activate( BOOL fEnable ) = 0 ;
	virtual HRESULT __stdcall NonUse06					( void ) = 0 ;				// GetDefaultPort( LPGUID pguidPort ) = 0 ;
	virtual HRESULT __stdcall NonUse07					( void ) = 0 ;				// SetDirectSound( LPDIRECTSOUND pDirectSound, HWND hWnd ) = 0 ;
} ;

class D_IDirectMusic8 : public D_IDirectMusic
{
public :
	virtual HRESULT __stdcall NonUse08					( void ) = 0 ;				// SetExternalMasterClock( IReferenceClock *pClock ) = 0 ;
} ;

class D_IDirectMusicSegmentState : public D_IUnknown
{
public :
	virtual HRESULT __stdcall NonUse00					( void ) = 0 ;				// GetRepeats( DWORD* pdwRepeats ) = 0 ;
	virtual HRESULT __stdcall NonUse01					( void ) = 0 ;				// GetSegment( class IDirectMusicSegment** ppSegment ) = 0 ;
	virtual HRESULT __stdcall NonUse02					( void ) = 0 ;				// GetStartTime( MUSIC_TIME* pmtStart ) = 0 ;
	virtual HRESULT __stdcall GetSeek					( D_MUSIC_TIME *pmtSeek ) = 0 ;
	virtual HRESULT __stdcall NonUse03					( void ) = 0 ;				// GetStartPoint( MUSIC_TIME* pmtStart ) = 0 ;
} ;

class D_IDirectMusicSegment : public D_IUnknown
{
public :
	virtual HRESULT __stdcall NonUse00					( void ) = 0 ;				// GetLength( MUSIC_TIME* pmtLength ) = 0 ;
	virtual HRESULT __stdcall NonUse01					( void ) = 0 ;				// SetLength( MUSIC_TIME mtLength ) = 0 ;
	virtual HRESULT __stdcall NonUse02					( void ) = 0 ;				// GetRepeats( DWORD* pdwRepeats ) = 0 ;
	virtual HRESULT __stdcall SetRepeats				( DWORD	dwRepeats ) = 0 ;
	virtual HRESULT __stdcall NonUse03					( void ) = 0 ;				// GetDefaultResolution( DWORD* pdwResolution ) = 0 ;
	virtual HRESULT __stdcall NonUse04					( void ) = 0 ;				// SetDefaultResolution( DWORD	dwResolution ) = 0 ;
	virtual HRESULT __stdcall NonUse05					( void ) = 0 ;				// GetTrack( REFGUID rguidType, DWORD dwGroupBits, DWORD dwIndex, IDirectMusicTrack** ppTrack ) = 0 ;
	virtual HRESULT __stdcall NonUse06					( void ) = 0 ;				// GetTrackGroup( IDirectMusicTrack* pTrack, DWORD* pdwGroupBits ) = 0 ;
	virtual HRESULT __stdcall NonUse07					( void ) = 0 ;				// InsertTrack( IDirectMusicTrack* pTrack, DWORD dwGroupBits ) = 0 ;
	virtual HRESULT __stdcall NonUse08					( void ) = 0 ;				// RemoveTrack( IDirectMusicTrack* pTrack ) = 0 ;
	virtual HRESULT __stdcall NonUse09					( void ) = 0 ;				// InitPlay( IDirectMusicSegmentState** ppSegState, class IDirectMusicPerformance* pPerformance, DWORD dwFlags ) = 0 ;
	virtual HRESULT __stdcall NonUse10					( void ) = 0 ;				// GetGraph( IDirectMusicGraph** ppGraph ) = 0 ;
	virtual HRESULT __stdcall NonUse11					( void ) = 0 ;				// SetGraph( IDirectMusicGraph* pGraph ) = 0 ;
	virtual HRESULT __stdcall NonUse12					( void ) = 0 ;				// AddNotificationType( REFGUID rguidNotificationType ) = 0 ;
	virtual HRESULT __stdcall NonUse13					( void ) = 0 ;				// RemoveNotificationType( REFGUID rguidNotificationType ) = 0 ;
	virtual HRESULT __stdcall NonUse14					( void ) = 0 ;				// GetParam( REFGUID rguidType, DWORD dwGroupBits, DWORD dwIndex, MUSIC_TIME mtTime, MUSIC_TIME* pmtNext, void* pParam ) = 0 ; 
	virtual HRESULT __stdcall SetParam					( REFGUID rguidType, DWORD dwGroupBits, DWORD dwIndex, D_MUSIC_TIME mtTime, void *pParam ) = 0 ;
	virtual HRESULT __stdcall NonUse15					( void ) = 0 ;				// Clone( MUSIC_TIME mtStart, MUSIC_TIME mtEnd, IDirectMusicSegment** ppSegment ) = 0 ;
	virtual HRESULT __stdcall NonUse16					( void ) = 0 ;				// SetStartPoint( MUSIC_TIME mtStart ) = 0 ;
	virtual HRESULT __stdcall NonUse17					( void ) = 0 ;				// GetStartPoint( MUSIC_TIME* pmtStart ) = 0 ;
	virtual HRESULT __stdcall NonUse18					( void ) = 0 ;				// SetLoopPoints( MUSIC_TIME mtStart, MUSIC_TIME mtEnd ) = 0 ;
	virtual HRESULT __stdcall NonUse19					( void ) = 0 ;				// GetLoopPoints( MUSIC_TIME* pmtStart, MUSIC_TIME* pmtEnd ) = 0 ;
	virtual HRESULT __stdcall NonUse20					( void ) = 0 ;				// SetPChannelsUsed( DWORD dwNumPChannels, DWORD* paPChannels ) = 0 ;
} ;

class D_IDirectMusicSegment8 : public D_IDirectMusicSegment
{
public :
	virtual HRESULT __stdcall NonUse21					( void ) = 0 ;				// SetTrackConfig( REFGUID rguidTrackClassID, DWORD dwGroupBits, DWORD dwIndex, DWORD dwFlagsOn, DWORD dwFlagsOff ) = 0 ;
	virtual HRESULT __stdcall NonUse22					( void ) = 0 ;				// GetAudioPathConfig( D_IUnknown ** ppAudioPathConfig ) = 0 ;
	virtual HRESULT __stdcall NonUse23					( void ) = 0 ;				// Compose( MUSIC_TIME mtTime, IDirectMusicSegment* pFromSegment, IDirectMusicSegment* pToSegment, IDirectMusicSegment** ppComposedSegment ) = 0 ;
	virtual HRESULT __stdcall Download					( D_IUnknown *pAudioPath ) = 0 ;
	virtual HRESULT __stdcall Unload					( D_IUnknown *pAudioPath ) = 0 ;
} ;

class D_IDirectMusicLoader : public D_IUnknown
{
public :
	virtual HRESULT __stdcall GetObject					( D_DMUS_OBJECTDESC *pDesc, REFIID riid, void **ppv ) = 0 ;
	virtual HRESULT __stdcall NonUse00					( void ) = 0 ;				// SetObject( LPDMUS_OBJECTDESC pDesc ) = 0 ;
	virtual HRESULT __stdcall SetSearchDirectory		( REFGUID rguidClass, WCHAR *pwzPath, BOOL fClear ) = 0 ;
	virtual HRESULT __stdcall NonUse01					( void ) = 0 ;				// ScanDirectory( REFGUID rguidClass, WCHAR *pwzFileExtension, WCHAR *pwzScanFileName ) = 0 ;
	virtual HRESULT __stdcall NonUse02					( void ) = 0 ;				// CacheObject( IDirectMusicObject * pObject ) = 0 ;
	virtual HRESULT __stdcall NonUse03					( void ) = 0 ;				// ReleaseObject( IDirectMusicObject * pObject ) = 0 ;
	virtual HRESULT __stdcall ClearCache				( REFGUID rguidClass ) = 0 ;
	virtual HRESULT __stdcall NonUse05					( void ) = 0 ;				// EnableCache( REFGUID rguidClass, BOOL fEnable ) = 0 ;
	virtual HRESULT __stdcall NonUse06					( void ) = 0 ;				// EnumObject( REFGUID rguidClass, DWORD dwIndex, LPDMUS_OBJECTDESC pDesc ) = 0 ;
} ;

class D_IDirectMusicLoader8 : public D_IDirectMusicLoader
{
public :
	virtual void	__stdcall NonUse07					( void ) = 0 ;				// CollectGarbage( void ) = 0 ;
	virtual HRESULT __stdcall ReleaseObjectByUnknown( D_IUnknown *pObject ) = 0 ;
	virtual HRESULT __stdcall LoadObjectFromFile		( REFGUID rguidClassID, REFIID iidInterfaceID, WCHAR *pwzFilePath, void **ppObject ) = 0 ;
} ;

class D_IDirectMusicAudioPath : public D_IUnknown
{
public :
	virtual HRESULT __stdcall GetObjectInPath			( DWORD dwPChannel, DWORD dwStage, DWORD dwBuffer, REFGUID guidObject, DWORD dwIndex, REFGUID iidInterface, void ** ppObject ) = 0 ;
	virtual HRESULT __stdcall Activate					( BOOL fActivate ) = 0 ;
	virtual HRESULT __stdcall SetVolume					( long lVolume, DWORD dwDuration ) = 0 ;
	virtual HRESULT __stdcall ConvertPChannel			( DWORD dwPChannelIn, DWORD *pdwPChannelOut ) = 0 ;
} ;

class D_IDirectMusicPerformance : public D_IUnknown
{
public :
	virtual HRESULT __stdcall NonUse00					( void ) = 0 ;				// Init( IDirectMusic** ppDirectMusic, LPDIRECTSOUND pDirectSound, HWND hWnd ) = 0 ;
	virtual HRESULT __stdcall NonUse01					( void ) = 0 ;				// PlaySegment( IDirectMusicSegment* pSegment, DWORD dwFlags, __int64 i64StartTime, IDirectMusicSegmentState** ppSegmentState ) = 0 ;
	virtual HRESULT __stdcall Stop						( D_IDirectMusicSegment *pSegment, D_IDirectMusicSegmentState *pSegmentState, D_MUSIC_TIME mtTime, DWORD dwFlags ) = 0 ;
	virtual HRESULT __stdcall GetSegmentState			( D_IDirectMusicSegmentState **ppSegmentState, D_MUSIC_TIME mtTime ) = 0 ;
	virtual HRESULT __stdcall NonUse02					( void ) = 0 ;				// SetPrepareTime( DWORD dwMilliSeconds ) = 0 ;
	virtual HRESULT __stdcall NonUse03					( void ) = 0 ;				// GetPrepareTime( DWORD* pdwMilliSeconds ) = 0 ;
	virtual HRESULT __stdcall NonUse04					( void ) = 0 ;				// SetBumperLength( DWORD dwMilliSeconds ) = 0 ;
	virtual HRESULT __stdcall NonUse05					( void ) = 0 ;				// GetBumperLength( DWORD* pdwMilliSeconds ) = 0 ;
	virtual HRESULT __stdcall NonUse06					( void ) = 0 ;				// SendPMsg( DMUS_PMSG* pPMSG ) = 0 ;
	virtual HRESULT __stdcall NonUse07					( void ) = 0 ;				// MusicToReferenceTime( MUSIC_TIME mtTime, D_REFERENCE_TIME* prtTime ) = 0 ;
	virtual HRESULT __stdcall NonUse08					( void ) = 0 ;				// ReferenceToMusicTime( D_REFERENCE_TIME rtTime, MUSIC_TIME* pmtTime ) = 0 ;
	virtual HRESULT __stdcall IsPlaying					( D_IDirectMusicSegment *pSegment, D_IDirectMusicSegmentState *pSegState ) = 0 ;
	virtual HRESULT __stdcall GetTime					( D_REFERENCE_TIME* prtNow, D_MUSIC_TIME *pmtNow ) = 0 ;
	virtual HRESULT __stdcall NonUse09					( void ) = 0 ;				// AllocPMsg( ULONG cb, DMUS_PMSG** ppPMSG ) = 0 ;
	virtual HRESULT __stdcall NonUse10					( void ) = 0 ;				// FreePMsg( DMUS_PMSG* pPMSG ) = 0 ;
	virtual HRESULT __stdcall NonUse11					( void ) = 0 ;				// GetGraph( IDirectMusicGraph** ppGraph ) = 0 ;
	virtual HRESULT __stdcall NonUse12					( void ) = 0 ;				// SetGraph( IDirectMusicGraph* pGraph ) = 0 ;
	virtual HRESULT __stdcall NonUse13					( void ) = 0 ;				// SetNotificationHandle( HANDLE hNotification, D_REFERENCE_TIME rtMinimum ) = 0 ;
	virtual HRESULT __stdcall NonUse14					( void ) = 0 ;				// GetNotificationPMsg( DMUS_NOTIFICATION_PMSG** ppNotificationPMsg ) = 0 ;
	virtual HRESULT __stdcall NonUse15					( void ) = 0 ;				// AddNotificationType( REFGUID rguidNotificationType ) = 0 ;
	virtual HRESULT __stdcall NonUse16					( void ) = 0 ;				// RemoveNotificationType( REFGUID rguidNotificationType ) = 0 ;
	virtual HRESULT __stdcall NonUse17					( void ) = 0 ;				// AddPort( IDirectMusicPort* pPort ) = 0 ;
	virtual HRESULT __stdcall NonUse18					( void ) = 0 ;				// RemovePort( IDirectMusicPort* pPort	) = 0 ;
	virtual HRESULT __stdcall NonUse19					( void ) = 0 ;				// AssignPChannelBlock( DWORD dwBlockNum, IDirectMusicPort* pPort, DWORD dwGroup	) = 0 ;
	virtual HRESULT __stdcall NonUse20					( void ) = 0 ;				// AssignPChannel( DWORD dwPChannel, IDirectMusicPort* pPort, DWORD dwGroup, DWORD dwMChannel ) = 0 ;
	virtual HRESULT __stdcall NonUse21					( void ) = 0 ;				// PChannelInfo( DWORD dwPChannel, IDirectMusicPort** ppPort, DWORD* pdwGroup, DWORD* pdwMChannel ) = 0 ;
	virtual HRESULT __stdcall NonUse22					( void ) = 0 ;				// DownloadInstrument( IDirectMusicInstrument* pInst, DWORD dwPChannel, IDirectMusicDownloadedInstrument** ppDownInst, DMUS_NOTERANGE* pNoteRanges, DWORD dwNumNoteRanges, IDirectMusicPort** ppPort, DWORD* pdwGroup, DWORD* pdwMChannel ) = 0 ;
	virtual HRESULT __stdcall NonUse23					( void ) = 0 ;				// Invalidate( MUSIC_TIME mtTime, DWORD dwFlags ) = 0 ;
	virtual HRESULT __stdcall NonUse24					( void ) = 0 ;				// GetParam( REFGUID rguidType, DWORD dwGroupBits, DWORD dwIndex, MUSIC_TIME mtTime, MUSIC_TIME* pmtNext, void* pParam ) = 0 ; 
	virtual HRESULT __stdcall NonUse25					( void ) = 0 ;				// SetParam( REFGUID rguidType, DWORD dwGroupBits, DWORD dwIndex, MUSIC_TIME mtTime, void* pParam ) = 0 ;
	virtual HRESULT __stdcall GetGlobalParam			( REFGUID rguidType, void *pParam, DWORD dwSize ) = 0 ;
	virtual HRESULT __stdcall SetGlobalParam			( REFGUID rguidType, void *pParam, DWORD dwSize ) = 0 ;
	virtual HRESULT __stdcall NonUse26					( void ) = 0 ;				// GetLatencyTime( D_REFERENCE_TIME* prtTime ) = 0 ;
	virtual HRESULT __stdcall NonUse27					( void ) = 0 ;				// GetQueueTime( D_REFERENCE_TIME* prtTime ) = 0 ;
	virtual HRESULT __stdcall NonUse28					( void ) = 0 ;				// AdjustTime( D_REFERENCE_TIME rtAmount ) = 0 ;
	virtual HRESULT __stdcall CloseDown					( void ) = 0 ;
	virtual HRESULT __stdcall NonUse29					( void ) = 0 ;				// GetResolvedTime( D_REFERENCE_TIME rtTime, D_REFERENCE_TIME* prtResolved, DWORD dwTimeResolveFlags ) = 0 ;
	virtual HRESULT __stdcall NonUse30					( void ) = 0 ;				// MIDIToMusic( BYTE bMIDIValue, DMUS_CHORD_KEY* pChord, BYTE bPlayMode, BYTE bChordLevel, WORD *pwMusicValue ) = 0 ;
	virtual HRESULT __stdcall NonUse31					( void ) = 0 ;				// MusicToMIDI( WORD wMusicValue, DMUS_CHORD_KEY* pChord, BYTE bPlayMode, BYTE bChordLevel, BYTE *pbMIDIValue ) = 0 ;
	virtual HRESULT __stdcall NonUse32					( void ) = 0 ;				// TimeToRhythm( MUSIC_TIME mtTime, DMUS_TIMESIGNATURE *pTimeSig, WORD *pwMeasure, BYTE *pbBeat, BYTE *pbGrid, short *pnOffset ) = 0 ;
	virtual HRESULT __stdcall NonUse33					( void ) = 0 ;				// RhythmToTime( WORD wMeasure, BYTE bBeat, BYTE bGrid, short nOffset, DMUS_TIMESIGNATURE *pTimeSig, MUSIC_TIME *pmtTime ) = 0 ;	
} ;

class D_IDirectMusicPerformance8 : public D_IDirectMusicPerformance
{
public :
	virtual HRESULT __stdcall InitAudio					( D_IDirectMusic **ppDirectMusic, D_IDirectSound **ppDirectSound, HWND hWnd, DWORD dwDefaultPathType, DWORD dwPChannelCount, DWORD dwFlags, D_DMUS_AUDIOPARAMS *pParams ) = 0 ;
	virtual HRESULT __stdcall PlaySegmentEx				( D_IUnknown *pSource, WCHAR *pwzSegmentName, D_IUnknown *pTransition, DWORD dwFlags, __int64 i64StartTime, D_IDirectMusicSegmentState **ppSegmentState, D_IUnknown *pFrom, D_IUnknown *pAudioPath ) = 0 ;
	virtual HRESULT __stdcall StopEx					( D_IUnknown *pObjectToStop, __int64 i64StopTime, DWORD dwFlags ) = 0 ;
	virtual HRESULT __stdcall NonUse34					( void ) = 0 ;				// ClonePMsg( DMUS_PMSG* pSourcePMSG, DMUS_PMSG** ppCopyPMSG ) = 0 ;
	virtual HRESULT __stdcall NonUse35					( void ) = 0 ;				// CreateAudioPath( D_IUnknown *pSourceConfig, BOOL fActivate, IDirectMusicAudioPath **ppNewPath ) = 0 ;
	virtual HRESULT __stdcall NonUse36					( void ) = 0 ;				// CreateStandardAudioPath( DWORD dwType, DWORD dwPChannelCount, BOOL fActivate, IDirectMusicAudioPath **ppNewPath ) = 0 ;
	virtual HRESULT __stdcall NonUse37					( void ) = 0 ;				// SetDefaultAudioPath( IDirectMusicAudioPath *pAudioPath ) = 0 ;
	virtual HRESULT __stdcall GetDefaultAudioPath		( D_IDirectMusicAudioPath **ppAudioPath ) = 0 ;
	virtual HRESULT __stdcall NonUse39					( void ) = 0 ;				// GetParamEx( REFGUID rguidType, DWORD dwTrackID, DWORD dwGroupBits, DWORD dwIndex, MUSIC_TIME mtTime, MUSIC_TIME* pmtNext, void* pParam ) = 0 ;
} ;


// ------------------------------------------------------------------------------------------------
// ＭＩＤＩ演奏の環境依存処理（Windows。DirectMusic）
//   本家の DX_MIDIMODE_DIRECT_MUSIC_REVERB / DX_MIDIMODE_DIRECT_MUSIC_NORMAL の部分を写している。
//   sound_midi_win.cpp が、演奏形態（g_MidiSoundMode）を見て、MCI と、このファイルの関数を呼び分ける。
//   ・読み込み：メモリ上の MIDI データから DirectMusicSegment8 を作り、音色データをダウンロードする
//   ・演奏：ループの設定をして PlaySegmentEx、停止は StopEx、演奏中かは IsPlaying で調べる
//   ・GUID は、本家の値（DxLib の GUID 定義）を、このファイルの中に持つ（dxguid.lib を使わない）
// ------------------------------------------------------------------------------------------------

static const GUID kGuidPerfMasterVolume   = { 0xd2ac28b1, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
static const GUID kGuidStandardMidiFile   = { 0x06621075, 0xe92e, 0x11d1, { 0xa8, 0xc5, 0x00, 0xc0, 0x4f, 0xa3, 0x72, 0x6e } };
static const GUID kClsidDirectMusic       = { 0x636b9f10, 0x0c7d, 0x11d1, { 0x95, 0xb2, 0x00, 0x20, 0xaf, 0xdc, 0x74, 0x21 } };
static const GUID kIidDirectMusic         = { 0x6536115a, 0x7b2d, 0x11d2, { 0xba, 0x18, 0x00, 0x00, 0xf8, 0x75, 0xac, 0x12 } };
static const GUID kIidDirectMusic8        = { 0x2d3629f7, 0x813d, 0x4939, { 0x85, 0x08, 0xf0, 0x5c, 0x6b, 0x75, 0xfd, 0x97 } };
static const GUID kClsidDirectMusicPerformance = { 0xd2ac2881, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
static const GUID kClsidDirectMusicLoader = { 0xd2ac2892, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
static const GUID kClsidDirectMusicSegment = { 0xd2ac2882, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
static const GUID kIidDirectMusicLoader8  = { 0x19e7c08c, 0x0a44, 0x4e6a, { 0xa1, 0x16, 0x59, 0x5a, 0x7c, 0xd5, 0xde, 0x8c } };
static const GUID kIidDirectMusicPerformance8 = { 0x679c4137, 0xc62e, 0x4147, { 0xb2, 0xb4, 0x9d, 0x56, 0x9a, 0xcb, 0x25, 0x4c } };
static const GUID kIidDirectMusicSegment8 = { 0xc6784488, 0x41a3, 0x418f, { 0xaa, 0x15, 0xb3, 0x50, 0x93, 0xba, 0x42, 0xd4 } };

static const int DM_MIN_VOLUME = -10000;                // 本家の DM_MIN_VOLUME

static D_IDirectMusicPerformance8* g_DmPerformance = nullptr;     // 本家の SoundSysData.PF.DirectMusicPerformanceObject
static D_IDirectMusicLoader8* g_DmLoader = nullptr;               // 本家の SoundSysData.PF.DirectMusicLoaderObject
static long g_DmMaxVolume = 0;                                  // 本家の SoundSysData.MaxVolume
static int g_DmComInitialized = 0;                              // CoInitializeEx が成功したか（終了時に CoUninitialize する）

// 時間（100ナノ秒単位）を、ミリ秒にする
static int Dm_ToMilliSec(D_REFERENCE_TIME Time)
{
    return (int)((double)Time / 10000.0);
}

// ワイド文字列を UTF-8 にする（ログ用）
static std::string Dm_ToUtf8(const wchar_t* Str)
{
    const int size = WideCharToMultiByte(CP_UTF8, 0, Str, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return std::string();
    std::string result((size_t)size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, Str, -1, &result[0], size, nullptr, nullptr);
    result.resize((size_t)size - 1);
    return result;
}

// DirectMusic の初期化（本家の InitializeSoundSystem の、DirectMusic の部分）
//   戻り値  0 : 成功
//          -1 : ローダーかパフォーマンスを作れなかった（本家は、MCI に切り替えて初期化を続ける）
//          -2 : それ以外の失敗（本家は、サウンドシステム全体の初期化失敗にする）
//   失敗のときは、確保したものを、すべて解放する
int MusicDM_Init()
{
    if (g_DmPerformance != nullptr) return 0;

    LogFileAdd("DirectSound8 の初期化を行います\n");

    // COM の初期化（すでに別の形式で初期化されているときは、そのまま使う）
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    g_DmComInitialized = (comResult == S_OK || comResult == S_FALSE) ? 1 : 0;

    // DirectMusicLoader8 オブジェクトの作成
    if (FAILED(CoCreateInstance(kClsidDirectMusicLoader, nullptr, CLSCTX_INPROC, kIidDirectMusicLoader8, (void**)&g_DmLoader)))
    {
        g_DmLoader = nullptr;
        LogFileAdd("DirectMusicLoader8 オブジェクトの作成に失敗しました\n");
        LogFileAdd("前バージョンでの初期化処理に移ります\n");
        MusicDM_End();
        return -1;
    }

    // DirectMusicPerformance8 オブジェクトの作成
    if (FAILED(CoCreateInstance(kClsidDirectMusicPerformance, nullptr, CLSCTX_INPROC, kIidDirectMusicPerformance8, (void**)&g_DmPerformance)))
    {
        g_DmPerformance = nullptr;
        LogFileAdd("DirectMusicPerformance オブジェクトの作成に失敗しました\n");
        LogFileAdd("前バージョンでの初期化処理に移ります\n");
        MusicDM_End();      // ローダーも解放する
        return -1;
    }

    // 音源の列挙（ログに出す）
    {
        D_IDirectMusic* dmusic = nullptr;
        D_IDirectMusic8* dmusic8 = nullptr;

        if (FAILED(CoCreateInstance(kClsidDirectMusic, nullptr, CLSCTX_INPROC_SERVER, kIidDirectMusic, (void**)&dmusic)))
        {
            LogFileAdd("DirectMusic オブジェクトの取得に失敗しました\n");
            MusicDM_End();
            return -2;
        }

        if (FAILED(dmusic->QueryInterface(kIidDirectMusic8, (void**)&dmusic8)))
        {
            dmusic->Release();
            LogFileAdd("DirectMusic8 オブジェクトの取得に失敗しました\n");
            MusicDM_End();
            return -2;
        }

        D_DMUS_PORTCAPS caps;
        std::memset(&caps, 0, sizeof(caps));
        caps.dwSize = sizeof(D_DMUS_PORTCAPS);

        for (int i = 0; dmusic8->EnumPort((DWORD)i, &caps) != S_FALSE; i++)
        {
            wchar_t description[D_DMUS_MAX_DESCRIPTION + 3];
            for (int k = 0; k < D_DMUS_MAX_DESCRIPTION; k++) description[k] = caps.wszDescription[k];
            description[D_DMUS_MAX_DESCRIPTION] = L'\0';

            LogFileFmtAdd("%s  Device%d:%s ", caps.dwClass == D_DMUS_PC_OUTPUTCLASS ? "Output port" : "Input port", i, Dm_ToUtf8(description).c_str());
        }

        dmusic8->Release();
        dmusic->Release();
    }

    // DirectMusicPerformance オブジェクトの初期化
    {
        D_DMUS_AUDIOPARAMS audioParams;
        std::memset(&audioParams, 0, sizeof(audioParams));
        audioParams.dwSize = sizeof(audioParams);
        audioParams.fInitNow = TRUE;
        audioParams.dwValidData = D_DMUS_AUDIOPARAMS_SAMPLERATE | D_DMUS_AUDIOPARAMS_FEATURES;
        audioParams.dwSampleRate = 44100;
        audioParams.dwFeatures = D_DMUS_AUDIOF_ALL;

        D_IDirectMusic* dmusic = nullptr;
        D_IDirectSound* dsound = nullptr;
        const HRESULT hr = g_DmPerformance->InitAudio(
            &dmusic,                // D_IDirectMusic インターフェイス（受け取るだけ）
            &dsound,                // D_IDirectSound インターフェイス（受け取るだけ）
            nullptr,                // ウィンドウのハンドル
            g_MidiSoundMode == DX_MIDIMODE_DIRECT_MUSIC_NORMAL ? D_DMUS_APATH_DYNAMIC_STEREO : D_DMUS_APATH_SHARED_STEREOPLUSREVERB,   // デフォルトのオーディオパスタイプ
            64,                     // パフォーマンスチャンネルの数
            D_DMUS_AUDIOF_ALL,        // シンセサイザの機能
            &audioParams);          // オーディオパラメータ

        // 受け取ったインターフェイスは使わないので、解放する（Performance が自分で持っている）
        if (dmusic != nullptr) dmusic->Release();
        if (dsound != nullptr) reinterpret_cast<D_IUnknown*>(dsound)->Release();     // D_IDirectSound は前方宣言だけなので、D_IUnknown として解放する

        if (hr != S_OK)
        {
            LogFileAdd("DirectMusicPerformanceオブジェクトの初期化に失敗しました\n");
            MusicDM_End();
            return -2;
        }
    }

    // 最大音量の取得
    g_DmMaxVolume = 0;
    g_DmPerformance->GetGlobalParam(kGuidPerfMasterVolume, (void*)&g_DmMaxVolume, sizeof(long));
    return 0;
}

// DirectMusic の後始末（初期化していなくても呼べる）
int MusicDM_End()
{
    // すべてのサウンドの再生を止める
    if (g_DmPerformance != nullptr)
    {
        g_DmPerformance->Stop(nullptr, nullptr, 0, 0);
        g_DmPerformance->CloseDown();
        g_DmPerformance->Release();
        g_DmPerformance = nullptr;
    }

    // ローダーを解放する
    if (g_DmLoader != nullptr)
    {
        g_DmLoader->Release();
        g_DmLoader = nullptr;
    }

    if (g_DmComInitialized != 0)
    {
        CoUninitialize();
        g_DmComInitialized = 0;
    }
    return 0;
}

// 読み込み：メモリ上のデータから DirectMusicSegment8 を作る
int MusicDM_Load(MusicHandleData* Data)
{
    if (g_DmLoader == nullptr || g_DmPerformance == nullptr) return -1;

    D_DMUS_OBJECTDESC objDesc;
    std::memset(&objDesc, 0, sizeof(objDesc));
    objDesc.dwSize = sizeof(D_DMUS_OBJECTDESC);
    objDesc.dwValidData = D_DMUS_OBJ_MEMORY | D_DMUS_OBJ_CLASS;
    objDesc.guidClass = kClsidDirectMusicSegment;
    objDesc.pbMemData = (BYTE*)Data->DataImage;
    objDesc.llMemLength = (LONGLONG)Data->DataSize;

    D_IDirectMusicSegment8* segment = nullptr;
    g_DmLoader->ClearCache(kIidDirectMusicSegment8);        // 本家は、ここに IID を渡している
    if (g_DmLoader->GetObject(&objDesc, kIidDirectMusicSegment8, (void**)&segment) != S_OK)
    {
        return -1;
    }
    Data->DirectMusicSegment = segment;

    // データ形式を、標準 MIDI ファイルにセット
    segment->SetParam(kGuidStandardMidiFile, 0xFFFFFFFF, 0, 0, nullptr);

    // 音色データのダウンロード
    segment->Download(g_DmPerformance);
    return 0;
}

// ハンドルの後始末：セグメントの解放
int MusicDM_Terminate(MusicHandleData* Data)
{
    D_IDirectMusicSegment8* segment = (D_IDirectMusicSegment8*)Data->DirectMusicSegment;
    if (segment == nullptr) return 0;

    // 音色データの解放
    if (g_DmPerformance != nullptr) segment->Unload(g_DmPerformance);

    // オブジェクトの解放
    if (g_DmLoader != nullptr) g_DmLoader->ReleaseObjectByUnknown(segment);
    segment->Release();
    Data->DirectMusicSegment = nullptr;
    return 0;
}

// 演奏開始
int MusicDM_Play(MusicHandleData* Data, int PlayType)
{
    D_IDirectMusicSegment8* segment = (D_IDirectMusicSegment8*)Data->DirectMusicSegment;
    if (segment == nullptr || g_DmPerformance == nullptr) return -1;

    // ループ設定
    segment->SetRepeats(PlayType == DX_PLAYTYPE_LOOP ? D_DMUS_SEG_REPEAT_INFINITE : 0);

    // 演奏開始（本家は、結果を見ない）
    g_DmPerformance->PlaySegmentEx(
        segment,                // 演奏するセグメント
        nullptr,                // ソングに使用するパラメータ（実装されていない）
        nullptr,                // トランジションに関するパラメータ
        D_DMUS_SEGF_REFTIME,      // フラグ
        0,                      // 開始タイム（0 は直ちに開始）
        nullptr,                // セグメント状態を受け取るポインタ
        nullptr,                // 停止するオブジェクト
        nullptr);               // デフォルトでない場合はオーディオパス

    // 演奏開始時間の保存
    D_REFERENCE_TIME rTime = 0;
    g_DmPerformance->GetTime(&rTime, nullptr);
    Data->StartTime = Dm_ToMilliSec(rTime);

    // テンポラリファイルから再生していることを示すフラグを倒す
    g_Midi.MemImagePlayFlag = FALSE;
    return 0;
}

// 演奏停止
int MusicDM_Stop(MusicHandleData* Data)
{
    if (g_DmPerformance == nullptr) return 0;
    g_DmPerformance->StopEx((D_IDirectMusicSegment8*)Data->DirectMusicSegment, 0, 0);
    return 0;
}

// 周期的処理：演奏中かを調べて、ハンドルの演奏中フラグに反映する
int MusicDM_Process(MusicHandleData* Data)
{
    if (g_DmPerformance == nullptr) return 0;

    const int play = g_DmPerformance->IsPlaying((D_IDirectMusicSegment8*)Data->DirectMusicSegment, nullptr) != S_FALSE;
    if (Data->PlayStartFlag == FALSE)
    {
        // まだ演奏が始まっていなかった場合は、状態が演奏中になったことで、初めて演奏中ということになる
        if (play == TRUE) Data->PlayStartFlag = TRUE;
    }
    else
    {
        // 演奏が始まったあとは、現在の状態がそのまま反映される
        Data->PlayFlag = play;
    }
    return 0;
}

// 現在の再生位置（ミリ秒）。セグメントの状態が取れなければ -1
static int Dm_GetPosition(int StartTime)
{
    if (g_DmPerformance == nullptr) return -1;

    D_REFERENCE_TIME rTime = 0;
    D_MUSIC_TIME time = 0;
    D_IDirectMusicSegmentState* state = nullptr;

    g_DmPerformance->GetTime(&rTime, &time);
    if (g_DmPerformance->GetSegmentState(&state, time) != S_OK) return -1;

    state->GetSeek(&time);
    state->Release();

    // 時間を返す
    return Dm_ToMilliSec(rTime) - StartTime;
}

// ハンドルの現在の再生位置（ハンドルの演奏開始時間からの経過）
int MusicDM_GetMemPosition(MusicHandleData* Data)
{
    return Dm_GetPosition(Data->StartTime);
}

// 現在の再生位置（本家は、g_Midi.StartTime を引く。DirectMusic では、これに値を入れる処理がないので 0 のまま）
int MusicDM_GetPosition()
{
    return Dm_GetPosition(g_Midi.StartTime);
}

// 再生音量のセット（マスター音量）
int MusicDM_SetVolume(int Volume)
{
    if (g_DmPerformance == nullptr) return 0;

    long v = (long)((double)(g_DmMaxVolume - DM_MIN_VOLUME) / 256 * Volume) + DM_MIN_VOLUME;
    if (Volume == 255) v = g_DmMaxVolume;
    g_DmPerformance->SetGlobalParam(kGuidPerfMasterVolume, &v, sizeof(long));
    return 0;
}

#endif // _WIN32
