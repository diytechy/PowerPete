// On a screen wider than the painted pages (the map and the picture of the scene), the two empty strips beside them
// become walls of the status bar's stone, with what the buttons do: red words above dark wells, as in the bar itself.
// The names are those of the player's own settings, as the controller has them printed on it.

#include "myglobals.h"
#include "coop.h"
#include "coopcontrols.h"
#include "externs.h"
#include "font.h"
#include "input.h"
#include "misc.h"
#include "objecttypes.h"
#include "pagecontrols.h"
#include "pressstart.h"
#include "shape.h"
#include "window.h"

enum
{
	kPageWidth		= 640,
	kStripHeight	= 480,
	kMaxStrip		= 256,			// (1152 - 640) / 2, the widest playfield there is
	kMinStrip		= 88,			// room for a word of the settings

	kStoneX			= 251,			// a piece of the status bar's picture without words or wells,
	kStoneY			= 12,			// and of even brightness
	kStoneWidth		= 92,
	kStoneHeight	= 30,

	kLineHeight		= 24,
	kWellHeight		= 26,
	kRowHeight		= kLineHeight + 3 + kWellHeight,
	kMaxWell		= 186,			// "l stick  d-pad"

	kMaxRows		= 6,
	kMaxNames		= 4,			// go up, down, left and right may each have a button of their own
	kNameLength		= 16,
};

// The four symbols of a PlayStation controller, as letters
enum { kCross = 1, kCircle, kSquare, kTriangle, kSymbolWidth = 18 };

enum { kInkOwn, kInkWhite, kInkPlayer1, kInkPlayer2, NUM_INKS };
enum { kStonePlain, kStoneDark, kStoneBright, NUM_STONE_SHADES };

typedef struct
{
	const char*	caption;
	char		names[2][kMaxNames][kNameLength];	// what is bound first, and what is bound second
} ControlRow;

typedef struct
{
	const char*	title;								// NULL: none
	int			ink;
	int			numRows;
	ControlRow	rows[kMaxRows];
} ControlList;

static Byte	gStrips[2][kStripHeight][kMaxStrip];
static int	gStripWidth = 0;						// 0: the page has no strips
static Byte	gInks[NUM_INKS][256], gSolid[NUM_INKS], gStone[NUM_STONE_SHADES][256], gSymbols[5], gBlack;

/********************** NAMES OF THE BUTTONS **********************/

static void AddName(ControlRow* row, int which, const char* name)
{
	for (int i = 0; i < kMaxNames; i++)
	{
		char* slot = row->names[which][i];

		if (SDL_strcmp(slot, name) == 0)			// all four directions of a stick are one stick
			return;

		if (!slot[0])
		{
			SDL_strlcpy(slot, name, kNameLength);
			return;
		}
	}
}

static bool IsSony(SDL_GamepadType type)
{
	return type == SDL_GAMEPAD_TYPE_PS3 || type == SDL_GAMEPAD_TYPE_PS4 || type == SDL_GAMEPAD_TYPE_PS5;
}

static const char* PadButtonName(SDL_Gamepad* pad, int button)
{
	static const char symbols[][2] = { {kCross}, {kCircle}, {kSquare}, {kTriangle} };
	const SDL_GamepadType type = SDL_GetGamepadType(pad);
	const bool sony = IsSony(type);

	switch (SDL_GetGamepadButtonLabel(pad, button))
	{
		case SDL_GAMEPAD_BUTTON_LABEL_A:		return "a";
		case SDL_GAMEPAD_BUTTON_LABEL_B:		return "b";
		case SDL_GAMEPAD_BUTTON_LABEL_X:		return "x";
		case SDL_GAMEPAD_BUTTON_LABEL_Y:		return "y";
		case SDL_GAMEPAD_BUTTON_LABEL_CROSS:	return symbols[0];
		case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:	return symbols[1];
		case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:	return symbols[2];
		case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE:	return symbols[3];
		default:								break;
	}

	switch (button)
	{
		case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:	return sony ? "l1" : "lb";
		case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:	return sony ? "r1" : "rb";
		case SDL_GAMEPAD_BUTTON_LEFT_STICK:		return "l3";
		case SDL_GAMEPAD_BUTTON_RIGHT_STICK:	return "r3";
		case SDL_GAMEPAD_BUTTON_DPAD_UP:
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:		return "d-pad";
		case SDL_GAMEPAD_BUTTON_BACK:			return type == SDL_GAMEPAD_TYPE_PS3 ? "select" : type == SDL_GAMEPAD_TYPE_PS5 ? "create" : sony ? "share" : "back";
		case SDL_GAMEPAD_BUTTON_START:			return sony && type != SDL_GAMEPAD_TYPE_PS3 ? "options" : "start";
		default:								return "";
	}
}

static const char* PadAxisName(SDL_Gamepad* pad, int axis)
{
	const bool sony = IsSony(SDL_GetGamepadType(pad));

	switch (axis)
	{
		case SDL_GAMEPAD_AXIS_LEFTX:
		case SDL_GAMEPAD_AXIS_LEFTY:			return "l stick";
		case SDL_GAMEPAD_AXIS_RIGHTX:
		case SDL_GAMEPAD_AXIS_RIGHTY:			return "r stick";
		case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:		return sony ? "l2" : "lt";
		case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:	return sony ? "r2" : "rt";
		default:								return "";
	}
}

static const char* KeyName(int scancode)
{
	static char name[kNameLength];
	const char* full;

	switch (scancode)
	{
		case 0:							return "";
		case SDL_SCANCODE_UP:
		case SDL_SCANCODE_DOWN:
		case SDL_SCANCODE_LEFT:
		case SDL_SCANCODE_RIGHT:		return "arrows";
		case SDL_SCANCODE_ESCAPE:		return "esc";
		case SDL_SCANCODE_LSHIFT:		return "l shift";
		case SDL_SCANCODE_RSHIFT:		return "r shift";
		case SDL_SCANCODE_LCTRL:		return "l ctrl";
		case SDL_SCANCODE_RCTRL:		return "r ctrl";
		case SDL_SCANCODE_LALT:			return "l alt";
		case SDL_SCANCODE_RALT:			return "r alt";
		default:						break;
	}

	full = SDL_GetKeyName(SDL_GetKeyFromScancode(scancode, SDL_KMOD_NONE, false));	// as the player's keyboard has it
	int length = 0;

	for (; *full && length < kNameLength-1; full++)
	{
		const char c = SDL_tolower((unsigned char) *full);
		if (c != '-' && c != ' ' && !ASCIIToBigFont(c))		// the game's letters have no such sign
			return "";
		name[length++] = c;
	}

	name[length] = '\0';
	return name;
}

static void AddNeed(ControlRow* row, int need)
{
	const KeyBinding* binding = &gGamePrefs.keys[need];

	for (int i = 0; i < 2; i++)
	{
		const char* name = "";

		if (!gSDLGamepad)
			name = i < KEYBINDING_MAX_KEYS ? KeyName(binding->key[i]) : "";
		else if (i < KEYBINDING_MAX_GAMEPAD_BUTTONS && binding->gamepad[i].type == kButton)
			name = PadButtonName(gSDLGamepad, binding->gamepad[i].id);
		else if (i < KEYBINDING_MAX_GAMEPAD_BUTTONS && binding->gamepad[i].type != kUnbound)
			name = PadAxisName(gSDLGamepad, binding->gamepad[i].id);

		if (name[0])
			AddName(row, i, name);
	}
}

// Most play with the stick, and in a narrow strip only one of the two has room.
static void StickFirst(ControlRow* row)
{
	char first[kMaxNames][kNameLength];

	if (SDL_strcmp(row->names[1][0], "l stick") != 0)
		return;

	SDL_memcpy(first, row->names[0], sizeof(first));
	SDL_memcpy(row->names[0], row->names[1], sizeof(first));
	SDL_memcpy(row->names[1], first, sizeof(first));
}

/********************** WHAT IS LISTED **********************/

static ControlRow* AddRow(ControlList* list, const char* caption)
{
	ControlRow* row = &list->rows[list->numRows++];
	row->caption = caption;
	return row;
}

// Two players: each has a side, with a title in the player's color.
static void AddCoopAction(ControlRow* row, int player, int action)
{
	static const struct { const char* name; const char* shown; } kShort[] =
	{
		{"cross", "\1"}, {"circle", "\2"}, {"square", "\3"}, {"triangle", "\4"},
		{"d-pad up", "d-pad"}, {"d-pad down", "d-pad"}, {"d-pad left", "d-pad"}, {"d-pad right", "d-pad"},
		{"stick up", "l stick"}, {"stick down", "l stick"}, {"stick left", "l stick"}, {"stick right", "l stick"},
		{"r stick up", "r stick"}, {"r stick down", "r stick"}, {"r stick left", "r stick"}, {"r stick right", "r stick"},
	};

	for (int i = 0; i < 2; i++)
	{
		char name[32];
		const char* shown = name;

		if (!gCoopProfiles[player].binding[action][i].type)
			continue;

		CoopButtonName(player, gCoopProfiles[player].binding[action][i], name, sizeof(name));

		for (size_t k = 0; k < SDL_arraysize(kShort); k++)
			if (SDL_strcmp(name, kShort[k].name) == 0)
				shown = kShort[k].shown;

		AddName(row, i, shown);
	}
}

static void ListCoopControls(int player, ControlList* list)
{
	static const struct { const char* caption; int first, last; } kRows[kMaxRows] =
	{
		{"move",	COOP_MOVE_UP,	COOP_MOVE_RIGHT},
		{"aim",		COOP_AIM_UP,	COOP_AIM_RIGHT},
		{"shoot",	COOP_SHOOT,		COOP_SHOOT},
		{"weapon",	COOP_PREV,		COOP_NEXT},
		{"radar",	COOP_RADAR,		COOP_RADAR},
		{"pause",	COOP_PAUSE,		COOP_PAUSE},
	};

	list->title = player == 0 ? "player 1" : "player 2";
	list->ink = player == 0 ? kInkPlayer1 : kInkPlayer2;

	for (int i = 0; i < kMaxRows; i++)
	{
		ControlRow* row = AddRow(list, kRows[i].caption);
		for (int action = kRows[i].first; action <= kRows[i].last; action++)
			AddCoopAction(row, player, action);
		StickFirst(row);
	}
}

static void ListControls(int side, ControlList* list)
{
	ControlRow* row;

	SDL_memset(list, 0, sizeof(*list));
	list->ink = kInkWhite;

	if (gCoopEnabled)
	{
		ListCoopControls(side, list);
		return;
	}

	if (side == 0)
	{
		row = AddRow(list, "move");
		AddNeed(row, kNeed_Up);
		AddNeed(row, kNeed_Down);
		AddNeed(row, kNeed_Left);
		AddNeed(row, kNeed_Right);
		StickFirst(row);

		if (gSDLGamepad)
			AddName(AddRow(list, "aim"), 0, "r stick");		// not in the settings: see GetRightStick8WayAim

		AddNeed(AddRow(list, "radar"), kNeed_Radar);
	}
	else
	{
		AddNeed(AddRow(list, "shoot"), kNeed_Attack);

		row = AddRow(list, "weapon");
		AddNeed(row, kNeed_PrevWeapon);
		AddNeed(row, kNeed_NextWeapon);

		AddNeed(AddRow(list, "pause"), kNeed_UIPause);
	}
}

/********************** COLORS **********************/
//
// Every page has colors of its own. The stone and the letters come from pictures with others, so each of their colors
// is looked up in the page's.
//

static void MatchStoneColors(const GamePalette* stone, const GamePalette* letters)
{
	static const Byte tints[NUM_INKS][3] = { {255,0,0}, {255,255,255}, {90,235,90}, {110,170,255} };

	for (int i = 0; i < 256; i++)
	{
		int r = stone->baseColors[i].red >> 8, g = stone->baseColors[i].green >> 8, b = stone->baseColors[i].blue >> 8;

		gStone[kStonePlain][i]	= NearestPageColor(r, g, b);
		gStone[kStoneDark][i]	= NearestPageColor(r*2/5, g*2/5, b*2/5);
		gStone[kStoneBright][i]	= NearestPageColor(SDL_min(255, r*3/2+50), SDL_min(255, g*3/2+50), SDL_min(255, b*3/2+50));

		r = letters->baseColors[i].red >> 8; g = letters->baseColors[i].green >> 8; b = letters->baseColors[i].blue >> 8;
		gInks[kInkOwn][i] = NearestPageColor(r, g, b);

		const int high = SDL_max(r, SDL_max(g, b)), low = SDL_min(r, SDL_min(g, b));
		for (int ink = kInkOwn+1; ink < NUM_INKS; ink++)		// the letters are red: their light and shade stay
			gInks[ink][i] = NearestPageColor(low + (high-low)*tints[ink][0]/255, low + (high-low)*tints[ink][1]/255, low + (high-low)*tints[ink][2]/255);
	}

	for (int ink = 0; ink < NUM_INKS; ink++)
		gSolid[ink] = NearestPageColor(tints[ink][0], tints[ink][1], tints[ink][2]);

	gSymbols[kCross]	= NearestPageColor(125, 160, 255);
	gSymbols[kCircle]	= NearestPageColor(255, 85, 85);
	gSymbols[kSquare]	= NearestPageColor(240, 130, 220);
	gSymbols[kTriangle]	= NearestPageColor(70, 220, 170);
	gBlack				= NearestPageColor(0, 0, 0);
}

/********************** LETTERS **********************/

static int LetterWidth(char c)
{
	return c <= kTriangle ? kSymbolWidth : BigFontWidth(c);
}

static int TextWidth(const char* text)
{
	int width = 0;
	for (; *text; text++)
		width += LetterWidth(*text);
	return width;
}

static bool InSymbol(int symbol, int x, int y)				// 15 x 15 pixels
{
	const int dx = x - 7, dy = y - 7, away = dx*dx + dy*dy;

	switch (symbol)
	{
		case kCross:	return SDL_abs(SDL_abs(dx) - SDL_abs(dy)) <= 1 && SDL_abs(dx) <= 6;
		case kCircle:	return away >= 5*5 && away <= 7*7+4;
		case kSquare:	return SDL_max(SDL_abs(dx), SDL_abs(dy)) == 6 || SDL_max(SDL_abs(dx), SDL_abs(dy)) == 5;
		default:		return y >= 1 && y <= 12 && SDL_abs(dx)*12 <= (y-1)*7+8 && (y >= 11 || SDL_abs(dx)*12 >= (y-1)*7-20);
	}
}

static void DrawOneLetter(Uint16* line, int lineWidth, int x, char c, int ink)
{
	const uint8_t* pixels;
	const uint8_t* mask;

	if (c <= kTriangle)
	{
		for (int row = 0; row < 15; row++)
		for (int col = 0; col < 15; col++)
			if (InSymbol(c, col, row) && x+1+col < lineWidth)
				line[(row+4) * lineWidth + x+1+col] = gSymbols[(int) c];
		return;
	}

	if (c == '-')											// the letters have none
	{
		for (int row = 10; row < 13; row++)
		for (int col = 3; col < 10 && x+col < lineWidth; col++)
			line[row * lineWidth + x+col] = gSolid[ink];
		return;
	}

	const int letter = ASCIIToBigFont(c);
	if (letter == 0)										// a space
		return;

	const FrameHeader* fh = GetFrameHeader(GroupNum_BigFont, ObjType_BigFont, letter - 1, &pixels, &mask);

	for (int row = 0; row < fh->height; row++)
	for (int col = 0; col < fh->width; col++)
	{
		const int y = 10 + fh->y + row;

		if (!mask[row * fh->width + col] && y >= 0 && y < kLineHeight && x+col < lineWidth)
			line[y * lineWidth + x+col] = gInks[ink][pixels[row * fh->width + col]];
	}
}

// In the middle of a place this wide. A text too wide for it is drawn narrower, never cut.
static void DrawLine(int side, int left, int top, int width, const char* text, int ink)
{
	static Uint16 line[kLineHeight * 512];
	enum { kNothing = 0xFFFF };
	const int textWidth = SDL_min(TextWidth(text), 512);
	const int shown = SDL_min(textWidth, width);

	if (textWidth <= 0)
		return;

	SDL_memset(line, 0xFF, sizeof(line));

	for (int x = 0; *text && x < textWidth; x += LetterWidth(*text), text++)
		DrawOneLetter(line, textWidth, x, *text, ink);

	left += (width - shown) / 2;

	for (int row = 0; row < kLineHeight; row++)
	for (int col = 0; col < shown; col++)
	{
		const Uint16 pixel = line[row * textWidth + col * textWidth / shown];
		if (pixel != kNothing && top+row >= 0 && top+row < kStripHeight)
			gStrips[side][top+row][left+col] = (Byte) pixel;
	}
}

/********************** STONE **********************/

static void LayStone(int side, int left, int top, int width, int height, const Handle stone, int stoneRowBytes, int shade)
{
	for (int y = SDL_max(0, top); y < SDL_min(kStripHeight, top + height); y++)
	for (int x = SDL_max(0, left); x < SDL_min(gStripWidth, left + width); x++)
	{
		// Each line is some line of the piece, begun somewhere: laid like tiles, the piece would show as a pattern.
		const Uint32 any = (Uint32) (y + side*kStripHeight + 1) * 2654435761u;
		const int v = (any >> 8) % kStoneHeight;
		int u = (x + (any >> 16) % (2*kStoneWidth)) % (2*kStoneWidth);
		u = u < kStoneWidth ? u : 2*kStoneWidth-1 - u;
		gStrips[side][y][x] = gStone[shade][((const Byte*) *stone)[(kStoneY+v) * stoneRowBytes + kStoneX+u]];
	}
}

/********************** ONE SIDE **********************/

// The buttons of a row in one line: both that do the same where there is room, else one of them. A line that would still
// be much too wide (two long keys) keeps its last name only: the one for the next weapon.
static void ChooseNames(const ControlRow* row, int width, char* text, size_t size)
{
	char both[2][kMaxNames * (kNameLength+2)] = {"", ""};
	const char* last[2] = {"", ""};

	for (int which = 0; which < 2; which++)
	for (int i = 0; i < kMaxNames && row->names[which][i][0]; i++)
	{
		if (i > 0)
			SDL_strlcat(both[which], "  ", sizeof(both[which]));
		last[which] = row->names[which][i];
		SDL_strlcat(both[which], last[which], sizeof(both[which]));
	}

	SDL_snprintf(text, size, "%s%s%s", both[0], both[0][0] && both[1][0] ? "  " : "", both[1]);
	if (TextWidth(text) <= width)
		return;

	const int one = !both[0][0] || (both[1][0] && TextWidth(both[0]) > width && TextWidth(both[1]) < TextWidth(both[0]));
	SDL_strlcpy(text, TextWidth(both[one])*3 > width*4 ? last[one] : both[one], size);
}

static void MakeSide(int side, const Handle stone, int stoneRowBytes)
{
	ControlList list;
	ListControls(side, &list);

	const int wellWidth = SDL_min(kMaxWell, gStripWidth - 10);
	const int left = (gStripWidth - wellWidth) / 2;
	const int titleHeight = list.title ? kLineHeight + 6 : 0;
	const int inner = side == 0 ? gStripWidth - 3 : 0;		// the edge that meets the page

#define STONE(x,y,w,h,shade) LayStone(side, x, y, w, h, stone, stoneRowBytes, shade)
	STONE(0, 0, gStripWidth, kStripHeight, kStonePlain);
	STONE(0, 0, gStripWidth, 3, kStoneBright);				// lit from above, as the status bar is
	STONE(0, kStripHeight-3, gStripWidth, 3, kStoneDark);
	STONE(inner, 0, 3, kStripHeight, kStoneDark);

	int numShown = 0;
	for (int i = 0; i < list.numRows; i++)
		numShown += list.rows[i].names[0][0][0] || list.rows[i].names[1][0][0];		// a need without a button has no row

	const int gap = (kStripHeight - titleHeight - numShown * kRowHeight) / (numShown + 1);
	int y = gap;

	if (list.title)
	{
		y = SDL_max(6, gap/2);
		DrawLine(side, left, y, wellWidth, list.title, list.ink);
		y += titleHeight + gap/2;
	}

	for (int i = 0; i < list.numRows; i++)
	{
		const ControlRow* row = &list.rows[i];
		char names[2 * kMaxNames * (kNameLength+2)];

		ChooseNames(row, wellWidth - 4, names, sizeof(names));
		if (!names[0])
			continue;

		DrawLine(side, left, y, wellWidth, row->caption, kInkOwn);

		const int top = y + kLineHeight + 3;				// the well: dark above it and left of it, light under it
		STONE(left-2, top-2, wellWidth+4, kWellHeight+4, kStoneDark);
		STONE(left, top+kWellHeight, wellWidth+2, 2, kStoneBright);
		STONE(left+wellWidth, top, 2, kWellHeight+2, kStoneBright);
		for (int j = 0; j < kWellHeight; j++)
			SDL_memset(&gStrips[side][top+j][left], gBlack, wellWidth);
		DrawLine(side, left+2, top+1, wellWidth-4, names, list.ink);

		y += kRowHeight + gap;
	}
#undef STONE
}

/********************** MAKE PAGE CONTROLS **********************/
//
// Call it once the page's own colors are loaded, before it is shown.
//

void MakePageControls(void)
{
	GamePalette stoneColors, letterColors;
	int width, height;

	gStripWidth = 0;

	const int strip = (VISIBLE_WIDTH - kPageWidth) / 2;
	if (strip < kMinStrip || strip > kMaxStrip || VISIBLE_HEIGHT != kStripHeight)
		return;

#ifdef __EMSCRIPTEN__
	if (!gSDLGamepad)										// a tablet has the page's own buttons
		return;
#endif

	Handle stone = LoadPictureKeepingPageColors(":Images:border832.tga", &stoneColors, &width, &height);
	GAME_ASSERT(width >= kStoneX + kStoneWidth && height >= kStoneY + kStoneHeight);
	DisposeHandle(LoadPictureKeepingPageColors(":Images:scores.tga", &letterColors, &(int){0}, &(int){0}));
	LoadShapeTable(":Shapes:highscore.shapes", GROUP_WIN);

	gStripWidth = strip;
	MatchStoneColors(&stoneColors, &letterColors);
	for (int side = 0; side < 2; side++)
		MakeSide(side, stone, width);

	ZapShapeTable(GROUP_WIN);
	DisposeHandle(stone);
}

/********************** DRAW PAGE CONTROLS **********************/
//
// Again before each picture: something on the page may have reached over its edge.
//

void DrawPageControls(void)
{
	for (int y = 0; y < kStripHeight && gStripWidth > 0; y++)
	{
		SDL_memcpy(gScreenLookUpTable[y], gStrips[0][y], gStripWidth);
		SDL_memcpy(gScreenLookUpTable[y] + VISIBLE_WIDTH - gStripWidth, gStrips[1][y], gStripWidth);
	}
}
