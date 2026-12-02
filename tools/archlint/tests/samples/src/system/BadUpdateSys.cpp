#include "npch.h"
#include "BadUpdateSys.h"

void BadUpdateSys::LinkCallbacks()
{
	PushUpdate(GameState::Run, &BadUpdateSys::Update);
	PushFixedUpdate(GameState::Run,
		&BadUpdateSys::FixedUpdate);
	PushLateUpdate(GameState::Menu, &BadUpdateSys::LateUpdate);
	PushEnter(GameState::Run, &BadUpdateSys::OnEnterRun);
}
