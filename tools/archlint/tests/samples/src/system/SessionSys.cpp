#include "npch.h"
#include "SessionSys.h"

// Session data: lives from New game until Quit to menu, across Run, Pause and Menu ("Resume").
void SessionSys::LinkCallbacks()
{
	PushEnter(GameState::Run, &SessionSys::OnEnterRun);
	Listen(sys(MenuSys)->newGame, &SessionSys::OnNewGame);
}

void SessionSys::OnNewGame()
{
	if (_d) DeleteData();
	CreateData();
}

void SessionSys::QuitToMenu()
{
	EndSession();
}

void SessionSys::EndSession()
{
	DeleteData();
}

void SessionSys::OnEnterRun()
{
	_d->runs++;
}
