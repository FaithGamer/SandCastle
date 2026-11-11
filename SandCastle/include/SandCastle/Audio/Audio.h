#pragma once

#include <deque>
#include <vector>
#include <miniaudio/miniaudio.h>
#include "SandCastle/Internal/Singleton.h"
#include "SandCastle/Audio/SoundHandle.h"
#include "SandCastle/Audio/Sound.h"
#include "SandCastle/Audio/HighrateSound.h"

namespace SandCastle
{
	class Assets;
	class Engine;
	class Systems;
	struct SoundFilter;
	/// @brief Audio backend singleton wrapping miniaudio.
	/// Manages a hierarchy of named channels (with per-channel volume), creates
	/// Sound and HighrateSound assets, and exposes a low-level SoundHandle API
	/// for direct playback. Built-in spike-protection ducks output if a runaway
	/// volume spike is detected.
	class Audio : public Singleton<Audio>
	{
	public:

		Audio();
		~Audio();

		/// @brief Add an audio channel, example "Music", "FX"...
		/// @param channel The name of the channel
		/// @param parent The name of the parent audio channel, example "Master"
		/// @return a unique identifier. (low level API only)
		static void AddChannel(const String& channel, const String& parent = "");
		/// @brief Set the volume of a named channel; cascades to its children.
		static void SetChannelVolume(const String& channel, float volume);
		/// @brief When enabled, the named channel is muted while the window is minimized
		/// and restored to its previous volume when the window is un-minimized.
		static void SetMuteWhenMinmized(const String& channel, bool mute = true);
		/// @brief Current audio-clock time, in frames at GetSampleRate(). Advances as the
		/// device consumes audio; the reference for Sound::PlayAt.
		static uint64_t GetTime();
		/// @brief Sample rate of the audio clock (the output device's).
		static uint32_t GetSampleRate();
		/// @brief Resolve a channel name to its underlying numeric id.
		static unsigned int GetChannel(const String& channel);
		//High level API
		/// @brief Every sound used in game must first be created with this method.
		/// @param filename the name of the file (not the full path)
		/// @return The sound.
		static Sound* MakeSound(const String& filename, const String& channel);
		/// @brief Create a sound that can switch to playing a loop when the
		/// rate of playing (call to Play()) it is over a certain threshold.
		/// There can be multiple loops, each representing a given rate.
		/// The different sound will fade in and out of each other depending
		/// On the rate that is set.
		/// @param path 
		/// @param channel 
		/// @return 
		static HighrateSound* MakeHighrateSound(const String& filename, const String& channel);
		/// @brief Resolve a sound's filename to its absolute path on disk.
		static String Path(const String& filename);
		/// @brief Low level API, most likely you don't need this
		static SoundHandle MakeHandle(const String& path, bool play = true);
		/// @brief Low level API, most likely you don't need this
		static SoundHandle MakeHandle(const String& path, unsigned int channel, bool play = true);
		/// @brief How many Sounds (HighrateSounds included) have been made so far.
		static size_t GetSoundCount();
		/// @brief The i-th Sound made, in creation order (MakeSound and MakeHighrateSound
		/// share the count). The pointer stays valid for the whole session, so a game can
		/// note GetSoundCount() before loading a set of sounds and walk the new ones after.
		static Sound* GetSound(size_t i);
		/// @brief Window (seconds) Sound::GetPlayRate / GetRequestRate are smoothed over
		/// (an exponential average: a play adds 1/window, then decays by e every window).
		/// 0.5 s by default.
		static void SetPlayRateWindow(float seconds);
		static float GetPlayRateWindow();

	private:
		friend Engine;
		friend Sound;
		static SoundHandle MakeHandleOnGroup(const String& path, ma_sound_group* group, bool play);
		// A sound's own bus for Sound::SetHighPass: a group (no pitch, no spatialization)
		// and a 2nd-order hpf node, both left out of the graph until engaged.
		static SoundFilter* MakeSoundFilter(unsigned int channel);
		// Engaged: bus -> hpf -> channel. Out: bus -> channel, the hpf not pulled at all.
		static void EngageSoundFilter(SoundFilter* filter, unsigned int channel, bool engage);
		friend Systems;
		friend Assets;
		void Init();
		void PostAssetInit();
		void Update();
		void LoadSound(const String& path);
		void SpikeProtectionUpdate();
		void OnMinimized(bool minimized);
		void OnFocus(bool focus);
	private:
		friend sptr<Audio> Singleton<Audio>::Instance();
		friend void Singleton<Audio>::Kill();

		//Backend
		ma_engine* m_engine = nullptr;
		std::vector<ma_sound*> m_maSounds;
		std::vector<ma_sound_group*> m_channels;

		//collection
		std::unordered_map<String, String> m_filenameToPath;
		std::vector<String> m_channelNames;
		std::vector<bool> m_muteWhenMinimized;
		std::vector<float> m_preMinimizeVolumes;
		bool m_minimizeMuted = false;
		std::deque<Sound> m_sounds; // deque: MakeSound hands out pointers, which must survive later emplaces
		std::deque<HighrateSound> m_hrSounds;
		std::vector<Sound*> m_allSounds; // both deques, in creation order
		float m_rateWindow = 0.5f;
	
		float m_spikeDetector = 0.f;
		std::vector<float> m_spikeLastVolumes;
		float m_spikeMuter = 0.f;
		float m_spikeMuterTimeMax = 0.f;
		size_t m_soundCount = 0;
	};
}