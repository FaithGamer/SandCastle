#include "npch.h"
#include "BadUiSys.h"

void BadUiSys::OnEnterRun()
{
	_d->canvas = Ui::Begin(nullptr);
	SandCastle::Ui::TextLoc("bad_title");
	Ui::End();
}
