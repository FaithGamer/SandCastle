#include "npch.h"
#include "MainSys.h"
#include "GameState.h"

void MainSys::LinkCallbacks()
{
}

void MainSys::PostStart()
{
	States::Set(GameState::Run);
}
