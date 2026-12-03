#include "npch.h"
#include "MainSys.h"
#include "GameState.h"

void MainSys::LinkCallbacks()
{
	SetScope(GameState::Run);
}

void MainSys::PostStart()
{
	States::Set(GameState::Run);
}
