#include "npch.h"
#include "DevSys.h"
#include <imgui/imgui.h>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace
{
	// The package's credits.txt is the game's own credits.txt (optional) followed by the
	// engine's (its libraries' licenses, required), the engine at the path the vcxproj builds against.
	const fs::path kGameCredits = "credits.txt";
	const fs::path kEngineCredits = fs::path(R"({{SANDCASTLE}})") / "SandCastle" / "credits.txt";
	const fs::path kBuildDir = "build/{{PROJECT}}";
	const fs::path kDistribExe = "bin/x64-Distrib/{{PROJECT}}.exe";

	bool ReadText(const fs::path& path, String& out)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in)
			return false;
		std::stringstream ss;
		ss << in.rdbuf();
		out = ss.str();
		return true;
	}
}

void DevSys::ExportTab()
{
	if (!ImGui::BeginTabItem("export"))
		return;
	if (ImGui::Button("export"))
	{
		if (!CreateDistrib())
		{
			LOG_ERROR("cannot create distrib.");
		}
	}
	ImGui::EndTabItem();
}

// Packages the Distrib build into build/<project>: the exe, credits.txt and assets/.
// A previous package is renamed after the version before the current one.
bool DevSys::CreateDistrib()
{
	try
	{
		String engineCredits, gameCredits;
		if (!ReadText(kEngineCredits, engineCredits))
		{
			LOG_ERROR("distrib: the engine's credits are missing: {}", kEngineCredits.string());
			return false;
		}
		ReadText(kGameCredits, gameCredits);
		while (!gameCredits.empty() && (gameCredits.back() == '\n' || gameCredits.back() == '\r'))
			gameCredits.pop_back();
		String credits = gameCredits.empty() ? engineCredits : gameCredits + "\n\n\n" + engineCredits;

		auto ver = Versioning::GetAll();
		String version = ver.empty() ? "0.0.0" : ver.front();
		if (ver.size() >= 2)
			version = ver[ver.size() - 2];
		if (fs::exists(kBuildDir))
		{
			fs::rename(kBuildDir, kBuildDir.string() + version);
		}

		fs::create_directories(kBuildDir);

		fs::copy_file(
			kDistribExe,
			kBuildDir / kDistribExe.filename(),
			fs::copy_options::overwrite_existing);

		{
			std::ofstream out(kBuildDir / "credits.txt", std::ios::binary | std::ios::trunc);
			out << credits;
			if (!out)
			{
				LOG_ERROR("distrib: could not write {}", (kBuildDir / "credits.txt").string());
				return false;
			}
		}

		fs::copy(
			"assets",
			kBuildDir / "assets",
			fs::copy_options::recursive | fs::copy_options::overwrite_existing);

		return true;
	}
	catch (const fs::filesystem_error& e)
	{
		LOG_ERROR("filesystem_error: {} | path1: {} | path2: {} | code: {}",
			e.what(), e.path1().string(), e.path2().string(), e.code().message());
		return false;
	}
	catch (const std::exception& e)
	{
		LOG_ERROR("exception: {}", e.what());
		return false;
	}
	catch (...)
	{
		LOG_ERROR("unknown exception");
		return false;
	}
}
