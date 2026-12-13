#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "SandCastle/Core/std_macros.h"
#include "SandCastle/Core/TypeId.h"

namespace SandCastle
{
    /// @brief The state-bound callbacks' times of one owner (the class whose method was pushed: BurnSys,
    /// AirSys...), this frame, in milliseconds. Read them with Systems::GetStateProfiles.
    struct StateOwnerTiming
    {
        std::string name;
        int32_t typeId = 0;
        float updateMs = 0.f;
        float fixedMs = 0.f;
        float lateMs = 0.f;
    };

    /// @brief Engine-internal: the timing of state-bound callbacks, by owner (dev builds; Systems'
    /// profiling switch turns it on). The template below calls it; games use Systems::GetStateProfiles.
    namespace StateTiming
    {
        enum class Phase : uint8_t { Update, Fixed, Late };
        /// @brief True while Systems' profiling is on (always false in Distrib). Main thread.
        extern bool on;
        /// @brief The owner's row, made on first use (nullptr in Distrib). Stable for the program's life.
        StateOwnerTiming* OwnerFor(const std::type_info& type, int32_t typeId);
        /// @brief Add one callback's time to its owner's row.
        void Add(StateOwnerTiming* owner, Phase phase, float ms);
        /// @brief Zero every owner's times (Systems, at the start of a profiled frame).
        void ResetFrame();
        /// @brief Every owner seen so far, in first-push order.
        const std::vector<StateOwnerTiming*>& Owners();
    }

    /// @brief Type-erased base for StateMachine<T>, used by States to drive
    /// every machine without knowing its enum type at the call site.
    class StateMachineOpaque
    {
    public:
        virtual ~StateMachineOpaque() = default;
        virtual void Update() = 0;
        virtual void LateUpdate() = 0;
        virtual void FixedUpdate() = 0;
    };

    /// @brief Finite state machine driven by an enum (or any equality-comparable hashable T).
    /// Register member-function callbacks per state with PushEnter/PushExit/
    /// PushUpdate/PushLateUpdate/PushFixedUpdate. SetState fires Exit on the
    /// outgoing state and Enter on the new one. Drive Update/LateUpdate/
    /// FixedUpdate through the States system, which owns each machine.
    template <class T>
    class StateMachine : public StateMachineOpaque
    {
    public:
        StateMachine() = default;
        StateMachine(T initialState) : _state(initialState) {}
        ~StateMachine() override = default;

        /// @brief Current state.
        inline T GetState() const { return _state; }

        /// @brief Switch state. Fires Exit on the old state, then Enter on the new one.
        /// Scopes losing coverage fire their exit-of-scope callback after Exit; scopes
        /// gaining coverage fire their enter-of-scope callback before Enter.
        /// No-op if the requested state is already current.
        inline void SetState(T state)
        {
            if (state == _state)
                return;

            Callback(_state, _exit);
            for (Scope& scope : _scopes)
                if (scope.onExitScope && scope.Covers(_state) && !scope.Covers(state))
                    scope.onExitScope();
            T previous = _state;
            _state = state;
            for (Scope& scope : _scopes)
                if (scope.onEnterScope && scope.Covers(state) && !scope.Covers(previous))
                    scope.onEnterScope();
            Callback(state, _enter);
        }

        /// @brief Dispatch every Update callback registered for the current state.
        void Update() override     { Callback(_state, _update, StateTiming::Phase::Update); }
        /// @brief Dispatch every LateUpdate callback registered for the current state.
        void LateUpdate() override { Callback(_state, _lateUpdate, StateTiming::Phase::Late); }
        /// @brief Dispatch every FixedUpdate callback registered for the current state.
        void FixedUpdate() override{ Callback(_state, _fixed, StateTiming::Phase::Fixed); }

        /// @brief Register `caller->method()` to run every Update while in `state`.
        /// Timed under C's name while Systems' profiling is on (Systems::GetStateProfiles).
        template <class C>
        void PushUpdate(T state, void (C::* method)(), C* caller)
        {
            _update[state].emplace_back(Entry{ std::bind(method, caller), StateTiming::OwnerFor(typeid(C), TypeId::GetId<C>()) });
        }
        /// @brief Register `caller->method()` to run every LateUpdate while in `state`.
        /// Timed under C's name while Systems' profiling is on (Systems::GetStateProfiles).
        template <class C>
        void PushLateUpdate(T state, void (C::* method)(), C* caller)
        {
            _lateUpdate[state].emplace_back(Entry{ std::bind(method, caller), StateTiming::OwnerFor(typeid(C), TypeId::GetId<C>()) });
        }
        /// @brief Register `caller->method()` to run every FixedUpdate while in `state`.
        /// Timed under C's name while Systems' profiling is on (Systems::GetStateProfiles).
        template <class C>
        void PushFixedUpdate(T state, void (C::* method)(), C* caller)
        {
            _fixed[state].emplace_back(Entry{ std::bind(method, caller), StateTiming::OwnerFor(typeid(C), TypeId::GetId<C>()) });
        }
        /// @brief Register `caller->method()` to run when entering `state`.
        template <class C>
        void PushEnter(T state, void (C::* method)(), C* caller)
        {
            _enter[state].emplace_back(Entry{ std::bind(method, caller), nullptr });
        }
        /// @brief Register `caller->method()` to run when leaving `state`.
        template <class C>
        void PushExit(T state, void (C::* method)(), C* caller)
        {
            _exit[state].emplace_back(Entry{ std::bind(method, caller), nullptr });
        }

        /// @brief Register a scope: a set of states paired with enter/exit-of-scope
        /// callbacks. `onEnterScope` fires when transitioning from a state outside
        /// the set to one inside it, before that state's Enter callbacks;
        /// `onExitScope` fires when transitioning from inside the set to outside,
        /// after the old state's Exit callbacks. Transitions between two states of
        /// the set fire neither. If the current state is already inside the set,
        /// `onEnterScope` fires immediately.
        void PushScope(std::unordered_set<T> states, std::function<void()> onEnterScope, std::function<void()> onExitScope)
        {
            _scopes.emplace_back(Scope{ std::move(states), std::move(onEnterScope), std::move(onExitScope) });
            Scope& scope = _scopes.back();
            if (scope.onEnterScope && scope.Covers(_state))
                scope.onEnterScope();
        }

    private:
        // owner: where the callback's time goes while profiling (Update, LateUpdate, FixedUpdate callbacks).
        struct Entry
        {
            std::function<void()> fn;
            StateOwnerTiming* owner = nullptr;
        };
        using CallbackMap = std::unordered_map<T, std::vector<Entry>>;

        struct Scope
        {
            std::unordered_set<T> states;
            std::function<void()> onEnterScope;
            std::function<void()> onExitScope;

            bool Covers(T state) const { return states.count(state) != 0; }
        };

        void Callback(T state, CallbackMap& cb)
        {
            auto it = cb.find(state);
            if (it == cb.end())
                return;
            for (auto& entry : it->second)
                entry.fn();
        }

        void Callback(T state, CallbackMap& cb, StateTiming::Phase phase)
        {
            if (!StateTiming::on)
            {
                Callback(state, cb);
                return;
            }
            auto it = cb.find(state);
            if (it == cb.end())
                return;
            for (auto& entry : it->second)
            {
                StateOwnerTiming* owner = entry.owner;
                const auto start = std::chrono::steady_clock::now();
                entry.fn();
                if (owner)
                    StateTiming::Add(owner, phase,
                        std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count());
            }
        }

        CallbackMap _update;
        CallbackMap _lateUpdate;
        CallbackMap _fixed;
        CallbackMap _enter;
        CallbackMap _exit;
        std::vector<Scope> _scopes;
        T _state = (T)0;
    };
}
