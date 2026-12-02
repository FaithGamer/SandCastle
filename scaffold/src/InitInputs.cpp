#include "npch.h"

void InitInputs()
{
	auto m = Inputs::CreateInputMap("default");
	auto click = m->CreateButtonInput("click");
	click->BindMouse(Mouse::Button::Left);
	click->SetSignalOnRelease(true);
}
