#include "npch.h"
#include "InitSystems.h"
#include "InitUI.h"
#include "InitStates.h"
#include "InitInputs.h"
#include "InitAudio.h"
#include <SandCastle/Core/Hardware.h>

int main()
{
	//Settings
	EngineSettings settings;
	settings.textureImport.filtering = TextureFiltering::Nearest;
	settings.appName = "{{PROJECT}}";
	settings.defaultLang = "en";
	//Version
	Versioning::Push("0.0.0");
	Engine::Init(settings);

	//Camera pixel art
	Camera::Constraints cons;
	cons.SetDefault();
	Camera::main->SetConstraints(cons);
	Camera::main->SetNearClippingPlane(-400);
	Camera::main->SetFarClippingPlane(400);
	SDL_SetWindowResizable(Window::GetSDLWindow(), false);
	//render
	SpriteRender::defaultLayer = Renderer2D::AddLayer("default");

	//Rng
	auto now = std::chrono::system_clock::now();
	auto seconds = duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
	Random::Seed((unsigned int)seconds);

	//Inits
	InitAudio();
	InitSystems();
	InitUI();
	InitStates();
	InitInputs();

	if (Hardware::IsSteamDeck())
	{
		Window::SetFullScreen(true);
	}
	Engine::Launch();
}
