#pragma once

#include "npch.h"

// Dev tools window (ImGui, Debug and Release). One file per tab: DevSys<Tab>.cpp.
class DevSys : public System
{
public:
	void OnImGui() override;

private:
	// ── Sprite: DevSys.cpp ──
	void SpriteTab();

	// ── Export: DevSysExport.cpp ──
	void ExportTab();
	bool CreateDistrib();
};
