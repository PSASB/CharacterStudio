#pragma once

#include <string>

namespace cs {

std::string OpenCharacterFileDialog(void* hwnd);
std::string SaveProjectFileDialog(void* hwnd);
std::string OpenProjectFileDialog(void* hwnd);

} // namespace cs
