#include "pch.h"
#include "SandCastle/ECS/States.h"

#include <deque>

namespace SandCastle
{
    std::map<int32_t, sptr<StateMachineOpaque>> States::_map;

    void States::Update()
    {
        for (auto& kv : _map)
            kv.second->Update();
    }

    void States::LateUpdate()
    {
        for (auto& kv : _map)
            kv.second->LateUpdate();
    }

    void States::FixedUpdate()
    {
        for (auto& kv : _map)
            kv.second->FixedUpdate();
    }

    namespace StateTiming
    {
        bool on = false;

        namespace
        {
            std::deque<StateOwnerTiming> g_rows;     // stable addresses
            std::vector<StateOwnerTiming*> g_owners; // g_rows, in order
        }

        StateOwnerTiming* OwnerFor(const std::type_info& type, int32_t typeId)
        {
#ifdef SANDCASTLE_DISTRIB
            (void)type;
            (void)typeId;
            return nullptr;
#else
            for (StateOwnerTiming* row : g_owners)
                if (row->typeId == typeId)
                    return row;
            // typeid gives e.g. "class BurnSys" on MSVC; keep only the type name (as Systems' profiles do).
            std::string raw = type.name();
            const size_t space = raw.find_last_of(' ');
            StateOwnerTiming& row = g_rows.emplace_back();
            row.name = space != std::string::npos ? raw.substr(space + 1) : raw;
            row.typeId = typeId;
            g_owners.push_back(&row);
            return &row;
#endif
        }

        void Add(StateOwnerTiming* owner, Phase phase, float ms)
        {
            switch (phase)
            {
            case Phase::Update: owner->updateMs += ms; break;
            case Phase::Fixed: owner->fixedMs += ms; break;
            case Phase::Late: owner->lateMs += ms; break;
            }
        }

        void ResetFrame()
        {
            for (StateOwnerTiming* row : g_owners)
                row->updateMs = row->fixedMs = row->lateMs = 0.f;
        }

        const std::vector<StateOwnerTiming*>& Owners()
        {
            return g_owners;
        }
    }
}
