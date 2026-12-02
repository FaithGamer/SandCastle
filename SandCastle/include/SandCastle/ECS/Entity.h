#pragma once
#include "SandCastle/Core/std_macros.h"
#include "EntityId.h"
#include "SandCastle/Core/Log.h"
#include <string_view>
#include <type_traits>
#include <utility>

namespace SandCastle
{
	class Transform;
	class SpriteRender;
	class Sprite;
	struct Animation;
	template<typename Component> struct StorageWarmer;

	/// @brief For internal use, makes the entity a parent
	struct Children
	{
		std::unordered_set<EntityId> children;
	};

	/// @brief For internal use, makes the entity a child
	struct Parent
	{
		EntityId parent;
	};

	/// @brief Lightweight handle to an EnTT entity in the engine's main registry.
	/// Holds an EntityId plus a validity flag. Components are added with Add<T>(),
	/// fetched with Get<T>(), and the entity is destroyed (along with children)
	/// via Destroy(). Parent/child links use AddChild/RemoveChild and propagate
	/// through the Transform component when present.
	class Entity
	{
	public:

		/// @brief An invalid entity handle, use it to store an entity later
		Entity() = default;
		/// @brief Create a handle to an existing entity of the main world
		Entity(EntityId entityId);
		/// @brief Create an entity in the main world
		static Entity Create();
		/// @brief Total entity count in the registry (alive + reserved).
		static size_t Count();
		/// @brief Number of entities owning the given component(s).
		template<typename ...Component>
		inline size_t CountOf()
		{
			Touch<Component...>();
			return registry.storage<Component...>().free_list();
		}
		/// @brief Destroy all entities having the mentioned components
		template <typename... Component>
		static void DestroyAll()
		{
			Touch<Component...>();
			auto view = View<Component...>();
			view.each([&](auto entity, auto&...)
				{
					Entity(entity).Destroy();
				});
		}

		/// @brief Create a view over entities having Component
		/// use when you iterate one component
		template<typename Component, typename... Other, typename... Exclude>
		inline static auto
			View(entt::exclude_t<Exclude...> exclude = entt::exclude_t{})
		{
			Touch<Component, Other..., Exclude...>();
			if constexpr (checkWarm)
				CheckWarm<Component, Other..., Exclude...>();
			return registry.view<Component, Other...>(exclude);
		}

		/// @brief The child's transform become affected by the parent's transform
		/// @param entity
		void AddChild(Entity entity);
		/// @brief Detach a specific child from this entity. Returns the iterator past the removed child for safe iteration.
		std::optional<std::unordered_set<EntityId>::iterator> RemoveChild(EntityId entity);
		/// @brief Detach every child from this entity.
		void RemoveAllChildren();
		/// @brief Detach this entity from its current parent.
		void Unparent();

		/// @brief Check validity of entity.
		/// @return true if valid
		bool Valid();

		/// @brief Add a component if it doesn't exists yet.
		/// @param args Parameters for the component constructor.
		/// @return Added component, or the one already in place.
		template<typename Component, typename... Args>
		Component* AddGet(Args&&... args)
		{
			static_assert(!std::is_same_v<std::remove_cvref_t<Component>, Transform>,
				"Use Add() for Transform.  Don't get until SpriteRender has been added");
			static_assert(!std::is_same_v<std::remove_cvref_t<Component>, SpriteRender>,
				"Use Add() for SpriteRender. Don't get until Transform has been added");
			Touch<Component>();

			if (!Valid()) {
				LOG_WARN("Trying to add a component to an invalid entity!");
				return nullptr;
			}
			return &registry.get_or_emplace<Component>(m_id, std::forward<Args>(args)...);
		}
		/// @brief Add a component constructed from `args`. No-op if the component already exists.
		template<typename Component, typename... Args>
		void Add(Args&&... args)
		{
			Touch<Component>();
			if (!Valid()) {
				LOG_WARN("Trying to add a component to an invalid entity!");
				return;
			}
			(void)registry.get_or_emplace<Component>(m_id, std::forward<Args>(args)...);
		}
		/// @brief Remove a component
		/// @tparam Component 
		template <typename Component>
		void Remove()
		{
			Touch<Component>();
			registry.remove<Component>(m_id);
		}
		/// @brief Access an entity component if it exists.
		/// Do not store the pointer as it may be invalidated.
		/// @return Component pointer, nullptr if doesn't exists.
		template <typename Component>
		Component* Get()
		{
			Touch<Component>();
			if constexpr (checkWarm)
				CheckWarm<Component>();
			return registry.try_get<Component>(m_id);
		}

		/// @brief Access an entity component if it exists
		/// @return Component reference, nullptr if doesn't exists.
		template <typename Component>
		Component* GetNoCheck()
		{
			Touch<Component>();
			if constexpr (checkWarm)
				CheckWarm<Component>();
			return &registry.get<Component>(m_id);
		}
		/// @brief Get the EntityId
		/// The EntityId will remain the same during the entity lifetime.
		/// It can be used to retreive the entity from it's World with no overhead.
		/// @return The EntityId
		EntityId GetId() const
		{
			return m_id;
		}
		/// @brief Shortcut for Get<Transform>(): returns the entity's Transform if any.
		Transform* gtr();

		/// @brief Destroy the entity and it's components, and does the same for every children
		/// Trying to access or add components after using this method
		/// will result in undefined behaviour
		void Destroy();

		/// @brief Get the first component in the registry
		/// Using this for components that appear only once in the registry.
		template <class T>
		static T* GetFirst()
		{
			Touch<T>();
			return Entity(Entity::View<T>().front()).Get<T>();
		}

		inline bool operator==(const Entity& rhs) const
		{
			return m_id == rhs.m_id;
		}

		static entt::registry registry;

		/// @brief Create the storage of every component type the code reaches through Entity
		/// (listed at program start). Main thread only, while no task reads the registry.
		/// The engine calls it once before the first frame; calling it again is harmless.
		static void WarmAll();
		/// @brief Number of component types listed for WarmAll.
		static size_t WarmCount();
		/// @brief For internal use (StorageWarmer): add a storage-creating function to WarmAll's list.
		static bool RegisterWarm(void (*warm)());
		/// @brief True on the thread that started the program.
		static bool IsMainThread();

	private:
#ifdef _DEBUG
		static constexpr bool checkWarm = true;
#else
		static constexpr bool checkWarm = false;
#endif
		/// @brief Lists each type for WarmAll. Takes an address only: compiles to no instruction.
		template<typename... Component>
		static void Touch() noexcept
		{
			((void)&StorageWarmer<std::remove_cvref_t<Component>>::registered, ...);
		}
		/// @brief Debug: off the main thread, log an error for each type whose storage doesn't exist yet.
		template<typename... Component>
		static void CheckWarm()
		{
			if (IsMainThread())
				return;
			((std::as_const(registry).storage<std::remove_cvref_t<Component>>() == nullptr
				? LogColdStorage(entt::type_name<std::remove_cvref_t<Component>>::value())
				: void()), ...);
		}
		static void LogColdStorage(std::string_view type);
		void DestroyFromParent();
		/// @brief Called by remove child
		void JustUnparent();
		/// @brief Called by remove parent
		void JustRemoveChild(EntityId id);
		Entity(EntityId, entt::registry* registry);
		EntityId m_id = EntityId(0);
		bool m_valid = false;

	public:

		/// @brief Create an entity with Transform and SpriteRender component
		///			at position 0, 0, 0
		/// @return The entity created
		static Entity CreateSprite(String defaultSprite = "square.png_0_0");
		static Entity CreateSprite(Sprite* sprite);
		/// @brief Create an entity with Transform and SpriteRender 
		/// and Animator component at position 0, 0, 0
		/// @param defaultAnimaion the animation that will be played by default
		/// @return 
		static Entity CreateAnimatedSprite(String defaultAnimation = "anim_test.anim",
			String defaultAnimStateName = "default");
		static Entity CreateAnimatedSprite(String animId, Animation* anim);

	};

	/// @brief For internal use: lists Component's storage for Entity::WarmAll when the program starts.
	/// Instantiated by every Entity template that reaches a storage.
	template<typename Component>
	struct StorageWarmer
	{
		static void Warm()
		{
			(void)Entity::registry.storage<Component>();
		}
		static inline const bool registered = Entity::RegisterWarm(&Warm);
	};
}