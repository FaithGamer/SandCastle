#include "InitAudio.h"
#include "npch.h"

void InitAudio()
{
	Audio::AddChannel("Music");
	Audio::AddChannel("SFX");
	Audio::AddChannel("Notifications");
	Audio::AddChannel("Ambience");

	Audio::SetMuteWhenMinmized("Notifications", false);
}
