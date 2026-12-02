#pragma once

#include "npch.h"

struct MainData;
struct MainAsset;

class MainSys : public GameSys<MainData, MainAsset>
{
public:
	void LinkCallbacks() override;
	void PostStart() override;
};
