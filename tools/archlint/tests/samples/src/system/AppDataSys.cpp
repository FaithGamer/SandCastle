#include "npch.h"
#include "AppDataSys.h"

// CreateData() and DeleteData() in a comment are not code.
void AppDataSys::LinkCallbacks()
{
	PushEnter(GameState::Run, &AppDataSys::OnEnterRun);
}

void AppDataSys::OnStart()
{
	// App-wide: settings live for the whole run, across every state.
	CreateData();
}

void AppDataSys::OnEnterRun()
{
	_d->menu.CreateData();
	auto later = [this] { Log(); };
}
