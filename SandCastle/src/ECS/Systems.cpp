#include "pch.h"

#include "imgui/imgui_impl_sdl3.h"
#include "SandCastle/ECS/Systems.h"
#include "SandCastle/Render/Window.h"
#include "SandCastle/Internal/ImGuiLoader.h"
#include "SandCastle/Engine.h"
#include "SandCastle/Render/Renderer2D.h"
#include "SandCastle/Render/LoadingScreen.h"
#include "SandCastle/Render/Camera.h"
#include "SandCastle/Input/Mouse.h"
#include "SandCastle/Core/Profiling.h"
#include "SandCastle/ECS/StateMachine.h"
#include "SandCastle/UI/Ui.h"
#include "SandCastle/Input/Inputs.h"
#include "SandCastle/Audio/Audio.h"
#include "SandCastle/Tools/TextureHotReload.h"
#include <typeinfo>

namespace SandCastle
{
	Systems::Systems() :
		m_pushCount(0),
		m_maxFixedUpdate(3)
	{

	}

	void Systems::Init()
	{
		Camera::main = &m_defaultCamera;
		Window::GetResizeSignal()->Listen(&Camera::SetAspectRatio, &m_defaultCamera);
		m_defaultCamera.SetAspectRatio(Window::GetAspectRatio());
	}

	Systems::~Systems()
	{
		std::set<SystemIdPriority, CompareSystemId> toDelete;

		for (auto& system : m_eventSystems)
		{
			toDelete.insert(system);
		}
		for (auto& system : m_fixedUpdateSystems)
		{
			toDelete.insert(system);
		}
		for (auto& system : m_updateSystems)
		{
			toDelete.insert(system);
		}
		for (auto& system : m_imGuiSystems)
		{
			toDelete.insert(system);
		}
		for (auto& system : m_pendingSystemIn)
		{
			toDelete.insert(system);
		}
		for (auto& system : m_lateUpdateSystems)
		{
			toDelete.insert(system);
		}

		//Call delete only once per system

		for (auto& system : toDelete)
		{
			delete system.system;
		}


	}

	void Systems::Update()
	{
		START_PROFILING("cpu_main");
		START_PROFILING("frame_time");
		//If less than one microseconds elapse between two call
		//the m_updateClock.Restart increment doesn't accurately describe time passing by.
		Time::delta = (float)m_updateClock.Restart();
		float deltaScaled = (float)Time::delta * Time::timeScale;

		IntegratePending();
		RemovePending();
		//First frame: the systems pushed during init have just started and built their
		//UI, so the startup loading bar closes here, before the frame reads any input.
		LoadingScreen::End();

		SDL_Event event;
		while (SDL_PollEvent(&event) != 0)
		{
			if (LoadingScreen::HoldsBack(event))
				continue;
			WindowEvents(event);
#ifndef SANDCASTLE_DISTRIB
			TextureHotReload::OnEvent(event);
#endif
#ifdef SC_IMGUI
			// ImGui's want-capture flags are read by each InputMap (see InputMap::SetPassThroughImGui).
			ImGuiLoader::Events(event);
#endif

			if (Ui::Instance()->OnEvent(event))
				break;

			if (Inputs::Instance()->OnEvent(event))
				break;

			for (auto& eventSystem : m_eventSystems)
			{
				if (eventSystem.system->OnEvent(event))
				{
					break;
				}
			}
		}

#ifndef SANDCASTLE_DISTRIB
		// fixedMs accumulates across every substep below, so reset it once per frame.
		if (m_profilingEnabled)
		{
			for (auto& kvp : m_profiles)
				kvp.second.fixedMs = 0.f;
			StateTiming::ResetFrame();
		}
#endif

		m_fixedUpdateAccumulator += m_fixedUpdateClock.Restart();
		int i = 0;
		while (m_fixedUpdateAccumulator >= Time::fixedDelta)
		{
			m_fixedUpdateAccumulator -= Time::fixedDelta;
			for (auto& system : m_fixedUpdateSystems)
			{
#ifndef SANDCASTLE_DISTRIB
				if (m_profilingEnabled)
				{
					Clock c;
					system.system->FixedUpdate();
					ProfileFor(system).fixedMs += (float)c.GetElapsed() * 1000.f;
					continue;
				}
#endif
				system.system->FixedUpdate();
			}
			if (++i > m_maxFixedUpdate)
			{
				m_fixedUpdateAccumulator = 0;
				break; //Simulation no longer accurate
			}
		}
		for (auto& system : m_updateSystems)
		{
#ifndef SANDCASTLE_DISTRIB
			if (m_profilingEnabled)
			{
				Clock c;
				system.system->Update();
				ProfileFor(system).updateMs = (float)c.GetElapsed() * 1000.f;
				continue;
			}
#endif
			system.system->Update();
		}
		Ui::Instance()->Update();
		Audio::Instance()->Update();
		for (auto& system : m_lateUpdateSystems)
		{
#ifndef SANDCASTLE_DISTRIB
			if (m_profilingEnabled)
			{
				Clock c;
				system.system->LateUpdate();
				ProfileFor(system).lateMs = (float)c.GetElapsed() * 1000.f;
				continue;
			}
#endif
			system.system->LateUpdate();
		}

		//End CPU Time
		STOP_PROFILING("cpu_main");
		Renderer2D::Instance()->Process();
		STOP_PROFILING("frame_time");
#ifdef SC_PROFILING
		{
			//The thread-safe copies (Profiling::GetFrameClocks), and the render thread's clock into the map:
			//only this thread writes the map.
			auto& clocks = Profiling::clocks;
			Profiling::RecordMainFrame((float)clocks["frame_time"].lastCycle * 1000.f,
				(float)clocks["cpu_main"].lastCycle * 1000.f);
			clocks["cpu_render"].lastCycle = Time(Profiling::GetFrameClocks().cpuRenderMs / 1000.f);
		}
#endif
	}

	void Systems::WindowEvents(SDL_Event& event)
	{
		if (event.type == SDL_EVENT_QUIT)
		{
			Engine::Stop();
			return;
		}
		switch (event.type)
		{
		case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
			Window::Instance()->OnSDLPixelSizeChanged(event);
			break;
		case SDL_EVENT_WINDOW_RESIZED:
			Window::Instance()->OnSDLWindowResized(event);
			break;
		case SDL_EVENT_WINDOW_MOVED:
			Window::Instance()->OnSDLWindowMoved(event);
			break;
		case SDL_EVENT_WINDOW_FOCUS_GAINED:
			Window::Instance()->FocusSignal.Send(true);
			break;
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			Window::Instance()->FocusSignal.Send(false);
			break;
		case SDL_EVENT_WINDOW_MINIMIZED:
			Window::Instance()->MinimizedSignal.Send(true);
			break;
		case SDL_EVENT_WINDOW_RESTORED:
			Window::Instance()->MinimizedSignal.Send(false);
			break;
		default:
			break;
		}
	}

	void Systems::IntegratePending()
	{
		if (m_pendingSystemIn.empty())
			return;
		std::multiset<SystemIdPriority, CompareSystemPriority> mustCallOnStart;

		for (auto& system : m_pendingSystemIn)
		{
			if (!HasSystem(system.typeId))
			{
				int usedMethodBitmask = system.system->GetUsedMethod();
				if (usedMethodBitmask & System::Method::Updt)
				{
					m_updateSystems.push_back(system);
					std::sort(m_updateSystems.begin(), m_updateSystems.end(), CompareSystemPriority());
				}
				if (usedMethodBitmask & System::Method::Event)
				{
					m_eventSystems.push_back(system);
					std::sort(m_eventSystems.begin(), m_eventSystems.end(), CompareSystemPriority());
				}
				if (usedMethodBitmask & System::Method::FixedUpdt)
				{
					m_fixedUpdateSystems.push_back(system);
					std::sort(m_fixedUpdateSystems.begin(), m_fixedUpdateSystems.end(), CompareSystemPriority());
				}
				if (usedMethodBitmask & System::Method::ImGui)
				{
					m_imGuiSystems.push_back(system);
					std::sort(m_imGuiSystems.begin(), m_imGuiSystems.end(), CompareSystemPriority());
				}
				if (usedMethodBitmask & System::Method::LateUpdt)
				{
					m_lateUpdateSystems.push_back(system);
					std::sort(m_lateUpdateSystems.begin(), m_lateUpdateSystems.end(), CompareSystemPriority());
				}
				m_allSystems.insert(std::make_pair(system.typeId, system.system));
				mustCallOnStart.insert(system);
			}
			else
			{
				delete system.system;
				LOG_WARN("Trying to push system that already exists."); //To do: add debug name to systems
			}
		}

		//Call Start with right priority order
		for (auto& system : mustCallOnStart)
		{
			system.system->Start();
		}
		for (auto& system : mustCallOnStart)
		{
			system.system->PostStart();
		}

		m_pendingSystemIn.clear();
	}

	void Systems::RemovePending(std::vector<SystemIdPriority>& systems, int32_t system, std::set<SystemIdPriority, CompareSystemId>& toDelete)
	{
		int64_t index = Container::FindIndex(systems, system);
		if (index != -1)
		{
			toDelete.insert(systems[index]);
			Container::RemoveAt(systems, index);
			std::sort(systems.begin(), systems.end(), CompareSystemPriority());
		}
	}

	void Systems::RemovePending()
	{
		if (m_pendingSystemOut.empty())
			return;
		std::set<SystemIdPriority, CompareSystemId> toDelete;

		for (auto typeId : m_pendingSystemOut)
		{
			if (HasSystem(typeId))
			{
				RemovePending(m_updateSystems, typeId, toDelete);
				RemovePending(m_fixedUpdateSystems, typeId, toDelete);
				RemovePending(m_eventSystems, typeId, toDelete);
				RemovePending(m_imGuiSystems, typeId, toDelete);
				RemovePending(m_lateUpdateSystems, typeId, toDelete);
				//A system with no hooks is in none of the lists: delete it too (toDelete is keyed by type).
				System* system = m_allSystems[typeId];
				toDelete.insert(SystemIdPriority(system, typeId, system->GetPriority()));
				m_allSystems.erase(typeId);
			}
			else
			{
				LOG_WARN("Trying to remove system that doesn't exists"); //To do: add debug name to systems
			}
		}

		//To do: test to make sure it works properly
		//Call OnRemove only once and in the right order then delete.
		std::set<SystemIdPriority, CompareSystemPriority> toDeleteSorted;
		for (auto& system : toDelete)
		{
			toDeleteSorted.insert(system);
		}
		for (auto& system : toDeleteSorted)
		{
			system.system->OnRemove();
			delete system.system;
		}

		m_pendingSystemOut.clear();
	}

	bool Systems::HasSystem(int32_t typeId)
	{
		//m_allSystems holds every integrated system, those with no hooks (GetUsedMethod() == 0) too.
		return m_allSystems.find(typeId) != m_allSystems.end();
	}

	System* Systems::Find(int32_t typeId)
	{
		auto it = m_allSystems.find(typeId);
		if (it != m_allSystems.end())
			return it->second;
		//Pushed but not integrated yet: the first pending one is the one IntegratePending keeps.
		for (auto& pending : m_pendingSystemIn)
		{
			if (pending.typeId == typeId)
				return pending.system;
		}
		LOG_ERROR("Systems::Get: no system of this type was pushed (or it was removed).");
		return nullptr;
	}

	void Systems::ImGuiUpdates()
	{
		std::lock_guard lock(ImGuiLoader::mutex);
		for (auto& system : m_imGuiSystems)
		{
			system.system->OnImGui();
		}
	}

	void Systems::SetFixedUpdateTime(float seconds)
	{
		Time::fixedDelta = seconds;
	}

	float Systems::GetFixedUpdateAlpha()
	{
		float alpha = (float)Instance()->m_fixedUpdateAccumulator / (float)Time::fixedDelta;
		return alpha < 0.f ? 0.f : (alpha > 1.f ? 1.f : alpha);
	}

	Systems::SystemProfile& Systems::ProfileFor(const SystemIdPriority& system)
	{
		SystemProfile& p = m_profiles[system.typeId];
		if (p.name.empty())
		{
			// typeid gives e.g. "class HordeSys" on MSVC; keep only the type name.
			std::string raw = typeid(*system.system).name();
			size_t space = raw.find_last_of(' ');
			p.name = (space != std::string::npos) ? raw.substr(space + 1) : raw;
		}
		p.priority = system.priority;
		return p;
	}

	void Systems::SetProfilingEnabled(bool enabled)
	{
		Instance()->m_profilingEnabled = enabled;
#ifndef SANDCASTLE_DISTRIB
		StateTiming::on = enabled;
		if (!enabled)
			StateTiming::ResetFrame();
#endif
	}

	bool Systems::IsProfilingEnabled()
	{
		return Instance()->m_profilingEnabled;
	}

	std::vector<Systems::SystemProfile> Systems::GetProfiles()
	{
		auto ins = Instance();
		std::vector<SystemProfile> out;
		out.reserve(ins->m_profiles.size());
		for (auto& kvp : ins->m_profiles)
			out.push_back(kvp.second);
		// Higher priority runs first inside each phase; mirror that ordering here.
		std::sort(out.begin(), out.end(),
			[](const SystemProfile& a, const SystemProfile& b) { return a.priority > b.priority; });
		return out;
	}

	std::vector<Systems::SystemProfile> Systems::GetStateProfiles()
	{
		auto ins = Instance();
		std::vector<SystemProfile> out;
		if (!ins->m_profilingEnabled)
			return out;
		out.reserve(StateTiming::Owners().size());
		for (const StateOwnerTiming* row : StateTiming::Owners())
		{
			SystemProfile p;
			p.name = row->name;
			auto it = ins->m_allSystems.find(row->typeId);
			p.priority = it != ins->m_allSystems.end() ? it->second->GetPriority() : 0;
			p.updateMs = row->updateMs;
			p.fixedMs = row->fixedMs;
			p.lateMs = row->lateMs;
			out.push_back(std::move(p));
		}
		std::stable_sort(out.begin(), out.end(),
			[](const SystemProfile& a, const SystemProfile& b) { return a.priority > b.priority; });
		return out;
	}

}
