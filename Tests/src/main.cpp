#include "SpriteExportTool.h"
#include "Launch.h"
#include "DrawSprite.h"
#include "DrawAnimation.h"
#include "BasicInputs.h"
#include "Rotation.h"
#include "WindowEvents.h"
#include "Serialization.h"
#include "Benchmark1.h"
#include "Benchmark2.h"
#include "Delegates.h"
#include "Signals.h"
#include "FontTest.h"
#include "LayerTest.h"
#include "PixPerfectGame.h"
#include "SubTexture.h"
#include "FrameTest.h"
#include "DepthBlendTest.h"
#include "UiPosTest.h"
#include "UiTest2.h"
#include "RateTest.h"
#include "SoundTest.h"
#include "MaskTest.h"
#include "PhysicsTest.h"
#include "PhysicsPlayground.h"
#include "PhysicsBench.h"
#include "PoolWarmTest.h"
#include "JobsTest.h"
#include "EcsChecksTest.h"
#include "ComputeTest.h"

using namespace SandCastle;

int main()
{
	//SpriteExportTool();
	//Launch();
	//DrawSprite();
	//DrawAnimation();
	//BasicInputs();
	//Rotation();
	//WindowEvents();
	//Serialization();
	//Benchmark1();
	Benchmark2(); //~190 -> 210
	//Delegates();
	//Signals();
	//FontTest();
	//LayerTest();
	//PixPerfectGame();
	//SubTexture();
	//FrameTest();
	//DepthBlendTest();
	//UiTest();
	//UiTest2();
	//RateTest();
	//SoundTest();
	//MaskTest();
	//PhysicsTest(); //headless assertions
	//PhysicsPlayground(); //interactive visual test
	//PhysicsBench(); //performance / limitations stress test
	//PoolWarmTest(); //headless assertions
	//JobsTest(); //headless assertions
	//EcsChecksTest(); //headless assertions (Debug or Release: SC_ECS_CHECKS)
	//ComputeTest(); //windowed, closes by itself: GPU compute dispatch, uploads, tagged readbacks (#52)
}
