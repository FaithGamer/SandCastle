#include "npch.h"
#include "InitSystems.h"
#include "MainSys.h"
#include "SettingSys.h"
#include "DevSys.h"

void InitSystems()
{
	Systems::Push<States>();
	Systems::Push<SettingSys>();
	Systems::Push<MainSys>();
	Systems::Push<DevSys>();
}
