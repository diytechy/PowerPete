#pragma once

void WaitForPlayer(void);

Byte NearestPageColor(int red, int green, int blue);
Handle LoadPictureKeepingPageColors(const char* path, GamePalette* colors, int* width, int* height);
