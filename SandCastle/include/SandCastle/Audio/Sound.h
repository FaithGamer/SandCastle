#pragma once
#include "SandCastle/Core/std_macros.h"
#include "SandCastle/Audio/SoundHandle.h"

namespace SandCastle
{
	class Audio;
	/// @brief Internal: a Sound's own bus for Sound::SetHighPass. Its instances mix into
	/// `bus`, which goes straight to the channel while the filter is out, or through
	/// `hpf` while it is engaged.
	struct SoundFilter
	{
		ma_sound_group bus;
		ma_hpf_node hpf;
		bool engaged = false;
	};
	/// @brief High-level audio asset built on top of miniaudio.
	/// Holds one or more variants randomly picked at Play time, applies a
	/// random pitch within `pitchVariation`, and enforces a minimum interval
	/// between successive Plays so spammy triggers don't pile up.
	///
	/// Every Sound also measures its own play rate (GetPlayRate / GetRequestRate,
	/// smoothed over Audio::SetPlayRateWindow) and carries a gain multiplier
	/// (SetGain) and a high-pass filter (SetHighPass), both applied to its playing
	/// instances, so a game can thin out the sounds crowding its mix. Cost: two
	/// multiplies per sound per frame for the rates; nothing for the filter until
	/// the first non-zero cutoff, then one sound group + one 2nd-order biquad
	/// (5 multiply-adds per sample per channel) for that sound while it is engaged.
	class Sound
	{
		typedef size_t ID;
	public:
		virtual ~Sound() = default;
		/// @brief Add an alternate file picked randomly at Play() time.
		void AddVariant(String filename);
		/// @brief Play once. Optional fade-in and pitch override (-1 = use defaults).
		virtual void Play(float fadeIn = 0.f, float pitch = -1);
		/// @brief Start playing in a loop.
		virtual void Loop(float fadeIn = 0.f, float pitch = -1);
		/// @brief Start at an absolute audio-clock time (Audio::GetTime), once or looping.
		/// Sounds scheduled on the same clock start sample-accurately relative to each
		/// other: schedule a loop at `t + intro->GetLengthInFrames()` to chain it
		/// gaplessly after an intro started at `t`. No fade, pitch 1.
		void PlayAt(uint64_t engineFrame, bool loop = false);
		/// @brief Length of the first variant in audio-clock frames (0 if unknown).
		uint64_t GetLengthInFrames();
		/// @brief Turn looping on or off for the instances playing now (later plays choose
		/// their own). Off, a looping instance finishes its current pass and stops there.
		void SetLooping(bool loop);
		/// @brief Stop active instances with optional fade-out (-1 = immediate).
		virtual void Stop(float fadeOut = -1.f);
		/// @brief Internal per-frame update (fade timers, instance cleanup).
		virtual void Update();
		/// @brief Override pitch for currently playing instances. Negative = unchanged.
		virtual void SetPitch(float pitch);
		/// @brief True if at least one instance is currently playing (or scheduled with PlayAt).
		virtual bool IsPlaying();
		/// @brief Set per-sound linear volume (combined with channel volume).
		void SetVolume(float volume);
		/// @brief The per-sound linear volume set with SetVolume (1 by default), gain not included.
		float GetVolume() const { return m_volume; }
		/// @brief File name of the first variant (no folder), for tools and logs.
		const String& GetName() const { return m_name; }
		/// @brief Plays per second that actually started (throttled calls not counted),
		/// smoothed over Audio::SetPlayRateWindow.
		float GetPlayRate() const { return m_playRate; }
		/// @brief Play calls per second, throttled ones included, same smoothing.
		float GetRequestRate() const { return m_requestRate; }
		/// @brief The most plays per second the `timeBetweenPlay` throttle lets through
		/// on average (1 / its mean interval).
		float GetMaxRate() const;
		/// @brief Gain multiplier on every playing and future instance, on top of the
		/// volume and the fades (1 = untouched). Applied once a frame, in Update.
		void SetGain(float gain);
		float GetGain() const { return m_gain; }
		/// @brief High-pass cutoff (Hz) the sound's instances are filtered at; 0 = no filter.
		/// The cutoff glides there in log-frequency (Audio's ~30 ms glide), so it can be
		/// set every frame without zipper noise. The first non-zero cutoff gives the sound
		/// its own bus (a sound group + an hpf node, kept for the session); instances
		/// already playing stay unfiltered, every later one goes through it. Back at 0 the
		/// filter is taken out of the graph (the bus stays, as a plain pass-through).
		void SetHighPass(float cutoffHz);
		/// @brief The cutoff SetHighPass asked for.
		float GetHighPassTarget() const { return m_cutoffTarget; }
		/// @brief The cutoff the filter is at right now (0 = out of the graph).
		float GetHighPass() const { return m_cutoff; }
	protected:
		friend Audio;
		void PlayPrivate(bool loop = false, float fadeIn = 0.f, float pitch = -1, uint64_t startFrame = 0);
		/// @brief A new instance of `path`, on the sound's own bus once it has one, else its channel.
		SoundHandle MakeInstance(const String& path, bool play);
		void UpdateFilter();
		// Shutdown: stops every instance, then frees the bus (~Audio, before the channels go).
		virtual void ReleaseFilter();
		Sound(unsigned int channel);
	public:
		/// @brief Random pitch jitter range (in semitones-equivalent) added to each Play.
		float pitchVariation = 0.f;
		/// @brief Min/max time (seconds) between two successive Play calls; calls within this window are throttled.
		std::pair<float, float> timeBetweenPlay = std::make_pair(0.02f, 0.06f);
		/// @brief Free tag for the game's own policy (e.g. which sounds a mixer may thin
		/// out). The engine never reads it.
		bool cuttable = false;
	protected:
		ID m_id = 0;
		String m_assetPath;
		unsigned int m_channel = 0;
		std::list<SoundHandle> m_instances;
		std::vector<float> m_timers;
		std::vector<String> m_variants;
		float m_fadeOut = -1.f;
		float m_fadeIn = -1.f;
		float m_fadeVolume = 0.f;
		float m_volume = 1.f;
		float m_timeBetweenPlay = 0.05f;
		bool m_playedThisIteration = false;
		bool m_volumeChanged = false;
		String m_name;
		float m_playRate = 0.f;
		float m_requestRate = 0.f;
		float m_gain = 1.f;
		bool m_gainChanged = false;
		float m_cutoff = 0.f;
		float m_cutoffTarget = 0.f;
		float m_cutoffApplied = 0.f;
		SoundFilter* m_filter = nullptr; // lazily made by the first non-zero SetHighPass, freed by ~Audio
		// Per-frame factors Audio::Update works out once for every sound.
		inline static float s_rateDecay = 1.f;   // exp(-dt / play rate window)
		inline static float s_rateGain = 2.f;    // 1 / play rate window: what one play adds
		inline static float s_cutoffGlide = 1.f; // share of the way (in log-frequency) the cutoff moves this frame
	};
}