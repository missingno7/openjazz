
/**
 *
 * @file sound.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created sound.c
 * - 3rd February 2009: Renamed sound.c to sound.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 * Copyright (c) 2015-2026 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the loading, playing and freeing of music and sound effects.
 *
 */


#include "file.h"
#include "sound.h"
#include "util.h"
#include "io/log.h"
#include "platforms/platforms.h"
#if OJ_SDL3
	#include <SDL3/SDL_audio.h>
#else
	#include <SDL_audio.h>
#endif
#include <xmp.h>
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

// default configuration

#ifndef SOUND_FREQ
	#define SOUND_FREQ 44100
#endif
#ifndef SOUND_SAMPLES
	#define SOUND_SAMPLES 2048
#endif
#if MUSIC_SETTINGS == 0
	// low
	#define MUSIC_INTERPOLATION XMP_INTERP_NEAREST
	#define MUSIC_EFFECTS 0
#elif MUSIC_SETTINGS == 1
	// mid
	#define MUSIC_INTERPOLATION XMP_INTERP_LINEAR
	#define MUSIC_EFFECTS 0
#else
	// high
	#define MUSIC_INTERPOLATION XMP_INTERP_SPLINE
	#define MUSIC_EFFECTS XMP_DSP_ALL
#endif

// Constants

#define VOICES 4 // Number of sound effects that can be heard at once

// How much louder than its samples a sound effect is at full volume. Samples have 8 bits, the output has 16. Sound
// effects are played at about half of the volume possible, and everything that is played is mixed at three quarters.
#define SOUND_GAIN (256.0f * (0x40 / 127.0f) * (0xF0 / 256.0f) * 0.75f)

// Full music volume, as a percentage. Compared to the sound effects, the music is as loud as in the original.
#define MUSIC_GAIN 120

// Beats per minute
#define NORMAL_TEMPO 125.0
#define FAST_TEMPO   160.0


// Datatypes

/// Raw sound effect data
typedef struct {
	std::string              name;
	std::vector<signed char> data;
} RawSound;

/// Sound effect data
typedef struct {
	std::vector<signed char> data;
	int                      rate; ///< Samples per second
} Sound;

/// Sound effect being played
typedef struct {
	int                sound;    ///< SE::NONE if there is none
	unsigned long long position; ///< In 65536ths of a sample
	int                left;     ///< Volume on the left, up to 128
	int                right;    ///< Volume on the right, up to 128
} Voice;

namespace {

	// Variables
	std::vector<RawSound> rawSounds;
	Sound sounds[SE::MAX];
	Voice voices[VOICES] = {};
	int lastVoice = 0;
	bool soundsLoaded = false;
	xmp_context xmpC = nullptr;
	SDL_AudioSpec audioSpec = {};
	bool musicPaused = false;
	int musicLoops = 0;
	int musicVolume = 67;
	int soundVolume = MAX_VOLUME;
	int musicFade = 0;
	int soundFade = 0;
	char *currentMusic = nullptr;
	MusicTempo musicTempo = MusicTempo::NORMAL;

	#if OJ_SDL3
	SDL_AudioStream *audioStream = nullptr;
	#elif OJ_SDL2
	SDL_AudioDeviceID audioDevice = 0;
	#endif

	// xmp callbacks for our file class

	unsigned long xmp_read_func(void *dest, unsigned long len, unsigned long nmemb, void *priv){
		auto* f = reinterpret_cast<File*>(priv);
		return f->read(dest, len, nmemb);
	}

	int xmp_seek_func(void *priv, long offset, int whence) {
		auto* f = reinterpret_cast<File*>(priv);
		return f->seek(offset, whence);
	}

	long xmp_tell_func(void *priv) {
		auto* f = reinterpret_cast<File*>(priv);
		return f->tell();
	}

	struct xmp_callbacks xmpCallbacks = {
		xmp_read_func, xmp_seek_func, xmp_tell_func, nullptr
	};

	// Helpers

	void LockAudio() {
	#if OJ_SDL3
		SDL_LockAudioStream(audioStream);
	#elif OJ_SDL2
		SDL_LockAudioDevice(audioDevice);
	#else
		SDL_LockAudio();
	#endif
	}
	void UnlockAudio() {
	#if OJ_SDL3
		SDL_UnlockAudioStream(audioStream);
	#elif OJ_SDL2
		SDL_UnlockAudioDevice(audioDevice);
	#else
		SDL_UnlockAudio();
	#endif
	}
	/**
	 * Get a volume that may have been faded.
	 *
	 * @param volume Volume without fading (0-100)
	 * @param fade By how much it is faded (0-240)
	 *
	 * @return Faded volume (0.0-1.0)
	 */
	float getFadedVolume (int volume, int fade) {
		return std::max((static_cast<float>(volume) / MAX_VOLUME) - (static_cast<float>(fade) / MAX_FADE), 0.0f);
	}

	/**
	 * Add the sound effects being played to the output stream.
	 *
	 * @param stream Output stream
	 * @param frames Number of pairs of samples in the output stream
	 */
	void mixSounds (short* stream, int frames) {
		const float gain = SOUND_GAIN * getFadedVolume(soundVolume, soundFade);

		for (Voice& voice: voices) {
			if (voice.sound == SE::NONE) continue;

			const Sound& sound = sounds[voice.sound];
			const unsigned long long end = static_cast<unsigned long long>(sound.data.size()) << 16;
			const int step = static_cast<int>((static_cast<long long>(sound.rate) << 16) / audioSpec.freq);
			const int left = static_cast<int>(gain * voice.left) >> 7;
			const int right = static_cast<int>(gain * voice.right) >> 7;

			for (int i = 0; (i < frames) && (voice.position < end); i++) {
				const int sample = sound.data[voice.position >> 16];

				stream[i * 2] = CLAMP(stream[i * 2] + (sample * left), -32768, 32767);
				stream[(i * 2) + 1] = CLAMP(stream[(i * 2) + 1] + (sample * right), -32768, 32767);

				voice.position += step;
			}

			if (voice.position >= end) voice.sound = SE::NONE;
		}
	}

	/**
	 * Stop playing sound effects.
	 *
	 * @param index Number of the sound to stop, SE::NONE to stop all of them
	 */
	void stopVoices (int index) {
		for (Voice& voice: voices) {
			if ((index == SE::NONE) || (voice.sound == index)) voice.sound = SE::NONE;
		}
	}

	/**
	 * Callback used to provide data to the audio subsystem.
	 *
	 * @param userdata N/A
	 * @param stream Output stream
	 * @param len Length of data to be placed in the output stream
	 */
	void audioCallback (void * /*userdata*/, unsigned char * stream, int len) {
		// Clear audio buffer
		memset(stream, '\0', len * sizeof(unsigned char));

		// Read the next portion of music into the stream
		if (xmpC && !musicPaused) {
			xmp_play_buffer(xmpC, stream, len, 0);

			// When it starts again, the music sets its own tempo
			if (xmp_get_player(xmpC, XMP_PLAYER_STATE) == XMP_STATE_PLAYING) {
				xmp_frame_info info;
				xmp_get_frame_info(xmpC, &info);

				if (info.loop_count != musicLoops) {
					musicLoops = info.loop_count;
					xmp_set_tempo_factor_relative(xmpC, 1.0);
				}
			}
		}

		if (soundsLoaded) mixSounds(reinterpret_cast<short*>(stream), len / (2 * sizeof(short)));
	}

	#if OJ_SDL3
	void wrapperAudioCallback(void *userdata, SDL_AudioStream *stream, int additional_amount, int /* total_amount */) {
		if (additional_amount > 0) {
			Uint8 *data = SDL_stack_alloc(Uint8, additional_amount);
			if (data) {
				// call old function
				audioCallback(userdata, data, additional_amount);
				SDL_PutAudioStreamData(stream, data, additional_amount);
				SDL_stack_free(data);
			}
		}
	}
	#endif
}

/**
 * Initialise audio.
 */
void openAudio () {
	bool audioOk = false;

	// Set up SDL audio
#if OJ_SDL3
	audioSpec = { SDL_AUDIO_S16, 2, SOUND_FREQ };
	audioStream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
		&audioSpec, wrapperAudioCallback, nullptr);
	audioOk = (audioStream != nullptr);
#else
	SDL_AudioSpec asDesired = {};
	asDesired.freq = SOUND_FREQ;
	asDesired.format = AUDIO_S16SYS;
	asDesired.channels = 2;
	asDesired.samples = SOUND_SAMPLES;
	asDesired.callback = audioCallback;
	asDesired.userdata = nullptr;

	#if OJ_SDL2
	audioDevice = SDL_OpenAudioDevice(nullptr, 0, &asDesired, &audioSpec, 0);
	audioOk = (audioDevice != 0);
	#else
	// SDL converts if the device does not support this
	audioOk = (SDL_OpenAudio(&asDesired, nullptr) == 0);
	audioSpec = asDesired;
	#endif
#endif

	if(!audioOk) {
		LOG_ERROR("Unable to open audio: %s", SDL_GetError());
		return;
	}

#if OJ_SDL3
	LOG_DEBUG("Opened %dHz Audio", audioSpec.freq);
#else
	LOG_DEBUG("Opened %dHz Audio with %d samples", audioSpec.freq, audioSpec.samples);
#endif

	if((xmpC = xmp_create_context()) == nullptr) {
		LOG_ERROR("Unable to load xmp!");
	}

	// Load sounds
	soundsLoaded = loadSounds("SOUNDS.000");

	// Start audio for sfx to work
#if OJ_SDL3
	SDL_ResumeAudioDevice(SDL_GetAudioStreamDevice(audioStream));
#elif OJ_SDL2
	SDL_PauseAudioDevice(audioDevice, 0);
#else
	SDL_PauseAudio(0);
#endif
}


/**
 * Stop audio.
 */
void closeAudio () {
	stopMusic();
	freeSounds();
	rawSounds.clear();

#if OJ_SDL3
	SDL_CloseAudioDevice(SDL_GetAudioStreamDevice(audioStream));
	SDL_DestroyAudioStream(audioStream);
	audioStream = nullptr;
#elif OJ_SDL2
	SDL_CloseAudioDevice(audioDevice);
	audioDevice = 0;
#else
	SDL_CloseAudio();
#endif

	xmp_free_context(xmpC);
	xmpC = nullptr;
}


/**
 * Play music from the specified file.
 *
 * @param fileName Name of a file containing music data.
 * @param restart Restart music when same file is played.
 */
void playMusic (const char * fileName, bool restart) {
	/* Only stop any existing music playing, if a different file
	   should be played or a restart has been requested. */
	if ((currentMusic && (strcmp(fileName, currentMusic) == 0)) && !restart)
		return;

	stopMusic();

	LockAudio();

	// Load the music file
	FilePtr file;
	try {
		file = std::make_unique<File>(fileName, PATH_TYPE_GAME);
	} catch (int e) {
		UnlockAudio();
		return;
	}

	// Save current music filename
	if (currentMusic) delete[] currentMusic;
	currentMusic = createString(fileName);

	// Load the file into libxmp
	bool loadOk = false;
	if(xmpC)
		loadOk = (xmp_load_module_from_callbacks(xmpC, file.get(), xmpCallbacks) == 0);

	if(loadOk) {
		xmp_start_player(xmpC, audioSpec.freq, 0);
		xmp_set_player(xmpC, XMP_PLAYER_INTERP, MUSIC_INTERPOLATION);
		xmp_set_player(xmpC, XMP_PLAYER_DSP, MUSIC_EFFECTS);
		xmp_set_player(xmpC, XMP_PLAYER_AMP, 2); // add loudness
	} else {
		LOG_ERROR("Could not play music file: %s", fileName);
		delete[] currentMusic;
		currentMusic = nullptr;
	}

	// Re-apply volume setting
	setMusicVolume(musicVolume);

	// Start the audio playing
	musicPaused = false;
	musicLoops = 0;
	musicTempo = MusicTempo::NORMAL;

	UnlockAudio();
}


/**
 * Pauses and Unpauses the current music. It starts from the beginning again.
 *
 * @param pause set to true to pause
 */
void pauseMusic (bool pause) {
	LockAudio();

	stopVoices(SE::NONE);

	if (musicPaused && !pause && xmpC) {
		xmp_restart_module(xmpC);
		musicLoops = 0;
	}

	musicPaused = pause;

	UnlockAudio();
}


/**
 * Stop the current music.
 */
void stopMusic () {
	// Stop the music playing
	LockAudio();

	if(xmpC) {
		int state = xmp_get_player(xmpC, XMP_PLAYER_STATE);
		if (state == XMP_STATE_LOADED || state == XMP_STATE_PLAYING) {
			xmp_end_player(xmpC);
			xmp_release_module(xmpC);
		}
	}

	// Cleanup
	if (currentMusic) {
		delete[] currentMusic;
		currentMusic = nullptr;
	}

	musicFade = soundFade = 0;

	UnlockAudio();
}


/**
 * Gets the current music volume
 *
 * @return music volume (0-100)
 */
int getMusicVolume () {
	return musicVolume;
}


/**
 * Sets the music volume
 *
 * @param volume new volume (0-100)
 */
void setMusicVolume (int volume) {
	musicVolume = CLAMP(volume, 0, MAX_VOLUME);

	LockAudio();

	// only access music player settings when playing
	if (xmpC && xmp_get_player(xmpC, XMP_PLAYER_STATE) == XMP_STATE_PLAYING)
		xmp_set_player(xmpC, XMP_PLAYER_VOLUME, static_cast<int>(MUSIC_GAIN * getFadedVolume(musicVolume, musicFade)));

	UnlockAudio();
}


/**
 * Gets the current music tempo
 *
 * @return music tempo (NORMAL, FAST)
 */
MusicTempo getMusicTempo () {
	return musicTempo;
}


/**
 * Sets the music tempo
 *
 * @param tempo new tempo (NORMAL, FAST)
 */
void setMusicTempo (MusicTempo tempo) {
	LockAudio();

	musicTempo = tempo;

	// only access music player settings when playing
	if (xmpC && xmp_get_player(xmpC, XMP_PLAYER_STATE) == XMP_STATE_PLAYING) {
		xmp_frame_info info;
		xmp_get_frame_info(xmpC, &info);

		xmp_set_tempo_factor_relative(xmpC, info.bpm / ((tempo == MusicTempo::FAST)? FAST_TEMPO: NORMAL_TEMPO));
	}

	UnlockAudio();
}


/**
 * Load raw sound clips from the specified file.
 *
 * @param fileName Name of a file containing sound clips
 */
bool loadSounds (const char *fileName) {
	FilePtr file, common;

	try {
		file = std::make_unique<File>(fileName, PATH_TYPE_GAME);
	} catch (int e) {
		return false;
	}

	// Checking sound file header
	char *identifier1 = file->loadString(3);
	char identifier2 = file->loadChar();
	if (strncmp(identifier1, "sfx", 2) != 0 || identifier2 != 0x1A) {
		LOG_ERROR("Sound data not valid!");
		delete[] identifier1;
		return false;
	}
	delete[] identifier1;


	// Locate the header data
	file->seek(file->getSize() - 4, true);
	int headerOffset = file->loadInt();

	// Calculate number of sounds
	int count = std::min((file->getSize() - headerOffset) / 18, SE::MAX - 1);
	LOG_TRACE("Loading %d sounds...", count);

	// Load sound clips
	rawSounds.clear();

	for (int i = 0; i < count; i++) {

		RawSound sound;

		file->seek(headerOffset + (i * 18), true);

		// Read the name of the clip
		std::unique_ptr<char[]> name(file->loadString(12));
		sound.name = name.get();

		// Read the offset of the clip
		int offset = file->loadInt();

		// Read the length of the clip
		int length = file->loadShort();

		File* source = file.get();

		if (offset < 0) {

			// The clip is in the file for the first episode

			try {
				if (!common) common = std::make_unique<File>("SOUNDS.000", PATH_TYPE_GAME);
			} catch (int e) {
				continue;
			}

			source = common.get();
			offset = -offset;

		}

		// Read the clip
		source->seek(offset, true);
		std::unique_ptr<unsigned char[]> data(source->loadBlock(length));
		sound.data.assign(data.get(), data.get() + length);

		rawSounds.push_back(sound);

	}

	resampleSounds();

	return true;
}


/**
 * Choose the sound clip to be played for a sound.
 *
 * @param index Number of the sound, not counting SE::NONE
 * @param name Name of the clip, or the beginning of it. The sound is deleted if this is empty
 * @param rate Samples per second
 */
void resampleSound (int index, const char* name, int rate) {
	// Skip SE::NONE
	int se = index + 1;

	if(!isValidSoundIndex(static_cast<SE::Type>(se))) {
		LOG_ERROR("Cannot resample Sound Index %d", se);
		return;
	}

	LockAudio();

	stopVoices(se);
	sounds[se].data.clear();
	sounds[se].rate = rate;

	UnlockAudio();

	// Empty names will just delete sounds
	if (!name[0]) return;

	std::string key = name;
	for (char& c: key) c = toupper(c);

	// Search for matching sound
	for (const RawSound& rawSound: rawSounds) {
		if (rawSound.name.compare(0, key.length(), key) != 0) continue;

		LOG_MAX("Sound index %d: %s", se, name);

		LockAudio();
		sounds[se].data = rawSound.data;
		UnlockAudio();

		return;
	}

	LOG_WARN("Cannot find sound %s!", name);
}


/**
 * Match all sound clips to the sounds of the menus.
 */
void resampleSounds() {
	freeSounds();

	for (size_t i = 0; i < rawSounds.size(); i++) {
		int rate = 11025;

		if (i + 1 == SE::JUMPA) rate = 13000;
		else if (i + 1 == SE::ORB) rate = 10000;

		resampleSound(i, rawSounds[i].name.c_str(), rate);
	}
}


/**
 * Set the speed of a sound clip.
 *
 * @param se Number of the sound
 * @param rate Samples per second
 *
 * @return The previous rate
 */
int setSoundRate(SE::Type se, int rate) {
	LockAudio();

	const int oldRate = sounds[se].rate;
	sounds[se].rate = rate;

	UnlockAudio();

	return oldRate;
}


/**
 * Delete sound effect data.
 */
void freeSounds() {
	LockAudio();

	stopVoices(SE::NONE);
	lastVoice = 0;

	for (Sound& sound: sounds) sound.data.clear();

	UnlockAudio();
}


/**
 * Set the sound clip to be played. It replaces the sound that has been playing the longest.
 *
 * @param index Number of the sound to play
 * @param pan Where the sound comes from, -127 (left) to 127 (right)
 */
void playSound(SE::Type index, int pan) {
	// silently ignore
	if (!soundsLoaded || index == SE::NONE) return;

	// out of range
	if (!isValidSoundIndex(index)) {
		LOG_WARN("Cannot play invalid sound %d", index);
		return;
	}

	pan = CLAMP(pan, -127, 127);

	LockAudio();

	lastVoice = (lastVoice + 1) % VOICES;

	voices[lastVoice].sound = sounds[index].data.empty()? SE::NONE: index;
	voices[lastVoice].position = 0;
	voices[lastVoice].left = (pan > 0)? 129 - pan: 128;
	voices[lastVoice].right = (pan > 0)? 128: 127 + pan;

	UnlockAudio();
}


/**
 * Stop playing sound effects.
 */
void stopSounds() {
	LockAudio();
	stopVoices(SE::NONE);
	UnlockAudio();
}


/**
 * Check if a sound clip is playing.
 *
 * @param index Number of the sound to check
 *
 * @return Whether the sound is playing
 */
bool isSoundPlaying (SE::Type index) {
	if (index == SE::NONE) return false;

	for (const Voice& voice: voices) {
		if (voice.sound == index) return true;
	}

	return false;
}


/**
 * Gets the current sound effect volume
 *
 * @return sound volume (0-100)
 */
int getSoundVolume () {
	return soundVolume;
}


/**
 * Sets the sound effect volume
 *
 * @param volume new volume (0-100)
 */
void setSoundVolume (int volume) {
	soundVolume = CLAMP(volume, 0, MAX_VOLUME);
}


/**
 * Make everything quieter than it was, until the music is stopped.
 *
 * @param music By how much to fade the music (0-240)
 * @param sound By how much to fade sound effects (0-240)
 */
void fadeVolumes (int music, int sound) {
	LockAudio();

	musicFade += music;
	soundFade += sound;

	setMusicVolume(musicVolume);

	UnlockAudio();
}
