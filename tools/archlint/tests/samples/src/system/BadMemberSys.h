#pragma once
#include "npch.h"

struct BadMemberData;
struct BadMemberAsset;

class BadMemberSys : public GameSys<BadMemberData, BadMemberAsset>
{
public:
	void LinkCallbacks() override;

private:
	int counter = 0;
	Sprite* icon;
	std::vector<Vec2f> points{ {0.f, 0.f} };
	static bool s_ready;
};
