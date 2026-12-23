//
// SHOTHIT.h
//
// When one of my shots hits an enemy, with "hits: generous" (the default). Pure, so that tests/shothit_test.c can check it.
//
// The 1994 rules overlap the two collision boxes where they are after each of the 32 steps a second. An enemy's box is
// only around its feet and most shots' boxes are 10 x 16, so a shot seen to cross an enemy's body often missed.
//

#pragma once

typedef struct { long left, top, right, bottom; } ShotBox;

#define SHOT_THIN		20		// a shot narrower or lower than this ...
#define SHOT_GROW		6		// ... counts this much larger on every side
#define ENEMY_BODY		16		// an enemy's box reaches this much higher for shots

static inline int ShotBoxesOverlap(ShotBox a, ShotBox b)
{
	return a.right >= b.left && a.left <= b.right && a.top <= b.bottom && a.bottom >= b.top;
}

static inline int ShotHitsGenerously(ShotBox enemy, ShotBox shot)
{
	enemy.top -= ENEMY_BODY;

	if (shot.right - shot.left < SHOT_THIN || shot.bottom - shot.top < SHOT_THIN)
	{
		shot.left -= SHOT_GROW;
		shot.top -= SHOT_GROW;
		shot.right += SHOT_GROW;
		shot.bottom += SHOT_GROW;
	}

	return ShotBoxesOverlap(enemy, shot);
}
