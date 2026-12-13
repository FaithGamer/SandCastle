#include "pch.h"
#include "SandCastle/EngineSettings.h"

namespace SandCastle
{
	EngineSettings::EngineSettings()
		:
		appName("SandCastle Application"),
		startupWindowResolution(Vec2u(1280, 720)),
		fixedUpdateTimeStep(0.01f),
		fullscreen(false),
		textureImport(TextureImportSettings()),
		defaultLang(""),
		assetFolder("assets/")
	{

	}
	EngineSettings::EngineSettings(Serialized settings)
	{
		Deserialize(settings);
	}

	void EngineSettings::Deserialize(Serialized& settings)
	{
		appName = settings.GetString("app_name");

		startupWindowResolution.x = settings.GetArray<int>("resolution")[0];
		startupWindowResolution.y = settings.GetArray<int>("resolution")[1];
		fullscreen = settings.GetBool("fullscreen");
		fixedUpdateTimeStep = settings.GetFloat("fixed_time_step");
		auto texture = settings.GetObj("texture_import");
		textureImport.Deserialize(texture);
		defaultLang = settings.GetString("default_lang");
		assetFolder = settings.GetString("asset_folder");
		int64_t jobs = 0;
		if (settings.TryGet<int64_t>("job_threads", jobs))
			jobThreads = jobs > 0 ? (int)jobs : 0;
		bool showErrors = true;
		if (settings.TryGet<bool>("show_error_count", showErrors))
			showErrorCount = showErrors;
		bool glCheck = false;
		if (settings.TryGet<bool>("gl_error_check", glCheck))
			glErrorCheck = glCheck;
		//Optional: missing keys keep the defaults (physics on, 60 Hz)
		bool physicsOn = true;
		if (settings.TryGet<bool>("physics", physicsOn))
			physics = physicsOn;
		double stepHz = 0.0;
		if (settings.TryGet<double>("physics_step_hz", stepHz))
			physicsStepRate = (float)stepHz;
		int64_t workers = 0;
		if (settings.TryGet<int64_t>("physics_workers", workers))
			physicsWorkers = workers > 0 ? (int)workers : 0;
		double units = 0.0;
		if (settings.TryGet<double>("physics_units_per_meter", units))
			physicsUnitsPerMeter = units > 0.0 ? (float)units : 0.f;
		std::vector<float> gravity;
		if (settings.TryGet<std::vector<float>>("physics_gravity", gravity) && gravity.size() >= 2)
			physicsGravity = Vec2f(gravity[0], gravity[1]);
		double maxSpeed = 0.0;
		if (settings.TryGet<double>("physics_max_speed", maxSpeed))
			physicsMaxSpeed = maxSpeed > 0.0 ? (float)maxSpeed : 0.f;
		double sleep = 0.0;
		if (settings.TryGet<double>("physics_sleep_threshold", sleep))
			physicsSleepThreshold = sleep > 0.0 ? (float)sleep : 0.f;
	}

	Serialized EngineSettings::Serialize()
	{
		Serialized s;
		s["app_name"] = "SandCastle Application";
		s["resolution"].push_back(startupWindowResolution.x);
		s["resolution"].push_back(startupWindowResolution.y);
		s["fullscreen"] = fullscreen;
		s["fixed_time_step"] = (float)fixedUpdateTimeStep;
		s["texture_import"] = textureImport.Serialize();
		s["default_lang"] = defaultLang;
		s["asset_folder"] = assetFolder;
		s["job_threads"] = jobThreads;
		s["show_error_count"] = showErrorCount;
		s["gl_error_check"] = glErrorCheck;
		s["physics"] = physics;
		s["physics_step_hz"] = physicsStepRate;
		s["physics_workers"] = physicsWorkers;
		s["physics_units_per_meter"] = physicsUnitsPerMeter;
		if (physicsGravity)
		{
			s["physics_gravity"].push_back(physicsGravity->x);
			s["physics_gravity"].push_back(physicsGravity->y);
		}
		s["physics_max_speed"] = physicsMaxSpeed;
		s["physics_sleep_threshold"] = physicsSleepThreshold;

		return s;
	}
}