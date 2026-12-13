#include "pch.h"
#include <thread>

#include "SandCastle/Engine.h"
#include "SandCastle/ECS/Systems.h"
#include "SandCastle/ECS/Entity.h"
#include "SandCastle/Render/Window.h"
#include "SandCastle/EngineSettings.h"
#include "SandCastle/Input/Inputs.h"
#include "SandCastle/Internal/ImGuiLoader.h"
#include "SandCastle/Render/Renderer2D.h"
#include "SandCastle/Render/LoadingScreen.h"
#include "SandCastle/Render/AnimationSystem.h"
#include "SandCastle/Core/Assets.h"
#include "SandCastle/Render/SpriteRenderSystem.h"
#include "SandCastle/Render/LineRendererSystem.h"
#include "SandCastle/Render/WireRenderSystem.h"
#include "SandCastle/Render/ParticleSystem.h"
#include "SandCastle/ECS/States.h"
#include "SandCastle/Physics/PhysicsSystem.h"
#include "SandCastle/Physics/Physics.h"
#include "SandCastle/Audio/Audio.h"
#include "SandCastle/UI/Ui.h"
#include "SandCastle/Core/Versioning.h"
#include "SandCastle/Core/Roaming.h"
#include "SandCastle/Core/Jobs.h"
#include "Render/ComputeRuntime.h"

#ifdef _WIN32
// Exported from the game's .exe (this object file is always pulled in via Engine::Init).
// Hybrid-graphics drivers look these up to pick the discrete GPU over the integrated one.
extern "C"
{
	__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
	__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace SandCastle
{
	bool Engine::play = true;
	bool Engine::init = false;
	int  Engine::frameCap = 0;

	void Engine::Init(EngineSettings settings)
	{
		Log::Instance()->Init();

		LOG_INFO("Engine start.");

		TextureImportSettings::defaultSettings = settings.textureImport;

		SetRoamingApp(settings.appName);

		// Before the game's Init, so its systems can run jobs from OnStart.
		Jobs::TagThisThread(JobThread::Main);
		Jobs::Start(settings.jobThreads);
		LOG_INFO("Job pool: {0} threads.", Jobs::ThreadCount());

		LOG_INFO("Creating window...");
		String windowName = settings.appName + " - " + Versioning::Get();
		Window::Instance()->Init(windowName, settings.startupWindowResolution);
		Window::SetFullScreen(settings.fullscreen);
		LOG_INFO("Initializing context...");
		Renderer2D::Instance()->Init();
		Renderer2D::SetErrorCountShown(settings.showErrorCount);
		Renderer2D::SetGlErrorCheck(settings.glErrorCheck);
		LoadingScreen::Begin(settings.loadingScreen);
		LOG_INFO("Initializing audio...");
		Audio::Instance()->Init();
		LOG_INFO("Loading assets...");
		Assets::Instance()->Init(settings.assetFolder, settings.defaultLang);
		LoadingScreen::Complete();
		Audio::Instance()->PostAssetInit();
		LOG_INFO("Initializing renderer...");
		Renderer2D::Instance()->PostAssetInit();
		Renderer2D::AddLayer("DebugLayer");
		if (settings.physics)
		{
			LOG_INFO("Initializing Physics ({0} Hz)...", settings.physicsStepRate);
			// Before the world is made: Box2D reads the units then (0 = leave them)
			if (settings.physicsUnitsPerMeter > 0.f)
				Physics::SetLengthUnitsPerMeter(settings.physicsUnitsPerMeter);
			Physics::SetEnabled(true);
			Physics::SetStepRate(settings.physicsStepRate);
			// After Jobs::Start: the automatic count reads the pool size
			Physics::SetWorkerCount(settings.physicsWorkers);
			// Unset ones leave what Box2D or the game already set
			if (settings.physicsGravity)
				Physics::SetGravity(*settings.physicsGravity);
			if (settings.physicsMaxSpeed > 0.f)
				Physics::SetMaximumSpeed(settings.physicsMaxSpeed);
			if (settings.physicsSleepThreshold > 0.f)
				Physics::SetDefaultSleepThreshold(settings.physicsSleepThreshold);
			LOG_INFO("Physics workers: {0}, {1} units a meter.", Physics::GetWorkerCount(), Physics::GetLengthUnitsPerMeter());
		}
		else
		{
			LOG_INFO("Physics off (EngineSettings::physics = false).");
			Physics::SetEnabled(false);
		}
		LOG_INFO("Loading UI...");
		Inputs::Instance();
		Ui::Instance();
		LOG_INFO("Creating world...");
		auto system = Systems::Instance();
		system->Init();
		Systems::SetFixedUpdateTime(settings.fixedUpdateTimeStep);
#ifdef SC_IMGUI
		ImGuiLoader::LoadImGui(Window::GetSDLWindow(), Window::GetRenderContext());
#endif

		//Default systems
		Systems::Push<SpriteRenderSystem>();
		Systems::Push<LineRendererSystem>();
		Systems::Push<WireRenderSystem>();
		Systems::Push<AnimationSystem>();
		if (settings.physics)
			Systems::Push<PhysicsSystem>();
		Systems::Push<ParticleSystem>();
		Systems::Push<States>();

		frameCap = settings.frameCap;
		init = true;
	}

	void Engine::Init(const String& settingsPath)
	{
		Serialized settingsJson(settingsPath);
		EngineSettings settings;
		if (settingsJson.HadLoadError())
		{
			LOG_WARN("Couldn't load engine parameters at path: {0}", settingsPath);
		}
		else
		{
			settings = EngineSettings(settingsJson);
		}
		Init(settings);
	}

	void Engine::Launch()
	{
		// The game's init is done: create every component storage now, before any task reads the registry.
		Entity::WarmAll();
		play = true;
		using Clock = std::chrono::steady_clock;
		const bool hasCap = frameCap > 0;
		const auto targetFrame = hasCap
			? std::chrono::duration_cast<Clock::duration>(
				std::chrono::duration<double>(1.0 / frameCap))
			: Clock::duration::zero();

		while (play)
		{
			auto frameStart = Clock::now();
			Systems::Instance()->Update();
			if (hasCap)
			{
				auto elapsed = Clock::now() - frameStart;
				if (elapsed < targetFrame)
					std::this_thread::sleep_for(targetFrame - elapsed);
			}
		}

		Renderer2D::Instance()->Wait();

		Inputs::Kill();
		// A reader left live would race the systems' teardown (and stop SC_ECS_CHECKS builds): wait them first.
		Jobs::WaitEcsReaders();
		Systems::Kill();
		// After the systems are gone (their destructors may still wait on jobs), before the registry is cleared.
		Jobs::Stop();
		// The systems and the pool are gone, so no step runs and no Box2D task is queued: destroy the world once.
		// Bodies still on entities are freed when the registry goes, later: their ids are stale by then
		// (b2Body_IsValid is false), so their destructors skip Box2D. Physics off: there is no world.
		Physics::Kill();
		Ui::Kill();
		// Compute's GL objects and fences go on the render thread while it still runs.
		ComputeRuntime::Shutdown();
		Renderer2D::Kill();
		Window::Kill();
#ifdef SC_IMGUI
		ImGuiLoader::ExitImGui();
#endif
	}

	void Engine::Stop()
	{
		play = false;
	}
	bool Engine::IsInit()
	{
		return init;
	}
}

