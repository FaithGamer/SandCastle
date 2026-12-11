#pragma once
#include "std_macros.h"
#include "SandCastle/Internal/Singleton.h"
#include "TypeId.h"
#include "SandCastle/Core/Log.h"
#include "SandCastle/Core/Delegate.h"
#include "SandCastle/Core/Signal.h"
#include "SandCastle/Core/Textual.h"
#include "SandCastle/Render/Texture.h"
#include "SandCastle/Render/Sprite.h"
#include "SandCastle/Render/Animation.h"
#include "SandCastle/Render/Shader.h"
#include "SandCastle/Render/ComputeShader.h"
#include "SandCastle/Core/LangSignal.h"
#include <unordered_map>

namespace SandCastle
{
	class Assets;
	class Engine;

	/// @brief Type-erased base for any asset stored by the Assets singleton.
	/// Used so heterogeneous assets (textures, sprites, shaders, animations,
	/// localized text) can live in a single container and be discriminated
	/// by their GetType() id.
	class OpaqueAsset
	{
	public:
		virtual ~OpaqueAsset() {};
		virtual int32_t GetType() = 0;
	protected:
	};

	/// @brief Strongly typed wrapper around an asset of type T owned by the Assets store.
	/// Non-copyable: the asset is stored once and accessed through Ptr().
	template<class T>
	class Asset : public OpaqueAsset
	{
	public:
		Asset()
		{
		}
		Asset(T&& ptr) : m_data(std::move(ptr))
		{

		}
		~Asset()
		{

		}

		Asset(const Asset<T>& asset) = delete;
		Asset(const Asset<T>&& asset) = delete;
		inline T* Ptr()
		{
			return &m_data;
		}
		inline int32_t GetType()
		{
			return TypeId::GetId<T>();
		}
	private:

		friend Assets;
		T m_data;

	};

	/// @brief Central asset registry: scans the asset folder, parses metadata,
	/// loads textures/sprites/shaders/animations/localized text, and serves
	/// them by name. Supports localization (per-language asset overrides) and
	/// HotReload() during development. Access via Assets::Instance() or the
	/// static Get<T>(name) helper.
	class Assets : public Singleton<Assets>
	{
	public:

		Assets();
		/// @brief Set the root asset folder and the default language, then load
		/// every asset found under it. Called by Engine::Init().
		void Init(const String& folder, const String& defaultLang);

		/// @brief Re-scan the asset folder and reload changed assets in place: textures (`.png`),
		/// compute shaders (`.comp`, recompiled; one that fails keeps its old version) and
		/// `.textual` files (keys added or changed; a key removed from its file keeps its last value).
		/// Main thread only, while no job reads assets.
		void HotReload();
		/// @brief Root asset folder (e.g. "assets/").
		static String GetFolder();
		/// @brief Switch the active language; localized assets are swapped in atomically.
		static void SetLang(const String& lang);
		/// @brief Currently selected language id.
		static String GetLang();
		/// @brief Every language id discovered while scanning the asset folder.
		static std::vector<String> GetAvailableLangs();
		/// @brief Fetch a typed asset by its filename (e.g. "ship.png", "explosion.anim").
		/// Specialized for Sprite, Texture, Shader, ComputeShader ("name.comp"), Animation,
		/// Textual; using any
		/// other type triggers a runtime error. The Textual specialization logs an
		/// error and returns nullptr when the key is missing (callers must null-check);
		/// the other specializations assert.
		template <class T>
		inline static T* Get(const String& name)
		{
			ASSERT_LOG_ERROR(false, "Asset type non implemented.");
		}
		/// @brief Check whether a sprite with this name was registered (no assert if absent).
		inline static bool HasSprite(const String& name)
		{
			return Instance()->m_sprites.find(name) != Instance()->m_sprites.end();
		}
		/// @brief Check whether an animation with this name was registered (no assert if absent).
		/// Get<Animation> asserts and dereferences end() on a miss, so call this first
		/// whenever the .anim may legitimately be absent (art not delivered yet).
		inline static bool HasAnimation(const String& name)
		{
			return Instance()->m_animations.find(name) != Instance()->m_animations.end();
		}
		/// @brief Check whether a localized textual with this name was registered (no assert if absent).
		inline static bool HasTextual(const String& name)
		{
			return Instance()->m_textuals.find(name) != Instance()->m_textuals.end();
		}
		/// @brief Add a Textual key, or change its text, while the game runs (no file is written).
		/// @param lang the language it belongs to (e.g. "en"); "" for a game without localized
		/// folders. A key set in the active language is found right away by HasTextual / Get<Textual>;
		/// in another language, once SetLang switches to it. Unknown language: logs an error, does nothing.
		/// A Textual* already fetched for this key stays valid and reads the new text.
		/// Main thread only, while no job reads Textuals.
		static void SetTextual(const String& lang, const String& key, const String& value);
		/// @brief Check whether a compute shader with this name ("name.comp") was loaded (no assert if absent).
		inline static bool HasComputeShader(const String& name)
		{
			return Instance()->m_computeShaders.find(name) != Instance()->m_computeShaders.end();
		}
		template <>
		inline static Sprite* Get(const String& name);
		template <>
		inline static Texture* Get(const String& name);
		template <>
		inline static Shader* Get(const String& name);
		template <>
		inline static ComputeShader* Get(const String& name);
		template <>
		inline static Animation* Get(const String& name);
		template <>
		inline static Textual* Get(const String& name);

		Signal<LangSignal*> langSignal;
	private:
		friend sptr<Assets> Singleton<Assets>::Instance();
		friend void Singleton<Assets>::Kill();

		template<class T, class... Args>
		static sptr<Asset<T>> MakeAsset(Args&&... args)
		{
			return makesptr<Asset<T>>(T(args...));
			//asset->m_ptr = new T(args...);
			//return asset;
		}

		void InitLang();
		void ChangeLocaTexture(sptr<OpaqueAsset>& prev, const String& key);
		void ChangeLocaTextual(sptr<OpaqueAsset>& prev, const String& key);

		void GenerateSprites(String filename, Serialized& spritesheet, const Texture* texture);
		void LoadAssets();
		void InitFunctions();
		void AddAsset(const String& path, bool localized, const String& lang);
		void CompileShaders();
		uint64_t LoadWeight(const String& path, uint64_t bytes) const;
		void ReportLoad(uint64_t weight);

		template<class T>
		void InsertLocalizedAsset(const String& filename, const String& lang, sptr<Asset<T>> asset)
		{
			m_localized[lang].assets.insert(MakePair(filename, asset));
		}
		void CreateAnimations();
		Serialized CreateDefaultTextureImportSettings();
		Serialized CreateDefaultSpritesheet(const Texture* texture);
		void AddAnimation(const String& filename, const String& path, bool localized, const String& lang);
		void AddTexture(const String& filename, const String& path, bool localized, const String& lang);
		void AddFragmentShader(const String& filename, const String& path, bool localized, const String& lang);
		void AddVertexShader(const String& filename, const String& path, bool localized, const String& lang);
		void AddGeometryShader(const String& filename, const String& path, bool localized, const String& lang);
		void AddComputeShader(const String& filename, const String& path, bool localized, const String& lang);
		void AddAudio(const String& filename, const String& path, bool localized, const String& lang);
		void AddTextual(const String& filename, const String& path, bool localized, const String& lang);
		//Adds or overwrites a key in lang ("" = not localized), and in m_textuals when lang is active.
		void PutTextual(const String& lang, const String& key, const String& value);

		struct ShaderSources
		{
			String vertex;
			String geometry;
			String fragment;
		};

	private:
		friend Engine;
		String m_folder = "assets/";
		String m_lang = "";
		String m_langFallback = "";
		bool m_reloading = false;
		struct Localized
		{
			std::unordered_map<String, sptr<OpaqueAsset>> assets;
		};
		std::unordered_map<String, Localized> m_localized;
		std::vector<String> m_availableLangs;
		std::set<String> m_localizedAssets;

		std::unordered_map<String, Sprite> m_sprites;
		std::unordered_map<String, Texture> m_textures;
		std::unordered_map<String, Shader> m_shaders;
		//Made in place (never copied or moved): Compute keeps their addresses.
		std::unordered_map<String, ComputeShader> m_computeShaders;
		std::unordered_map<String, Animation> m_animations;
		std::unordered_map<String, Textual> m_textuals;

		std::unordered_map<String, Delegate<void, Assets, const String&, const String&, bool, const String&>> m_addAssetFunctions;
		std::unordered_map<int32_t, Delegate<void, Assets, sptr<OpaqueAsset>&, const String&>> m_changeLocaFunctions;
		std::unordered_map<String, ShaderSources> m_shadersPath;
		std::vector<std::pair<String, Serialized>> m_animSerialized;

		//Pace of the startup loading bar (LoadingScreen): the load's whole weight,
		//known once LoadAssets has walked the folder, and how much of it is done.
		uint64_t m_loadTotal = 0;
		uint64_t m_loadDone = 0;
	};
}

#include "Assets.tpp"
