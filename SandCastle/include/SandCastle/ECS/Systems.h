#pragma once

#include <set>

#include "SandCastle/ECS/System.h"
#include "SandCastle/Internal/Singleton.h"
#include "SandCastle/Core/Container.h"
#include "SandCastle/Core/TypeId.h"
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Core/Signal.h"
#include "SandCastle/Render/Camera.h"

namespace SandCastle
{
	class World;
	class Camera;

	struct SystemIdPriority
	{
		System* system;
		int32_t typeId;
		int priority;

		bool operator==(const SystemIdPriority& other)
		{
			return typeId == other.typeId;
		}
		bool operator==(const int32_t other)
		{
			return typeId == other;
		}
	};

	struct CompareSystemPriority
	{
		bool operator()(const SystemIdPriority& l, const SystemIdPriority& r) const
		{
			return l.priority > r.priority;
		}
	};

	struct CompareSystemId
	{
		bool operator()(const SystemIdPriority& l, const SystemIdPriority& r) const
		{
			return l.typeId < r.typeId;
		}
	};

	/// @brief Game-loop scheduler holding every active System.
	/// Call Push<T>() to add a system, Get<T>() to retrieve it, Remove<T>() to
	/// remove it. The engine drives Start/Update/FixedUpdate/LateUpdate/OnEvent/
	/// OnImGui at the right times based on each system's GetUsedMethod() bitmask.
	class Systems : public Singleton<Systems>
	{

		friend sptr<Systems> Singleton<Systems>::Instance();
		friend void Singleton<Systems>::Kill();

	public:

		~Systems();

		/// @brief Add a system to the game logic.
		/// If the system priority is 0 (default), the system's push order will
		/// be their order in the queue for calling Update/OnFixedUpdate/OnLateUpdate/OnEvent
		/// with their priority set to 1+(Nb of System pushed with a priority of 0)
		/// @tparam SystemType 
		/// @tparam ...Args 
		/// @param ...args 
		template <typename SystemType, typename... Args>
		static SystemType* Push(Args&&... args)
		{
			SystemType* system = new SystemType(std::forward<Args>(args)...);
			if (system->GetPriority() == 0)
			{
				//Priority based on push order
				system->SetPriority(-(++Systems::Instance()->m_pushCount));
			}
			Systems::Instance()->m_pendingSystemIn.push_back(SystemIdPriority(system, TypeId::GetId<SystemType>(), system->GetPriority()));
			return system;
		}
		/// @brief Default-construct a System and queue it for insertion. The actual insertion happens at the next safe point in the loop.
		template <typename SystemType>
		static SystemType* Push()
		{
			SystemType* system = new SystemType;
			if (system->GetPriority() == 0)
			{
				//Priority based on push order
				system->SetPriority(-(++Systems::Instance()->m_pushCount));
			}
			Systems::Instance()->m_pendingSystemIn.push_back(SystemIdPriority(system, TypeId::GetId<SystemType>(), system->GetPriority()));
			return system;
		}
		/// @brief Retrieve a pushed system by type. Finds one still pending too (pushed but not yet
		/// integrated, before the next frame; its Start hasn't run yet). Logs an error and returns
		/// nullptr if no system of this type was pushed (or it has been removed).
		template <typename SystemType>
		static SystemType* Get()
		{
			return static_cast<SystemType*>(Instance()->Find(TypeId::GetId<SystemType>()));
		}
		/// @brief Queue a system for removal at the next safe point in the loop.
		template <typename SystemType>
		static void Remove()
		{
			Systems::Instance()->m_pendingSystemOut.push_back(TypeId::GetId<SystemType>());
		}
		/// @brief True if the scheduler currently holds a system of this type (any system, one with no
		/// hooks too). A system still pending (pushed this frame) isn't held yet: false.
		template <typename SystemType>
		static bool HasSystem()
		{
			return Systems::Instance()->HasSystem(TypeId::GetId<SystemType>());
		}

		/// @brief For internal use only.
		void ImGuiUpdates();

		/// @brief Set the interval between two FixedUpdate call
		/// @param seconds Interval in seconds
		static void SetFixedUpdateTime(float seconds);

		/// @brief Fraction [0, 1) of the fixed timestep accumulated toward the
		/// next FixedUpdate at the time of the current Update. Use it to
		/// interpolate visuals between the last two fixed steps.
		static float GetFixedUpdateAlpha();

		/// @brief Per-system timing for one frame, in milliseconds.
		/// fixedMs is the total spent across every FixedUpdate substep of the frame.
		struct SystemProfile
		{
			std::string name;
			int priority = 0;
			float updateMs = 0.f;
			float fixedMs = 0.f;
			float lateMs = 0.f;
		};

		/// @brief Turn per-system update/fixedupdate/lateupdate timing on or off.
		/// Off by default; only adds a high-resolution Clock per system per phase while on.
		static void SetProfilingEnabled(bool enabled);
		/// @brief True while per-system timing is being recorded.
		static bool IsProfilingEnabled();
		/// @brief Snapshot of the last frame's per-system phase timings, ordered by run priority.
		/// The "States" row holds every state-bound callback (StateMachine PushUpdate, PushFixedUpdate,
		/// PushLateUpdate): GetStateProfiles splits it by owner.
		static std::vector<SystemProfile> GetProfiles();
		/// @brief The last frame's state-bound callbacks timed per owner (the class whose method was pushed:
		/// BurnSys, AirSys...), with update, fixed (summed over the substeps) and late times; ordered by the
		/// owner's run priority when it is a pushed system (else priority 0). Their times are inside the
		/// "States" row of GetProfiles (and of a machine a system drives itself, inside that system's row):
		/// to list them instead of "States", drop it and add these. Only while profiling is on; Distrib: empty.
		static std::vector<SystemProfile> GetStateProfiles();
	private:

		friend Engine;
		Systems();
		void Init();

		void Update();
		void WindowEvents(SDL_Event& event);
		void IntegratePending();
		void RemovePending();
		void RemovePending(std::vector<SystemIdPriority>& systems, int32_t system, std::set<SystemIdPriority, CompareSystemId>& toDelete);
		bool HasSystem(int32_t typeId);
		System* Find(int32_t typeId);
		SystemProfile& ProfileFor(const SystemIdPriority& system);

		bool m_profilingEnabled = false;
		std::unordered_map<int32_t, SystemProfile> m_profiles;

		Clock m_updateClock;
		Clock m_fixedUpdateClock;
		Time m_fixedUpdateAccumulator;
		int m_maxFixedUpdate;

		std::unordered_map<int32_t, System*> m_allSystems;

		std::vector<SystemIdPriority> m_eventSystems;
		std::vector<SystemIdPriority> m_fixedUpdateSystems;
		std::vector<SystemIdPriority> m_updateSystems;
		std::vector<SystemIdPriority> m_imGuiSystems;
		std::vector<SystemIdPriority> m_lateUpdateSystems;

		Camera m_defaultCamera;

		std::vector<SystemIdPriority> m_pendingSystemIn;
		std::vector<int32_t> m_pendingSystemOut;

		int m_pushCount;
	};
}