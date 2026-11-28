#pragma once

#include <string>

// 把 glReadPixels 得到的 RGB8（原点在左下）写成 PNG（原点在左上）。
bool writePngRGB(const std::string& path, const unsigned char* bottomUpRGB, int w, int h);
