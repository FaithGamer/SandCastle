#include "npch.h"
#include "InitStates.h"
#include "GameState.h"

void InitStates()
{
	States::Push<GameState>();
}
