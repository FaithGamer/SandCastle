#include "npch.h"
#include "BadAssetSys.h"

void BadAssetSys::LoadAssets()
{
	_a->icon = Assets::Get<Sprite>("icon.png_0_0");
}

void BadAssetSys::OnRunUpdate()
{
	Sprite* s = Assets::Get<Sprite>("late.png_0_0");
	Draw(s);
}

static Sprite* g_cached = Assets::Get<Sprite>("global.png_0_0");
