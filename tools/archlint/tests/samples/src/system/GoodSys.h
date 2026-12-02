#pragma once
#include "npch.h"

struct GoodData;
struct GoodAsset;

// Passes every check: methods, a signal, constants, aliases, nested types with members.
class GoodSys : public GameSys<GoodData, GoodAsset>
{
public:
	void LinkCallbacks() override;
	void LoadAssets() override;

	Signal<int*> changedSig;                      // lifetime event: allowed on the system
	static constexpr int kMaxItems = 8;           // a constant, not state
	static const float kSpeed;
	using Id = int;
	enum class Mode { Idle, Busy };
	struct Pick
	{
		int index = 0;                            // members of a nested struct are fine
		float weight{ 1.f };
	};

	void Roll(int count, const std::vector<int>& forced = {}, Pick pick = { 0, 1.f }, int tries = 3);
	int Count() const { int total = 0; for (int i = 0; i < 3; ++i) { total += i; } return total; }
	std::function<void(int)> MakeHandler() const;

private:
	void OnEnterRun();
	void OnRunUpdate();
	void OnRunFixedUpdate();
	void OnRunLateUpdate();
	void LoadSprites();
};
