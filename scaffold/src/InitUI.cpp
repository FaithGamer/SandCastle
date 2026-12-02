#include "npch.h"
#include "InitUI.h"

void InitUI()
{
	//fonts
	Ui::MakeFont("Silver.ttf", "p", 19, 1.f, .7f, Assets::GetAvailableLangs());
	Ui::MakeFont("Silver.ttf", "po", 19, 1.f, .7f, Assets::GetAvailableLangs(), 1, Color::Black);
	Ui::MakeFont("6px-Normal.ttf", "small", 8, 1.f, 1.f, Assets::GetAvailableLangs());

	auto writer = Ui::GetWriter();
	writer->SetLineAdjustement(0.3f);

	//frames
	Ui::MakeFrameTemplate("frame_black.png");
	Ui::MakeFrameTemplate("btn_blue_idle.png");
	Ui::MakeFrameTemplate("btn_blue_hover.png");
	Ui::MakeFrameTemplate("btn_blue_pressed.png");
	Ui::MakeFrameTemplate("btn_red_idle.png");
	Ui::MakeFrameTemplate("btn_red_hover.png");
	Ui::MakeFrameTemplate("btn_red_pressed.png");
	Ui::MakeFrameTemplate("btn_green_idle.png");
	Ui::MakeFrameTemplate("btn_green_hover.png");
	Ui::MakeFrameTemplate("btn_green_pressed.png");
	Ui::MakeFrameTemplate("btn_disabled.png");

	//button contexts
	Ui::SetButtonFont("p");
	Ui::SetButtonPadding(Vec2f(16.f, 6.f));
	Ui::SetButtonTextColor(Color::White);
	Ui::SetButtonFrame("btn_blue_idle.png");
	Ui::SetButtonFrameHover("btn_blue_hover.png");
	Ui::SetButtonFramePressed("btn_blue_pressed.png");
	Ui::SetButtonFrameDisabled("btn_disabled.png");
	Ui::SnapshotBtnContext("blue");
	Ui::SetButtonFrame("btn_red_idle.png");
	Ui::SetButtonFrameHover("btn_red_hover.png");
	Ui::SetButtonFramePressed("btn_red_pressed.png");
	Ui::SnapshotBtnContext("red");
	Ui::SetButtonFrame("btn_green_idle.png");
	Ui::SetButtonFrameHover("btn_green_hover.png");
	Ui::SetButtonFramePressed("btn_green_pressed.png");
	Ui::SnapshotBtnContext("green");

	//default canvas context
	Ui::SetCanvasPadding(4);
	Ui::SetSpacing(4);
	Ui::SetRootAnchor(CanvasAnchor::MiddleCenter);
	Ui::SetCanvasLayoutDir(LayoutDir::TopDown);
	Ui::SetTextFont("p");
	Ui::SetCanvasFrame("frame_black.png");
	Ui::SetCheckboxSprites("checkbox.png");
	Ui::SnapshotContext("default");
}
