#pragma once
#include <string>
#include <optional>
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
	/// resolution and fullscreen mode, the FixedUpdate cadence, physics (on/off,
	/// its own step rate, workers, units, gravity, speed cap, sleep threshold), the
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
		/// Red "N errors, see logfile.txt" in the window's top-right corner in Debug and Release
		/// (JSON "show_error_count", default true). False: never drawn; the count and the log stay.
		/// Same as Renderer2D::SetErrorCountShown.
		bool showErrorCount = true;
		/// Dev check for GL errors (JSON "gl_error_check", default false): glGetError after each
		/// render phase and compute command, each distinct error logged once with where it happened.
		/// Debug and Release; Distrib compiles it out. Same as Renderer2D::SetGlErrorCheck.
		bool glErrorCheck = false;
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
		/// World length units per meter (JSON "physics_units_per_meter"): 32 for a game that
		/// measures in pixels at 32 px a meter. Box2D's tolerances, its default sleep threshold
		/// and its speed cap follow it. 0 (default) = leave it: Box2D's 1, or what the game set
		/// with b2SetLengthUnitsPerMeter before Engine::Init. Same as Physics::SetLengthUnitsPerMeter.
		float physicsUnitsPerMeter = 0.f;
		/// World gravity in units per second squared (JSON "physics_gravity": [x, y]). Unset
		/// (default) = leave it: {0, -9.81}, or what the game set before Engine::Init. Gravity is
		/// in the world's units: a game at 32 units a meter wants about {0, -9.81 * 32}.
		/// Same as Physics::SetGravity.
		std::optional<Vec2f> physicsGravity;
		/// Fastest a body may move, in units per second (JSON "physics_max_speed").
		/// 0 (default) = Box2D's: 400 meters a second in the world's units. Same as Physics::SetMaximumSpeed.
		float physicsMaxSpeed = 0.f;
		/// Sleep threshold of new bodies, in units per second (JSON "physics_sleep_threshold"): a
		/// body slower than this for half a second may sleep (its whole island must). 0 (default) =
		/// Box2D's: 0.05 meters a second in the world's units (1.6 at 32 units a meter). Raise it
		/// when deep piles never sleep. Same as Physics::SetDefaultSleepThreshold.
		float physicsSleepThreshold = 0.f;
		/// Startup loading bar, up from right after Renderer2D::Init to the first frame.
		/// Not read from the JSON settings.
		LoadingScreenSettings loadingScreen;
	};
}