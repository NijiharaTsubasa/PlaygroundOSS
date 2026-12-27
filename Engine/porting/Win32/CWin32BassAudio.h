#pragma once
#include "bass.h"
#include "encryptFile.h"
#include "CPFInterface.h"
#include "CWin32PathConv.h"
#pragma comment(lib, "bass.lib")
enum _postFadeCallback { nothing, stop, pause };

class CWin32BassAudio
{
	friend void CALLBACK BASS_AUDIO_FADE_CALLBACK(HSYNC handle, DWORD channel, DWORD data, void *user);
	friend void CALLBACK BASS_AUDIO_LOOP_CALLBACK(HSYNC handle, DWORD channel, DWORD data, void *user);
private:
	CDecryptBaseClass dec;
	HSAMPLE sample;
	HCHANNEL channel;
	bool opened;
	bool loaded;
	const char* path;
	int totalPlayTime;
	char* fileContent;
	bool loop;
	static bool decompressBGM;
	bool predecode;
	bool started;
	LONG loopDurationMs;
	volatile LONG loopElapsedMs;
	float baseVolume;
	int fadeEndTime;
	float fadeEndVolume;
	inline bool isPlaying() {
		return opened && loaded && BASS_ChannelIsActive(channel) == BASS_ACTIVE_PLAYING;
	}
	inline float volume(float src) {
		return baseVolume * max(0.0f, min(1.0f, src));
	}
	static inline float volume2(float src) {
		return max(0.0f, min(1.0f, src));
	}
	inline void setFadeTime(int msec) {
		fadeEndTime = (int)(CPFInterface::getInstance().platform().nanotime() / 1000000LL) + msec;
	}
	void tryGetAudio(const char* file, bool external) {
		CWin32PathConv& pathconv = CWin32PathConv::getInstance();
		bool isInstall = false;
		auto clearPath = [&] {
			delete[] path;
			path = NULL;
			isInstall = false;
		};
		path = pathconv.fullpath(file, ".mp3", &isInstall);
		if (external && isInstall) { clearPath(); }
		if (!path) {
			path = pathconv.fullpath(file, ".ogg", &isInstall);
		}
		if (external && isInstall) { clearPath(); }
		if (!path) {
			path = pathconv.fullpath(file, ".wav", &isInstall);
		}
		if (external && isInstall) { clearPath(); }
	}
	_postFadeCallback postFadeCallback;
public:
	CWin32BassAudio();
	~CWin32BassAudio();
	bool openAudio(const char* file, bool noLoop);
	bool loadAudio();
	static void setDecompressBGM(bool enabled) { decompressBGM = enabled; }
	void play(int msec, float toVol, float fromVol);
	void stop(int msec, float toVol);
	void setVolume(float volume);
	void setPan(float pan);
	static void setMasterVolume(float vol, bool isSE);
	void closeAudio();
	void pause(int msec, float toVol);
	void resume(int msec, float toVol);
	void seek(int msec);
	s32 tell();
	inline s32 getTotalPlayTime() {
		return totalPlayTime;
	};
	s32 getState();
	void fade(int msec, float toVol);
	inline bool isActive() { return opened; }
	static void init(HWND hWnd);
	static void free();
};
