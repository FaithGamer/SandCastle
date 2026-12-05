#pragma once
#include "SandCastle/Core/Vec.h"
#include <atomic>
#include <mutex>
#include <SDL3/SDL.h>


namespace SandCastle
{
	class ImGuiLoader
	{
	public:
		static void BeginImGui();
		static bool Events(SDL_Event& event);
		static void EndImGui(Vec2u windowSize);
		static void LoadImGui(SDL_Window* sdlWindow, SDL_GLContext sdlGlContext, bool lightTheme = false);
		static void ExitImGui();
		static std::atomic<bool> enabled;
		static std::mutex mutex;

		/// @brief Store ImGui's want-capture flags for the main thread. BeginImGui calls it on the
		/// render thread after each ImGui::NewFrame; tests may call it to fake a capture.
		static void PublishCapture(bool mouse, bool keyboard);
		/// @brief Main-thread safe: ImGui wanted the mouse (io.WantCaptureMouse) on its last frame.
		/// False while ImGui is off (F10).
		static bool WantsMouse();
		/// @brief Main-thread safe: ImGui wanted the keyboard (io.WantCaptureKeyboard) on its last frame.
		/// False while ImGui is off (F10).
		static bool WantsKeyboard();
	private:
		static std::atomic<bool> s_wantMouse;
		static std::atomic<bool> s_wantKeyboard;
	};
}