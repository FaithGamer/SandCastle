#include "npch.h"
#include "ScopedSys.h"

void ScopedSys::LinkCallbacks()
{
	SetScope(GameState::Run);
	PushEnter(GameState::Run, &ScopedSys::OnEnterRun);
}

void ScopedSys::OnEnterRun()
{
	_d->count = 0;
}

void ScopedSys::Reset()
{
	CreateData();
}
