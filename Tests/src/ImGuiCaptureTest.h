#pragma once

#include <SandCastle/SandCastle.h>
#include <SandCastle/Internal/ImGuiLoader.h>

// Item #42: InputMaps skip presses ImGui wants (InputMap::SetPassThroughImGui).
// Runs headless: no Engine::Init, no window. The ImGui want-capture flags are faked with
// ImGuiLoader::PublishCapture, and SDL events are fed straight to InputMap::OnEvent.
// Debug or Release only (the gate is compiled in with SC_IMGUI). See logfile.txt for PASS/FAIL.

namespace ImGuiCaptureTests
{
	static int passed = 0;
	static int failed = 0;
	static int presses = 0;
	static int releases = 0;

	inline void Check(bool condition, const char* name)
	{
		if (condition)
		{
			passed++;
			LOG_INFO("PASS: {0}", name);
		}
		else
		{
			failed++;
			LOG_ERROR("FAIL: {0}", name);
		}
	}

	inline void OnButton(SandCastle::InputSignal* signal)
	{
		if (signal->GetBool())
			presses++;
		else
			releases++;
	}

	inline void Reset()
	{
		presses = 0;
		releases = 0;
	}

	inline SDL_Event KeyEvent(SDL_EventType type, SDL_Scancode code, bool repeat = false)
	{
		SDL_Event e{};
		e.type = type;
		e.key.scancode = code;
		e.key.repeat = repeat;
		return e;
	}

	inline SDL_Event MouseEvent(SDL_EventType type, Uint8 button)
	{
		SDL_Event e{};
		e.type = type;
		e.button.button = button;
		return e;
	}
}

inline void ImGuiCaptureTest()
{
	using namespace SandCastle;
	using namespace ImGuiCaptureTests;

	InputMap map("imgui_capture_test");
	auto key = map.CreateButtonInput("key");
	key->BindKey(Key::Scancode::E);
	key->SetSignalOnPress(true);
	key->SetSignalOnRelease(true);
	key->signal.Listen(&OnButton);
	auto click = map.CreateButtonInput("click");
	click->BindMouse(Mouse::Button::Left);
	click->SetSignalOnPress(true);
	click->SetSignalOnRelease(true);
	click->signal.Listen(&OnButton);

	const SDL_Event keyDown = KeyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_E);
	const SDL_Event keyRepeat = KeyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_E, true);
	const SDL_Event keyUp = KeyEvent(SDL_EVENT_KEY_UP, SDL_SCANCODE_E);
	const SDL_Event mouseDown = MouseEvent(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT);
	const SDL_Event mouseUp = MouseEvent(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT);

	Check(!map.IsPassThroughImGui(), "maps skip what ImGui wants by default");

	// Nothing captured: everything gets through.
	ImGuiLoader::PublishCapture(false, false);
	Reset();
	map.OnEvent(keyDown); map.OnEvent(keyUp); map.OnEvent(mouseDown); map.OnEvent(mouseUp);
	Check(presses == 2 && releases == 2, "no capture: presses and releases get through");

	// Keyboard captured: the press and its release are both skipped.
	ImGuiLoader::PublishCapture(false, true);
	Check(Inputs::ImGuiCapturesKeyboard() && !Inputs::ImGuiCapturesMouse(), "Inputs reads the published flags");
	Reset();
	map.OnEvent(keyDown); map.OnEvent(keyRepeat); map.OnEvent(keyUp);
	Check(presses == 0 && releases == 0, "keyboard captured: key press, repeat and its release skipped");
	// ... and its release stays skipped if the capture ended while held.
	Reset();
	map.OnEvent(keyDown);
	ImGuiLoader::PublishCapture(false, false);
	map.OnEvent(keyRepeat); map.OnEvent(keyUp);
	Check(presses == 0 && releases == 0, "a press ImGui took keeps its repeats and release, after the capture ends");
	// Mouse is not affected by a keyboard capture.
	ImGuiLoader::PublishCapture(false, true);
	Reset();
	map.OnEvent(mouseDown); map.OnEvent(mouseUp);
	Check(presses == 1 && releases == 1, "keyboard capture leaves the mouse alone");

	// A key held before the capture: its release gets through (nothing sticks down).
	ImGuiLoader::PublishCapture(false, false);
	Reset();
	map.OnEvent(keyDown);
	ImGuiLoader::PublishCapture(false, true);
	map.OnEvent(keyRepeat); map.OnEvent(keyUp);
	Check(presses == 1 && releases == 1, "a key held before the capture is released");
	// The next fresh press is judged on its own.
	ImGuiLoader::PublishCapture(false, false);
	Reset();
	map.OnEvent(keyDown); map.OnEvent(keyUp);
	Check(presses == 1 && releases == 1, "after the capture, keys work again");

	// Mouse captured: the click and its release are skipped, even if the release lands outside.
	ImGuiLoader::PublishCapture(true, false);
	Reset();
	map.OnEvent(mouseDown);
	ImGuiLoader::PublishCapture(false, false);
	map.OnEvent(mouseUp);
	Check(presses == 0 && releases == 0, "mouse captured: click and its release skipped");
	// A button held before the cursor went over ImGui: its release gets through.
	Reset();
	map.OnEvent(mouseDown);
	ImGuiLoader::PublishCapture(true, false);
	map.OnEvent(mouseUp);
	Check(presses == 1 && releases == 1, "a button held before the capture is released");

	// Pass-through maps get everything.
	map.SetPassThroughImGui(true);
	ImGuiLoader::PublishCapture(true, true);
	Reset();
	map.OnEvent(keyDown); map.OnEvent(keyUp); map.OnEvent(mouseDown); map.OnEvent(mouseUp);
	Check(presses == 2 && releases == 2, "pass-through map gets presses ImGui wants");
	map.SetPassThroughImGui(false);

	// ImGui off (F10): nothing is captured.
	ImGuiLoader::enabled = false;
	Check(!Inputs::ImGuiCapturesMouse() && !Inputs::ImGuiCapturesKeyboard(), "ImGui off: no capture");
	Reset();
	map.OnEvent(keyDown); map.OnEvent(keyUp); map.OnEvent(mouseDown); map.OnEvent(mouseUp);
	Check(presses == 2 && releases == 2, "ImGui off: everything gets through");
	ImGuiLoader::enabled = true;
	ImGuiLoader::PublishCapture(false, false);

	// #50: the Ui's own switch (the click gate itself needs a window: see qa.md for the by-hand steps).
	Check(!Ui::IsPassThroughImGui(), "Ui skips clicks ImGui wants by default");
	Ui::SetPassThroughImGui(true);
	Check(Ui::IsPassThroughImGui(), "Ui pass-through switch");
	Ui::SetPassThroughImGui(false);

	if (failed == 0)
		LOG_INFO("ImGuiCaptureTest: all {0} checks passed", passed);
	else
		LOG_ERROR("ImGuiCaptureTest: {0} failed, {1} passed", failed, passed);
}
