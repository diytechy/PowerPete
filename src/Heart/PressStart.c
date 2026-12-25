// The pages between two levels (the map and the picture of the scene) wait for the player.
// They say so: "press start or cross", in the game's own letters, at the bottom of the page.

#include "myglobals.h"
#include "externs.h"
#include "font.h"
#include "input.h"
#include "io.h"
#include "main.h"
#include "misc.h"
#include "object.h"
#include "objecttypes.h"
#include "pagecontrols.h"
#include "pressstart.h"
#include "renderdrivers.h"
#include "shape.h"
#include "sound2.h"
#include "tga.h"
#include "window.h"

enum
{
	kSignHeight		= 28,
	kSignBottom		= 10,			// above the bottom of the 640x480 page
	kSignMargin		= 12,
	kTextLength		= 64,
	kBlinkOn		= 50,			// ticks out of kBlinkPeriod
	kBlinkPeriod	= 70,
	kNoMusicTicks	= 60*5,
};

static struct
{
	Byte	letterColors[256];		// the letters are drawn in the colors most pages share; this finds them in the page's own
	Byte	shadeColors[256];		// the page behind the letters, darker
	Byte	picture[kSignHeight][640];
	char	text[kTextLength];
	int		left, top, width;
} gSign;

/********************** WHAT TO PRESS **********************/
//
// Both the start button and the bottom one of the four go on. The bottom one is called what the controller calls it.
//

static void ComposeText(void)
{
	const char* south = NULL;

	if (!gSDLGamepad)
	{
#ifdef __EMSCRIPTEN__
		gSign.text[0] = '\0';				// a tablet has no such key: the page's own buttons are in sight there
#else
		SDL_strlcpy(gSign.text, "press space", sizeof(gSign.text));
#endif
		return;
	}

	switch (SDL_GetGamepadButtonLabel(gSDLGamepad, SDL_GAMEPAD_BUTTON_SOUTH))
	{
		case SDL_GAMEPAD_BUTTON_LABEL_CROSS:	south = "cross";	break;
		case SDL_GAMEPAD_BUTTON_LABEL_A:		south = "a";		break;
		case SDL_GAMEPAD_BUTTON_LABEL_B:		south = "b";		break;
		default:								break;
	}

	if (south)
		SDL_snprintf(gSign.text, sizeof(gSign.text), "press start or %s", south);
	else
		SDL_strlcpy(gSign.text, "press start", sizeof(gSign.text));
}

/********************** COLORS **********************/

Byte NearestPageColor(int red, int green, int blue)
{
	long best = -1;
	Byte found = 0;

	for (int i = 0; i < 256; i++)
	{
		RGBColor c = gGamePalette.baseColors[i];
		long r = (c.red >> 8) - red;
		long g = (c.green >> 8) - green;
		long b = (c.blue >> 8) - blue;
		long distance = 2*r*r + 4*g*g + 3*b*b;

		if (best < 0 || distance < best)
		{
			best = distance;
			found = i;
		}
	}

	return found;
}

// Another picture with its colors; the page keeps its own.
Handle LoadPictureKeepingPageColors(const char* path, GamePalette* colors, int* width, int* height)
{
	static GamePalette page;

	SDL_memcpy(&page, &gGamePalette, sizeof(page));
	Handle picture = LoadTGA(path, true, width, height);
	GAME_ASSERT_MESSAGE(picture, path);
	SDL_memcpy(colors, &gGamePalette, sizeof(page));
	SDL_memcpy(&gGamePalette, &page, sizeof(page));

	return picture;
}

static void MatchColors(void)
{
	static GamePalette shared;
	int width, height;

	DisposeHandle(LoadPictureKeepingPageColors(":Images:scores.tga", &shared, &width, &height));	// only for its colors

	for (int i = 0; i < 256; i++)
	{
		RGBColor c = shared.baseColors[i];
		gSign.letterColors[i] = NearestPageColor(c.red >> 8, c.green >> 8, c.blue >> 8);

		c = gGamePalette.baseColors[i];
		gSign.shadeColors[i] = NearestPageColor((c.red >> 8) / 4, (c.green >> 8) / 4, (c.blue >> 8) / 4);
	}
}

/********************** DRAW **********************/

static void DrawLetters(void)
{
	int x = gSign.left + kSignMargin;
	int y = gSign.top + 5;

	for (const char* c = gSign.text; *c; c++)
	{
		int letter = ASCIIToBigFont(*c);			// 0: a space

		if (letter != 0)
		{
			const uint8_t* pixels;
			const uint8_t* mask;
			const FrameHeader* fh = GetFrameHeader(GroupNum_BigFont, ObjType_BigFont, letter - 1, &pixels, &mask);

			for (int row = 0; row < fh->height; row++)
			for (int col = 0; col < fh->width; col++)
			{
				int destY = y + 9 + fh->y + row;
				int destX = x + col;

				if (!mask[row * fh->width + col]
					&& destY >= gSign.top && destY < gSign.top + kSignHeight
					&& destX >= gSign.left && destX < gSign.left + gSign.width)
				{
					gScreenLookUpTable[destY][destX] = gSign.letterColors[pixels[row * fh->width + col]];
				}
			}
		}

		x += BigFontWidth(*c);
	}
}

static void DrawSign(bool visible)
{
	for (int row = 0; row < kSignHeight; row++)
	{
		uint8_t* dest = gScreenLookUpTable[gSign.top + row] + gSign.left;

		for (int col = 0; col < gSign.width; col++)
			dest[col] = visible ? gSign.shadeColors[gSign.picture[row][col]] : gSign.picture[row][col];
	}

	if (visible)
		DrawLetters();
}

static void MakeSign(void)
{
	LoadShapeTable(":Shapes:highscore.shapes", GROUP_WIN);
	MatchColors();

	gSign.width = 2 * kSignMargin;
	for (const char* c = gSign.text; *c; c++)
		gSign.width += BigFontWidth(*c);

	gSign.width = SDL_min(gSign.width, 640);
	gSign.left = (VISIBLE_WIDTH - gSign.width) / 2;
	gSign.top = (VISIBLE_HEIGHT + 480) / 2 - kSignBottom - kSignHeight;

	for (int row = 0; row < kSignHeight; row++)
		SDL_memcpy(gSign.picture[row], gScreenLookUpTable[gSign.top + row] + gSign.left, gSign.width);
}

/********************** WAIT FOR PLAYER **********************/
//
// Like WaitWhileMusic: until the music has ended (with the music off: a few seconds) or the player goes on.
//

void WaitForPlayer(void)
{
	ComposeText();

	if (!gSign.text[0])
	{
		WaitWhileMusic();
		return;
	}

	MakeSign();

	for (int tick = 0; !gAbortDemoFlag; tick++)
	{
		RegulateSpeed2(1);
		EraseObjects();
		MoveObjects();
		DrawObjects();
		DumpUpdateRegions_DontPresentFramebuffer();
		DrawPageControls();
		DrawSign(tick % kBlinkPeriod < kBlinkOn);
		PresentIndexedFramebuffer();
		ReadKeyboard();

		if (UserWantsOut())
			break;

		DoSoundMaintenance(true);						// (must be after readkeyboard)

		if (gGamePrefs.music ? !IsMusicPlaying() : tick >= kNoMusicTicks)
			break;
	}

	ZapShapeTable(GROUP_WIN);
}
