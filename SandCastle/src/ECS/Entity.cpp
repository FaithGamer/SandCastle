#include "pch.h"
#include <thread>
#include "SandCastle/ECS/Entity.h"
#include "SandCastle/ECS/Systems.h"
#include "SandCastle/Render/Transform.h"
#include "SandCastle/Render/SpriteRender.h"
#include "EcsChecks.h"
#ifdef SC_ECS_CHECKS
#include <intrin.h>
// Create and Destroy can't take a call site argument (that would change the lib's symbols for games built
// without SC_ECS_CHECKS): they report their return address instead, so they must never be inlined.
#define SC_ECS_NOINLINE __declspec(noinline)
#else
#define SC_ECS_NOINLINE
#endif
namespace SandCastle
{
	entt::registry Entity::registry = entt::registry();

	namespace
	{
		// Function-local static: built on first use, so StorageWarmer's start-up registrations
		// in any order of static initialization find it ready.
		std::vector<void (*)()>& WarmList()
		{
			static std::vector<void (*)()> list;
			return list;
		}
		// Static initialization runs on the thread that starts the program.
		const std::thread::id mainThread = std::this_thread::get_id();
	}

	bool Entity::RegisterWarm(void (*warm)())
	{
		WarmList().push_back(warm);
		return true;
	}

	void Entity::WarmAll()
	{
		if (!IsMainThread())
			LOG_ERROR("Entity::WarmAll must run on the main thread.");
		for (auto warm : WarmList())
			warm();
		LOG_INFO("Component storages warmed: {0} types.", WarmList().size());
	}

	size_t Entity::WarmCount()
	{
		return WarmList().size();
	}

	bool Entity::IsMainThread()
	{
		return std::this_thread::get_id() == mainThread;
	}

	void Entity::LogColdStorage(std::string_view type)
	{
		LOG_ERROR("ECS: the storage of {0} is read off the main thread before it exists. "
			"Call Entity::WarmAll() on the main thread before starting tasks that read the registry.", type);
	}

	Entity::Entity(EntityId entityId) : m_id(entityId)
	{
		m_valid = true;
	}

	SC_ECS_NOINLINE Entity Entity::Create()
	{
#ifdef SC_ECS_CHECKS
		EcsChecks::Check("Entity::Create", nullptr, _ReturnAddress());
#endif
		Entity entity;
		entity.m_id = registry.create();
		entity.m_valid = true;
		return entity;
	}

	size_t Entity::Count()
	{
		return registry.storage<EntityId>().free_list();
	}

	void Entity::AddChild(Entity entity)
	{
		if (!entity.Valid())
		{
			LOG_ERROR("Cannot add an invalid entity as a children.");
			return;
		}
		if (entity.GetId() == m_id)
		{
			LOG_ERROR("Entity cannot have itself as a child.");
			return;
		}

		//The child's world transform is resolved through the parent's, so the
		//parent needs one as well. Without it SetParent refuses the link and the
		//child would silently stay a root.
		Add<Transform>();

		entity.Unparent();
		entity.AddGet<Parent>()->parent = m_id;

		auto children = AddGet<Children>();
		children->children.insert(entity.m_id);

		entity.Add<Transform>();
		auto transformChildren = entity.Get<Transform>();
		transformChildren->SetParent(m_id);

	}

	std::optional<std::unordered_set<EntityId>::iterator> Entity::RemoveChild(EntityId entity)
	{
		auto children = Get<Children>();

		if (children == nullptr)
			return std::nullopt;

		auto find_it = children->children.find(entity);
		if (find_it == children->children.end())
			return std::nullopt;
		
		Entity(*find_it).JustUnparent();
		return children->children.erase(find_it);
	}

	void Entity::RemoveAllChildren()
	{
		auto children = Get<Children>();

		if (children == nullptr)
			return;
		for (auto it = children->children.begin(); it != children->children.end();)
		{
			Entity(*it).JustUnparent();
			it = children->children.erase(it);
		}
	}

	void Entity::Unparent()
	{
		auto transform = Get<Transform>();
		if (transform != nullptr)
		{
			transform->RemoveParent();
		}
		auto parent = Get<Parent>();
		if (parent != nullptr)
		{
			Entity(parent->parent).JustRemoveChild(m_id);
			Remove<Parent>();
		}
	}

	bool Entity::Valid()
	{
		return m_valid && registry.valid(m_id);
	}

	Transform* Entity::gtr()
	{
		return Get<Transform>();
	}

	SC_ECS_NOINLINE void Entity::Destroy()
	{
#ifdef SC_ECS_CHECKS
		EcsChecks::Check("Entity::Destroy", nullptr, _ReturnAddress());
#endif
		if (!Valid())
		{
#ifndef SANDCASTLE_DISTRIB
			LOG_WARN("Trying to destroy an invalid entity.");
#endif
			return;
		}

		auto children = Get<Children>();
		if (children != nullptr)
		{
			for (auto& child : children->children)
			{
				Entity(child).DestroyFromParent();
			}
		}
		Unparent();
		m_valid = false;
		registry.destroy(m_id);
	}

	void Entity::DestroyFromParent()
	{
		if (!Valid())
		{
			LOG_WARN("Child of destroying parent invalid.");
			return;
		}

		auto children = Get<Children>();
		if (children != nullptr)
		{
			for (auto& child : children->children)
			{
				Entity(child).DestroyFromParent();
			}
		}

		m_valid = false;
		registry.destroy(m_id);
	}

	void Entity::JustUnparent()
	{
		auto transform = Get<Transform>();
		if (transform != nullptr)
		{
			transform->RemoveParent();
		}
		//The Parent component has to go either way. Leaving it behind points the
		//entity at a parent that no longer lists it as a child, and a later
		//Unparent() would call JustRemoveChild on that stale, possibly dead id.
		Remove<Parent>();
	}

	void Entity::JustRemoveChild(EntityId id)
	{
		auto children = Get<Children>();
		if (children == nullptr)
			return;

		children->children.erase(id);
		if (children->children.empty())
		{
			Remove<Children>();
		}
	}
}