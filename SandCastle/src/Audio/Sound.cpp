#include "pch.h"
#include "SandCastle/Audio/Sound.h"
#include "SandCastle/Audio/Audio.h"
#include "SandCastle/Core/Random.h"
#include "SandCastle/Core/Log.h"
#include "SandCastle/Core/Math.h"
#include "SandCastle/Core/Easing.h"
#include "SandCastle/Core/Time.h"
#include <cmath>

namespace SandCastle
{
	// Below this the filter is inaudible on game SFX: it is engaged from here and
	// taken out of the graph once it glides back down to here.
	static constexpr float kCutoffFloor = 20.f;
	// Re-cook the biquad only when the cutoff moved more than this share.
	static constexpr float kCutoffStep = 0.005f;
	// 2nd order: one biquad, the cheapest hpf miniaudio has.
	static constexpr ma_uint32 kHighPassOrder = 2;

	Sound::Sound(unsigned int channel) : m_channel(channel)
	{
	}

	void Sound::AddVariant(String filename)
	{
		if (m_name.empty())
			m_name = filename;
		m_variants.emplace_back(Audio::Path(filename));
		m_timers.emplace_back(100.f);
	}

	SoundHandle Sound::MakeInstance(const String& path, bool play)
	{
		if (m_filter)
			return Audio::MakeHandleOnGroup(path, &m_filter->bus, play);
		return Audio::MakeHandle(path, m_channel, play);
	}

	void Sound::PlayPrivate(bool loop, float fadeIn, float pitch, uint64_t startFrame)
	{
		m_requestRate += s_rateGain;
		//Avoid having same sound stacking upon itslef 
		if (m_playedThisIteration)
			return;

		if (m_variants.size() < 1)
		{
			LOG_WARN("Trying to play a sound with no variant.");
			return;
		}
		int r = 0;
		if (m_variants.size() > 1)
			r = Random::Range(0, (int)m_variants.size() - 1);

		if (m_timers[0] < m_timeBetweenPlay)
			return;

		if (loop)
		{
			m_instances.clear();
		}

		m_fadeOut = -1.f;
		m_timeBetweenPlay = Random::Range(timeBetweenPlay.first, timeBetweenPlay.second);
		m_timers[0] = 0.f;
		m_playRate += s_rateGain;
		m_instances.emplace_back(MakeInstance(m_variants[r], startFrame == 0));

		m_instances.back().SetLoop(loop);
		if (pitch <= 0.0001)
			m_instances.back().SetPitch(Random::Range(1.f - pitchVariation, 1.f + pitchVariation));
		else
			m_instances.back().SetPitch(pitch);

		if (fadeIn > 0)
		{
			m_fadeIn = m_volume / fadeIn;
			m_fadeVolume = 0;
			m_instances.back().SetVolume(0.01f * m_gain);
		}
		else
		{
			m_fadeVolume = m_volume;
			m_instances.back().SetVolume(m_volume * m_gain);
		}

		if (startFrame != 0)
			m_instances.back().PlayAt(startFrame);

		m_playedThisIteration = true;
	}
	void Sound::Play(float fadeIn, float pitch)
	{
		PlayPrivate(false, fadeIn, pitch);
	}

	void Sound::Loop(float fadeIn, float pitch)
	{
		PlayPrivate(true, fadeIn, pitch);
	}

	void Sound::PlayAt(uint64_t engineFrame, bool loop)
	{
		PlayPrivate(loop, 0.f, 1.f, engineFrame);
	}

	uint64_t Sound::GetLengthInFrames()
	{
		if (m_variants.empty())
			return 0;
		SoundHandle probe = Audio::MakeHandle(m_variants[0], false);
		return probe.GetLengthInFrames();
	}

	void Sound::SetLooping(bool loop)
	{
		for (auto& ins : m_instances)
			ins.SetLoop(loop);
	}

	void Sound::Stop(float fadeOut)
	{
		if (m_instances.empty())
			return;

		m_fadeIn = -1.f;
		if (fadeOut > 0)
		{
			m_fadeOut = m_volume / fadeOut;
		}
		else
		{
			for (auto& ins : m_instances)
			{
				ins.Stop();
			}
			m_instances.clear();
		}
	}

	void Sound::Update()
	{
		float delta = Time::UnscaledDelta();
		//Clean instances not playing
		for (auto it = m_instances.begin(); it != m_instances.end();)
		{
			if (!it->IsPlaying())
			{
				m_instances.erase(it++);
			}
			else
			{
				bool fading = false;
				if (m_fadeOut > 0.f)
				{
					fading  = true;
					float min = m_fadeOut * delta;
					m_fadeVolume -= min;
					if (m_fadeVolume > 0)
						it->SetVolume(m_fadeVolume * m_gain);
					else
						it->Stop();
				}
				else if (m_fadeIn > 0.f && m_fadeVolume < m_volume)
				{
					fading = true;
					float plus = m_fadeIn * delta;
					m_fadeVolume += plus;
					if (m_fadeVolume >= m_volume)
					{
						it->SetVolume(m_volume * m_gain);
						m_fadeIn = -1.f;
					}
					else
					{
						it->SetVolume(m_fadeVolume * m_gain);
					}

				}
				if (!fading && (m_volumeChanged || m_gainChanged))
				{
					it->SetVolume(m_volume * m_gain);
				}

				it++;
			}
		}
		for (int i = 0; i < m_timers.size(); i++)
		{
			m_timers[i] += Time::UnscaledDelta();
		}
		m_playedThisIteration = false;
		m_volumeChanged = false;
		m_gainChanged = false;
		m_playRate *= s_rateDecay;
		m_requestRate *= s_rateDecay;
		UpdateFilter();
	}

	float Sound::GetMaxRate() const
	{
		const float mean = 0.5f * (timeBetweenPlay.first + timeBetweenPlay.second);
		return mean > 0.f ? 1.f / mean : 0.f;
	}

	void Sound::SetGain(float gain)
	{
		gain = gain > 0.f ? gain : 0.f;
		if (std::fabs(gain - m_gain) < 1e-4f)
			return;
		m_gain = gain;
		m_gainChanged = true;
	}

	void Sound::SetHighPass(float cutoffHz)
	{
		m_cutoffTarget = cutoffHz > 0.f ? cutoffHz : 0.f;
	}

	void Sound::UpdateFilter()
	{
		if (m_cutoffTarget <= 0.f && m_cutoff <= 0.f)
			return;
		if (!m_filter)
		{
			m_filter = Audio::MakeSoundFilter(m_channel);
			if (!m_filter)
			{
				m_cutoffTarget = m_cutoff = 0.f;
				return;
			}
		}
		const float nyquistSafe = 0.45f * (float)Audio::GetSampleRate();
		if (!m_filter->engaged)
		{
			m_cutoff = m_cutoffApplied = kCutoffFloor;
			ma_hpf_config cfg = ma_hpf_config_init(ma_format_f32, ma_node_get_output_channels(&m_filter->hpf, 0),
				Audio::GetSampleRate(), kCutoffFloor, kHighPassOrder);
			ma_hpf_node_reinit(&cfg, &m_filter->hpf);
			Audio::EngageSoundFilter(m_filter, m_channel, true);
		}
		const float to = std::fmin(std::fmax(m_cutoffTarget, kCutoffFloor), nyquistSafe);
		m_cutoff = m_cutoff * std::pow(to / m_cutoff, s_cutoffGlide);
		if (m_cutoffTarget <= 0.f && m_cutoff <= kCutoffFloor * 1.02f)
		{
			Audio::EngageSoundFilter(m_filter, m_channel, false);
			m_cutoff = m_cutoffApplied = 0.f;
			return;
		}
		if (std::fabs(m_cutoff / m_cutoffApplied - 1.f) <= kCutoffStep)
			return;
		// Re-cooks the biquad's coefficients in place, its state kept. The audio thread
		// may read them mid-write for one block; the glide keeps two consecutive sets
		// within a few percent of each other, so a mixed set stays stable and silent.
		ma_hpf_config cfg = ma_hpf_config_init(ma_format_f32, ma_node_get_output_channels(&m_filter->hpf, 0),
			Audio::GetSampleRate(), m_cutoff, kHighPassOrder);
		ma_hpf_node_reinit(&cfg, &m_filter->hpf);
		m_cutoffApplied = m_cutoff;
	}

	void Sound::ReleaseFilter()
	{
		for (auto& ins : m_instances)
			ins.Stop();
		m_instances.clear();
		if (!m_filter)
			return;
		// The bus first: uninit detaches a node's outputs, so this unhooks it from the hpf.
		ma_sound_group_uninit(&m_filter->bus);
		ma_hpf_node_uninit(&m_filter->hpf, NULL);
		delete m_filter;
		m_filter = nullptr;
	}

	void Sound::SetPitch(float pitch)
	{
		for (auto& in : m_instances)
		{
			in.SetPitch(pitch);
		}
	}

	void Sound::SetVolume(float volume)
	{
		m_volume = volume;
		m_volumeChanged = true;
	}

	bool Sound::IsPlaying()
	{
		return !m_instances.empty();
	}
}