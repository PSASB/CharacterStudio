#pragma once

#include <string>

namespace cs {

std::string OpenCharacterFileDialog(void* hwnd);
std::string OpenBvhFileDialog(void* hwnd);
std::string SaveGlbFileDialog(void* hwnd);
std::string SaveMmdbFileDialog(void* hwnd);
std::string SaveProjectFileDialog(void* hwnd);
std::string OpenProjectFileDialog(void* hwnd);

} // namespace cs
