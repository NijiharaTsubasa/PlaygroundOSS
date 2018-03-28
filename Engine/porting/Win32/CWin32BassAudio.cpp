#include "CWin32BassAudio.h"
#include "CSoundAnalysis.h"
#include "CWin32Platform.h"

CWin32BassAudio::CWin32BassAudio() : opened(false), loaded(false), path(NULL), totalPlayTime(0), loop(false), postFadeCallback(nothing), loopCount(0), baseVolume(1.0f), fadeEndTime(0), fadeEndVolume(0.0f)
{
	
}


CWin32BassAudio::~CWin32BassAudio()
{
	closeAudio();
}

bool CWin32BassAudio::openAudio(const char* file, bool noLoop) {
	tryGetAudio(file, true);
	if (!path) {
		tryGetAudio(file, false);
	}
	opened = path ? true : false;
	loaded = false;
	loop = !noLoop;
	loopCount = 0;
	totalPlayTime = 0;
	baseVolume = 1.0f;
	fadeEndTime = 0;
	fadeEndVolume = 0.0f;
	if (opened) {
		sSoundAnalysisData analysisData;
		if (GetSoundAnalysisData(path, &analysisData)) {
			totalPlayTime = (u32)analysisData.m_totalTime;
		}
	}
	return opened;
}

bool CWin32BassAudio::loadAudio() {
	if (!opened) {
		return false;
	}
	if (loaded) {
		return true;
	}
	FILE* fp = fopen(path, "rb");
	fseek(fp, 0, SEEK_END);
	int length = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if (CPFInterface::getInstance().platform().useEncryption()) {
		u8 header[16];
		fread(header, 1, 16, fp);
		int result = dec.decryptSetup((const u8*)path, header);
		if (result == 2) {
			result = 16;
		} else if (result == 1) {
			result = 4;
		}
		fseek(fp, result, SEEK_SET);
		length -= result;
	}
	fileContent = new char[length];
	fread(fileContent, length, 1, fp);
	fclose(fp);
	if (CPFInterface::getInstance().platform().useEncryption()) {
		dec.decryptBlck(fileContent, length);
	}
	if (loop) { //BGM
		sample = BASS_StreamCreateFile(true, fileContent, 0, length, BASS_SAMPLE_LOOP);
		channel = sample;
	}
	else { //SE
		sample = BASS_SampleLoad(true, fileContent, 0, length, 255, 0);
		channel = 0;
	}
	if (!sample) {
		loaded = false;
		delete[] fileContent;
		return false;
	}
	loaded = true;
	return true;
}

void CALLBACK BASS_AUDIO_FADE_CALLBACK(HSYNC handle, DWORD channel, DWORD data, void *user) {
	if (data != BASS_ATTRIB_VOL) {
		return;
	}
	CWin32BassAudio* audio = (CWin32BassAudio*)user;
	switch (audio->postFadeCallback) {
	case stop:
		BASS_ChannelStop(audio->channel);
		break;
	case pause:
		BASS_ChannelPause(audio->channel);
	}
	audio->postFadeCallback = nothing;
	audio->fadeEndTime = 0;
}

void CALLBACK BASS_AUDIO_LOOP_CALLBACK(HSYNC handle, DWORD channel, DWORD data, void *user) {
	CWin32BassAudio* audio = (CWin32BassAudio*)user;
	audio->loopCount++;
}

void CWin32BassAudio::play(int msec, float toVol, float fromVol) {
	if (!opened) { return; }
	if (!loaded) { loadAudio(); }
	if (!loaded) { return; }
	postFadeCallback = nothing;
	if (BASS_ChannelIsActive(channel) == BASS_ACTIVE_PAUSED) {
		return resume(msec, toVol);
	}
	else if (loop && BASS_ChannelIsActive(channel) == BASS_ACTIVE_PLAYING) {
		return;
	}
	BASS_ChannelStop(channel);
	if (!loop) {
		channel = BASS_SampleGetChannel(sample, false);
	}
	BASS_ChannelSetAttribute(channel, BASS_ATTRIB_VOL, msec ? volume(fromVol) : volume(toVol));
	BASS_ChannelPlay(channel, !loop);
	fadeEndVolume = volume2(toVol);
	if (msec) {
		setFadeTime(msec);
		BASS_ChannelSlideAttribute(channel, BASS_ATTRIB_VOL, volume(toVol), msec);
	}
	loopCount = 0;
	BASS_ChannelSetSync(channel, BASS_SYNC_SLIDE, 0, BASS_AUDIO_FADE_CALLBACK, this);
	BASS_ChannelSetSync(channel, BASS_SYNC_END|BASS_SYNC_MIXTIME, 0, BASS_AUDIO_LOOP_CALLBACK, this);
}

void CWin32BassAudio::stop(int msec, float toVol) {
	if (!isPlaying()) { return; }
	fadeEndVolume = volume2(toVol);
	if (msec) {
		postFadeCallback = _postFadeCallback::stop;
		setFadeTime(msec);
		BASS_ChannelSlideAttribute(channel, BASS_ATTRIB_VOL, volume(toVol), msec);
	}
	else {
		BASS_ChannelStop(channel);
	}
}

void CWin32BassAudio::setVolume(float vol) {
	float baseVolumeBefore = baseVolume;
	baseVolume = volume2(vol);
	if (!fadeEndTime) {
		BASS_ChannelSetAttribute(channel, BASS_ATTRIB_VOL, volume(fadeEndVolume));
	} else {
		float currentVolume;
		BASS_ChannelGetAttribute(channel, BASS_ATTRIB_VOL, &currentVolume);
		BASS_ChannelSetAttribute(channel, BASS_ATTRIB_VOL, currentVolume / baseVolumeBefore * baseVolume);
		BASS_ChannelSlideAttribute(channel, BASS_ATTRIB_VOL, volume(fadeEndVolume), fadeEndTime - (int)(CPFInterface::getInstance().platform().nanotime() / 1000000LL));
	}
}

void CWin32BassAudio::setPan(float pan) {
	BASS_ChannelSetAttribute(channel, BASS_ATTRIB_PAN, min(max(pan, -1.0f), 1.0f));
}

void CWin32BassAudio::setMasterVolume(float vol, bool isSE) {
	if (isSE) {
		BASS_SetConfig(BASS_CONFIG_GVOL_SAMPLE, volume2(vol) * 10000);
	}
	else {
		BASS_SetConfig(BASS_CONFIG_GVOL_STREAM, volume2(vol) * 10000);
	}
}

void CWin32BassAudio::closeAudio() {
	if (loaded) {
		BASS_ChannelStop(channel);
		if (loop) {
			BASS_StreamFree(sample);
		}
		else {
			BASS_SampleFree(sample);
		}
		delete[] fileContent;
	}
	loaded = false;
	opened = false;
	delete[] path;
	path = NULL;
	totalPlayTime = 0;
}

void CWin32BassAudio::pause(int msec, float toVol) {
	if (!isPlaying()) { return; }
	fadeEndVolume = volume2(toVol);
	if (msec) {
		postFadeCallback = _postFadeCallback::pause;
		setFadeTime(msec);
		BASS_ChannelSlideAttribute(channel, BASS_ATTRIB_VOL, volume(toVol), msec);
	} else {
		BASS_ChannelPause(channel);
	}
}

void CWin32BassAudio::resume(int msec, float toVol) {
	if (!opened) { return; }
	if (!loaded) { return; }
	if (BASS_ChannelIsActive(channel) != BASS_ACTIVE_PAUSED) { return; }
	BASS_ChannelSetAttribute(channel, BASS_ATTRIB_VOL, msec ? 0 : volume(toVol));
	BASS_ChannelPlay(channel, false);
	postFadeCallback = nothing;
	fadeEndVolume = volume2(toVol);
	if (msec) {
		setFadeTime(msec);
		BASS_ChannelSlideAttribute(channel, BASS_ATTRIB_VOL, volume(toVol), msec);
	}
}

void CWin32BassAudio::seek(int msec) {
	if (!opened) { return; }
	if (!loaded) { return; }
	BASS_ChannelSetPosition(channel, BASS_ChannelSeconds2Bytes(channel, msec / 1000.0f), BASS_POS_BYTE);
}

s32 CWin32BassAudio::tell() {
	if (!opened) { return 0; }
	if (!loaded) { return 0; }
	return 1000 * (loopCount * totalPlayTime + BASS_ChannelBytes2Seconds(channel, BASS_ChannelGetPosition(channel, BASS_POS_BYTE)));
}

s32 CWin32BassAudio::getState() {
	if (!opened) { return IClientRequest::E_SOUND_STATE_INVALID_HANDLE; }
	if (!loaded) { return IClientRequest::E_SOUND_STATE_INVALID_HANDLE; }
	switch (BASS_ChannelIsActive(channel)) {
	case BASS_ACTIVE_PLAYING: return IClientRequest::E_SOUND_STATE_PLAY;
	case BASS_ACTIVE_PAUSED: return IClientRequest::E_SOUND_STATE_PAUSE;
	}
	return IClientRequest::E_SOUND_STATE_STOP;
}

void CWin32BassAudio::fade(int msec, float toVol) {
	if (!isPlaying()) { return; }
	fadeEndVolume = volume2(toVol);
	if (msec) {
		postFadeCallback = nothing;
		setFadeTime(msec);
		BASS_ChannelSlideAttribute(channel, BASS_ATTRIB_VOL, volume(toVol), msec);
	}
	else {
		BASS_ChannelSetAttribute(channel, BASS_ATTRIB_VOL, volume(toVol));
	}
}

void CWin32BassAudio::init(HWND hWnd) {
	if (HIWORD(BASS_GetVersion()) != BASSVERSION) {
		klb_assertAlways(false, "An incorrect version of BASS.DLL was loaded");
		return;
	}
	BASS_Init(-1, 44100, 0, hWnd, NULL);
}

void CWin32BassAudio::free() {
	BASS_Free();
}