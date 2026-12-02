#pragma once

// Shared by SettingSys.cpp and SettingSysUi.cpp only.

// The FPS caps the +/- buttons step through; 0 = unlimited.
inline constexpr int kFpsPresets[] = { 30, 60, 120, 144, 240, 0 };
inline constexpr int kFpsPresetCount = sizeof(kFpsPresets) / sizeof(kFpsPresets[0]);

// Index of `cap` in kFpsPresets, 0 when it isn't one.
inline int FpsPresetIndex(int cap)
{
	for (int i = 0; i < kFpsPresetCount; i++)
		if (kFpsPresets[i] == cap)
			return i;
	return 0;
}
