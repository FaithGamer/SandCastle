#include "npch.h"
#include "BadScopeSys.h"

void BadScopeSys::LinkCallbacks()
{
	PushEnter(GameState::Run, &BadScopeSys::OnEnterRun);
	PushExit(GameState::Run,
		&BadScopeSys::OnExitRun);
}

void BadScopeSys::OnEnterRun()
{
	CreateData();
	_d->count = 0;
}

void BadScopeSys::OnExitRun()
{
	this->DeleteData();
}
