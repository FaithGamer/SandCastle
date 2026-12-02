#include "npch.h"
#include "GoodSys.h"

void GoodSys::BuildUi()
{
	Ui::Begin(_d->canvas);
	Ui::TextLoc("good_title");
	Ui::End();
}
