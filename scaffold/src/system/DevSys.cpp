#include "npch.h"
#include "DevSys.h"
#include <imgui/imgui.h>
#include <SandCastle/Tools/SpriteExport.h>

void DevSys::OnImGui()
{
	ImGui::Begin("dev");
	if (ImGui::BeginTabBar("DevTabs"))
	{
		SpriteTab();
		ExportTab();
		ImGui::EndTabBar();
	}
	ImGui::End();
}

void DevSys::SpriteTab()
{
	if (!ImGui::BeginTabItem("sprite"))
		return;
	ShowSpriteExport();
	ImGui::EndTabItem();
}
