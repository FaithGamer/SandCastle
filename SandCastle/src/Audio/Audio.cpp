#include "pch.h"
#ifndef SandCastle_NO_AUDIO
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio/miniaudio.h"
#endif

#include "SandCastle/Audio/Audio.h"
#include "SandCastle/Core/Log.h"
#include "SandCastle/Audio/Sound.h"
#include "SandCastle/Render/Window.h"
#include "SandCastle/Core/Time.h"
#include <cmath>

namespace SandCastle
{
	Audio::Audio()
	{
	}

	void Audio::Init()
	{
		//Initialize audio engine
		m_engine = new ma_engine;
		ma_result result = ma_engine_init(NULL, m_engine);
		if (result != MA_SUCCESS)
		{
			LOG_ERROR("Can't initialize audio engine.");
		}

		Window::GetMinimizedSignal()->Listen(&Audio::OnMinimized, this);
		Window::GetFocusSignal()->Listen(&Audio::OnFocus, this);
	}
	void Audio::PostAssetInit()
	{
	}

	void Audio::LoadSound(const String& path)
	{
		m_soundCount++;
		m_maSounds.emplace_back(new ma_sound);
		auto result = ma_sound_init_from_file(m_engine, path.c_str(), MA_SOUND_FLAG_DECODE, NULL, NULL, m_maSounds.back());
		if (result != MA_SUCCESS)
		{
			LOG_ERROR("Cannot init sound from file:\nMA result: {0}\nfile: {1}", (int)result, path);
		}
		size_t i = path.find_last_of("/") + 1;
		String filename = path.substr(i, path.size() - i);
		auto ins_it = m_filenameToPath.insert(std::make_pair(filename, path));
	}

	void Audio::AddChannel(const String& channel, const String& parent)
	{
		auto i = Instance();
		i->m_channels.emplace_back(new ma_sound_group);
		i->m_channelNames.emplace_back(channel);
		i->m_muteWhenMinimized.emplace_back(true);
		i->m_preMinimizeVolumes.emplace_back(0.f);
		ma_sound_group* parentPtr = NULL;
		if (parent != "")
		{
			auto parentIt = i->GetChannel(parent);
			parentPtr = i->m_channels[parentIt];
		}
		auto r = ma_sound_group_init(i->m_engine, 0, parentPtr, i->m_channels.back());
		if (r != MA_SUCCESS)
		{
			LOG_ERROR("Can't initialize audio channel, {0}", channel);
		}
	}

	unsigned int Audio::GetChannel(const String& channel)
	{
		auto ins = Instance();
		for (int i = 0; i < ins->m_channelNames.size(); i++)
		{
			if (ins->m_channelNames[i] == channel)
				return i;
		}
		ASSERT_LOG_ERROR(false, "Audio channel {0}, doesn't exists", channel);
		return 0;
	}

	Sound* Audio::MakeSound(const String& filename, const String& channel)
	{
		auto i = Instance();
		auto& sound = i->m_sounds.emplace_back(Sound(GetChannel(channel)));
		sound.AddVariant(filename);
		sound.m_id = i->m_sounds.size()-1;
		i->m_allSounds.push_back(&sound);
		return &sound;
	}

	HighrateSound* Audio::MakeHighrateSound(const String& filename, const String& channel)
	{
		auto i = Instance();
		auto& sound = i->m_hrSounds.emplace_back(HighrateSound(GetChannel(channel)));
		sound.AddVariant(filename);
		sound.m_id = i->m_hrSounds.size() - 1;
		i->m_allSounds.push_back(&sound);
		return &sound;
	}

	size_t Audio::GetSoundCount()
	{
		return Instance()->m_allSounds.size();
	}

	Sound* Audio::GetSound(size_t i)
	{
		auto ins = Instance();
		return i < ins->m_allSounds.size() ? ins->m_allSounds[i] : nullptr;
	}

	void Audio::SetPlayRateWindow(float seconds)
	{
		Instance()->m_rateWindow = seconds > 0.01f ? seconds : 0.01f;
	}

	float Audio::GetPlayRateWindow()
	{
		return Instance()->m_rateWindow;
	}

	SoundHandle Audio::MakeHandleOnGroup(const String& soundPath, ma_sound_group* group, bool play)
	{
		auto i = Instance();
		ma_sound* masound = new ma_sound;
		ma_sound_init_from_file(i->m_engine, soundPath.c_str(), MA_SOUND_FLAG_DECODE, group, NULL, masound);
		if (play)
			ma_sound_start(masound);
		return SoundHandle(masound);
	}

	SoundFilter* Audio::MakeSoundFilter(unsigned int channel)
	{
		auto i = Instance();
		if (channel >= i->m_channels.size())
			return nullptr;
		SoundFilter* filter = new SoundFilter;
		if (ma_sound_group_init(i->m_engine, MA_SOUND_FLAG_NO_PITCH | MA_SOUND_FLAG_NO_SPATIALIZATION,
			i->m_channels[channel], &filter->bus) != MA_SUCCESS)
		{
			LOG_ERROR("Can't initialize a sound's filter bus.");
			delete filter;
			return nullptr;
		}
		ma_hpf_node_config cfg = ma_hpf_node_config_init(ma_engine_get_channels(i->m_engine),
			ma_engine_get_sample_rate(i->m_engine), 20.0, 2);
		if (ma_hpf_node_init(ma_engine_get_node_graph(i->m_engine), &cfg, NULL, &filter->hpf) != MA_SUCCESS)
		{
			LOG_ERROR("Can't initialize a sound's high-pass node.");
			ma_sound_group_uninit(&filter->bus);
			delete filter;
			return nullptr;
		}
		// Born attached to the endpoint: kept out of the graph until engaged.
		ma_node_detach_output_bus(&filter->hpf, 0);
		return filter;
	}

	void Audio::EngageSoundFilter(SoundFilter* filter, unsigned int channel, bool engage)
	{
		auto i = Instance();
		if (!filter || filter->engaged == engage || channel >= i->m_channels.size())
			return;
		ma_sound_group* out = i->m_channels[channel];
		if (engage)
		{
			ma_node_attach_output_bus(&filter->hpf, 0, out, 0);
			ma_node_attach_output_bus(&filter->bus, 0, &filter->hpf, 0);
		}
		else
		{
			ma_node_attach_output_bus(&filter->bus, 0, out, 0);
			ma_node_detach_output_bus(&filter->hpf, 0);
		}
		filter->engaged = engage;
	}

	String Audio::Path(const String& filename)
	{
		auto i = Instance();
		auto f_it = i->m_filenameToPath.find(filename);
		if (f_it == i->m_filenameToPath.end())
		{
			LOG_ERROR("Sound file {0} doesn't exists", filename);
			return "";
		}
		return f_it->second;
	}

	uint64_t Audio::GetTime()
	{
		return ma_engine_get_time_in_pcm_frames(Instance()->m_engine);
	}

	uint32_t Audio::GetSampleRate()
	{
		return ma_engine_get_sample_rate(Instance()->m_engine);
	}

	void Audio::SetChannelVolume(const String& channel, float volume)
	{
		auto i = Instance();
		auto ch = i->GetChannel(channel);
		ma_sound_group_set_volume(i->m_channels[ch], volume);
	}

	SoundHandle Audio::MakeHandle(const String& soundPath, bool play)
	{
		auto i = Instance();
		ma_sound* masound = new ma_sound;
		ma_sound_init_from_file(i->m_engine, soundPath.c_str(), MA_SOUND_FLAG_DECODE, NULL, NULL, masound);

		if (play)
			ma_sound_start(masound);
		return SoundHandle(masound);
	}

	SoundHandle Audio::MakeHandle(const String& soundPath, unsigned int channel, bool play)
	{
		auto i = Instance();
		if (channel >= i->m_channels.size())
		{
			LOG_WARN("Trying to create sound handle on unexisting channel: {0}", channel);
			return SoundHandle();
		}

		ma_sound* masound = new ma_sound;
		ma_sound_init_from_file(i->m_engine, soundPath.c_str(), MA_SOUND_FLAG_DECODE, i->m_channels[channel], NULL, masound);

		if (play)
			ma_sound_start(masound);
		return SoundHandle(masound);
	}

	Audio::~Audio()
	{
		for (Sound* sound : m_allSounds)
			sound->ReleaseFilter();
		for (auto& sound : m_maSounds)
		{
			ma_sound_uninit(sound);
			delete sound;
		}
		for (auto& channel : m_channels)
		{
			ma_sound_group_uninit(channel);
			delete channel;
		}
	}

	void Audio::Update()
	{
		SpikeProtectionUpdate();
		const float delta = Time::UnscaledDelta();
		Sound::s_rateDecay = std::exp(-delta / m_rateWindow);
		Sound::s_rateGain = 1.f / m_rateWindow;
		// The high-pass cutoff glides over ~30 ms (its time constant), in log-frequency.
		Sound::s_cutoffGlide = 1.f - std::exp(-delta / 0.03f);
		for (int i = 0; i < m_sounds.size(); i++)
		{
			m_sounds[i].Update();
		}
		for (int i = 0; i < m_hrSounds.size(); i++)
		{
			m_hrSounds[i].Update();
		}
	}
	void Audio::SpikeProtectionUpdate()
	{
		/*float delta = Time::Delta();
		if (m_spikeMuter > 0.f && delta < 0.3)
		{
			auto settings = Systems::Get<SettingsSystem>();
			float t = 1.f - m_spikeMuter / m_spikeMuterTimeMax;
			t = Math::Clamp01(t);
			float volume = Math::Lerp(0, settings->settings.masterVolume, Easing::QuadIn(t));
			Audio::SetChannelVolume(Audio::GetChannel("Master"), volume);
			m_spikeMuter -= delta;

			if (m_spikeMuter <= 0.f)
			{
				m_spikeMuterTimeMax = 0.f;
			}
		}

		if (delta >= 0.3)
		{
			m_spikeMuter += delta;
			m_spikeMuterTimeMax = m_spikeMuter;
			m_spikeLastVolum
			Audio::SetChannelVolume(Audio::GetChannel("Master"), 0.f);
		}*/

	}

	void Audio::SetMuteWhenMinmized(const String& channel, bool mute)
	{
		auto i = Instance();
		auto ch = i->GetChannel(channel);
		i->m_muteWhenMinimized[ch] = mute;
	}

	void Audio::OnMinimized(bool minimized)
	{
		// SDL sends "restored" on un-maximize too, with no minimize before it:
		// only give back volumes this saved, never the unset defaults (0).
		if (minimized == m_minimizeMuted)
			return;
		m_minimizeMuted = minimized;
		for (size_t ch = 0; ch < m_channels.size(); ch++)
		{
			if (!m_muteWhenMinimized[ch])
				continue;
			if (minimized)
			{
				m_preMinimizeVolumes[ch] = ma_sound_group_get_volume(m_channels[ch]);
				ma_sound_group_set_volume(m_channels[ch], 0.f);
			}
			else
			{
				ma_sound_group_set_volume(m_channels[ch], m_preMinimizeVolumes[ch]);
			}
		}
	}

	void Audio::OnFocus(bool focus)
	{

	}
}
