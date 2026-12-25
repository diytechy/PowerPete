/****************************/
/*     PICTURE ROUTINES     */
/* (c)1993 Pangea Software  */
/* By Brian Greenstone      */
/****************************/


/***************/
/* EXTERNALS   */
/***************/
#include "myglobals.h"
#include "window.h"
#include "picture.h"
#include "misc.h"
#include "externs.h"
#include "tga.h"
#include "coop.h"
#include "coopmenu.h"

/****************************/
/*    CONSTANTS             */
/****************************/

/**********************/
/*     VARIABLES      */
/**********************/

/************************ LOAD BACKGROUND *****************/

void LoadBackground(const char* fileName)
{
	LoadImage(fileName, LOADIMAGE_BACKGROUND);
}

/************************ LOAD IMAGE *****************/
//
// showMode determines how the IMAGE is to be displayed:
//

void LoadImage(const char* fileName, short showMode)
{
	const bool		getPalette = true;
	int				width;
	int				height;
	uint8_t*		destPtr;
	int				destRowBytes;
	const uint8_t*	srcPtr;

				/* LOAD TGA FILE */

	Handle imageHandle = LoadTGA(fileName, getPalette, &width, &height);
	GAME_ASSERT_MESSAGE(imageHandle, fileName);			// load & unpack image file

	GAME_ASSERT(width <= VISIBLE_WIDTH);				// image must fit on screen
	GAME_ASSERT(height <= VISIBLE_HEIGHT);

				/* GET DESTINATION POINTER */

	if (showMode & LOADIMAGE_BACKGROUND)
	{
		destPtr = (uint8_t*) *gBackgroundHandle;
		destPtr += OFFSCREEN_WINDOW_TOP*OFFSCREEN_WIDTH;
		destPtr += OFFSCREEN_WINDOW_LEFT;
		destRowBytes = OFFSCREEN_WIDTH;
		EraseBackgroundBuffer();
	}
	else
	{
		destPtr = gIndexedFramebuffer;
		destRowBytes = VISIBLE_WIDTH;
	}

				/* OFFSET DESTINATION POINTER */

	// offset X
	destPtr += (VISIBLE_WIDTH - width) / 2;

	// offset Y
	if (showMode & LOADIMAGE_ALIGNBOTTOM)
		destPtr += destRowBytes * (VISIBLE_HEIGHT - height);
	else
		destPtr += destRowBytes * ((VISIBLE_HEIGHT - height) / 2);

				/* DUMP PIXEL IMAGE INTO BUFFER */

	srcPtr = (const uint8_t*) *imageHandle;

	for (int y = 0; y < height; y++)
	{
		SDL_memcpy(destPtr, srcPtr, width);
		destPtr += destRowBytes;
		srcPtr += width;
	}

	DisposeHandle(imageHandle);					// nuke image data

						/* LETS SEE IT */

	if (showMode & LOADIMAGE_FADEIN)
		FadeInGameCLUT();
	else
		PresentIndexedFramebuffer();
}



/********************** WIDEN BORDER *****************************/
//
// The picture of the wide status bar is 832 pixels wide. On a wider screen its two ends move out,
// and a plain piece of its stone, mirrored again and again, fills the gaps.
//

static void WidenBorder(void)
{
	enum { kWidth = 832, kHeight = 64, kEnd = 16, kPlain = 80 };	// the plain stone begins behind each end
	uint8_t bar[kWidth];
	const int gap = (VISIBLE_WIDTH - kWidth) / 2;

	if (gap <= 0)
		return;

	for (int y = VISIBLE_HEIGHT - kHeight; y < VISIBLE_HEIGHT; y++)
	{
		uint8_t* row = gScreenLookUpTable[y];
		SDL_memcpy(bar, row + gap, kWidth);

		for (int x = 0; x < kEnd + gap; x++)
		{
			int from = x;

			if (x >= kEnd)
			{
				from = (kEnd + gap - 1 - x) % (2 * kPlain);
				from = kEnd + (from < kPlain ? from : 2 * kPlain - 1 - from);
			}

			row[x] = bar[from];
			row[VISIBLE_WIDTH - 1 - x] = bar[kWidth - 1 - from];
		}
	}
}

/********************** LOAD BORDER IMAGE *****************************/

void LoadBorderImage(void)
{
					/* OPEN THE FILE */

	const char* path;
	short flags = 0;

	switch (gGamePrefs.pfSize)
	{
	case PFSIZE_SMALL:
		path = ":Images:border.tga";
		break;
	case PFSIZE_MEDIUM:
		path = ":Images:border2.tga";
		flags |= LOADIMAGE_ALIGNBOTTOM;
		break;
	case PFSIZE_WIDE:
		path = ":Images:border832.tga";
		flags |= LOADIMAGE_ALIGNBOTTOM;
		break;
	default:
		GAME_ASSERT_MESSAGE(false, "Unknown pfSize!");
		return;
	}

	LoadImage(path, flags);

	if (gGamePrefs.pfSize == PFSIZE_WIDE)
		WidenBorder();

	if (gCoopEnabled) CoopKeepStone();
}

