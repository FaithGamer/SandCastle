#pragma once
#include <string>
#include "SandCastle/Internal/Singleton.h"
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Core/Time.h"
#include "SandCastle/Core/Serialization.h"
#include "SandCastle/Render/TextureSettings.h"
#include "SandCastle/Render/LoadingScreen.h"

namespace SandCastle
{
	//To do: enable serialization/deserialization
	/// @brief Parameters consumed by Engine::Init() to bootstrap the runtime.
	/// Holds the application identity (used for the window title and the
	/// roaming/save folder), where assets live on disk, the startup window
	/// resolution and fullscreen mode, the FixedUpdate cadence, physics (on/off and
	/// its own step rate), the
	/// default texture import options applied to every loaded texture, and
	/// the settings of the startup loading bar.
	struct EngineSettings : public Serializable
	{
		EngineSettings();
		EngineSettings(Serialized settings);
		void Deserialize(Serialized& parameters) override;
		Serialized Serialize() override;

		std::string appName;
		std::string assetFolder;
		Vec2u startupWindowResolution;
		Time fixedUpdateTimeStep;
		bool fullscreen;
		TextureImportSettings textureImport;
		String defaultLang;
		/// Max frames per second. 0 = unlimited.
		int frameCap = 0;
		/// Job pool threads (JSON "job_threads"). 0 = automatic: cores - 2, at least 1, at most 16.
		/// A value set here may go above 16.
		int jobThreads = 0;
		/// Physics on (JSON "physics", default true). False: no Box2D world, no
		/// PhysicsSystem; Physics calls and new Bodies log one error and do nothing.
		/// For games that don't use physics.
		bool physics = true;
		/// Physics steps per second (JSON "physics_step_hz", default 60), apart from
		/// fixedUpdateTimeStep: changing one doesn't change the other. Same as
		/// Physics::SetStepRate, which can also change it at runtime.
		float physicsStepRate = 60.f;
		/// Box2D workers (JSON "physics_workers"): threads that step the world, the main
		/// thread included, the others taken from the job pool. 0 = automatic:
		/// min(4, job pool threads + 1). 1 = Box2D on the main thread only. At most 64.
		/// Same as Physics::SetWorkerCount. Unused while physics is off.
		int physicsWorkers = 0;
		/// Startup loading bar, up from right after Renderer2D::Init to the first frame.
		/// Not read from the JSON settings.
		LoadingScreenSettings loadingScreen;
	};
}