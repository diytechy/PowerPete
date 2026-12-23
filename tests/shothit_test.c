// Checks src/Headers/shothit.h by itself: cl /nologo /I src\Headers tests\shothit_test.c   (or: cc -I src/Headers tests/shothit_test.c)
// Fires every thin weapon's shot in the eight directions past standing and walking enemies of three sizes, at every distance
// off the line, and counts hits under the 1994 rules and under the generous ones.
#include <stdio.h>
#include <stdlib.h>
#include "shothit.h"

typedef struct { const char* name; long left, top, right, bottom, speed; } Kind;

static const Kind kShots[] = {
	{ "oozie / rubber band",	-5, -16, 5, 0, 20 },
	{ "suction cup",			-8, -20, 8, 2, 18 },
	{ "rocket gun",				-5, -16, 5, 0, 16 },
	{ "tracer",					-9, -30, 9, 0, 21 },
	{ "triple shot",			-17, -32, 17, 0, 19 },
};
static const Kind kEnemies[] = {
	{ "small (egg)",		-6, -8, 6, 0, 0 },
	{ "medium (caveman)",	-14, -14, 14, 0, 0 },
	{ "large (soldier)",	-20, -30, 20, 0, 0 },
};
static const int kDir[8][2] = { {0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1} };
#define COUNT(a) ((int)(sizeof(a) / sizeof(a[0])))

static ShotBox At(const Kind* k, long x, long y) { ShotBox b = { x + k->left, y + k->top, x + k->right, y + k->bottom }; return b; }

// One shot from 200 pixels away, "off" pixels beside the line through the enemy's feet, the enemy walking (ex, ey) a step.
static int Fly(const Kind* s, const Kind* e, const int* d, int off, int phase, int ex, int ey, int generous)
{
	long dx = d[0] * s->speed, dy = d[1] * s->speed;
	long x = -d[0] * (200 + phase) + (d[0] ? 0 : off), y = -d[1] * (200 + phase) + (d[0] ? off : 0);
	long nx = 0, ny = 0;
	for (int i = 0; i < 40; i++)
	{
		ShotBox shot = At(s, x, y), enemy = At(e, nx, ny);
		if (generous ? ShotHitsGenerously(enemy, shot) : ShotBoxesOverlap(enemy, shot)) return 1;
		x += dx; y += dy; nx += ex; ny += ey;
	}
	return 0;
}

static int gFailed = 0;
static void Check(int ok, const char* what) { if (!ok) { printf("FAILED: %s\n", what); gFailed++; } }

int main(void)
{
	long lost = 0, holes[2] = { 0, 0 };
	for (int s = 0; s < COUNT(kShots); s++) for (int e = 0; e < COUNT(kEnemies); e++)
	{
		long hits[2] = { 0, 0 }, tried = 0;
		for (int d = 0; d < 8; d++) for (int off = -80; off <= 80; off++) for (int phase = 0; phase < 24; phase++) for (int walk = 0; walk < 3; walk++)
		{
			int ex = walk == 1 ? -kDir[d][0] * 4 : walk == 2 ? kDir[d][1] * 3 : 0, ey = walk == 1 ? -kDir[d][1] * 4 : walk == 2 ? kDir[d][0] * 3 : 0;
			int o = Fly(&kShots[s], &kEnemies[e], kDir[d], off, phase, ex, ey, 0), g = Fly(&kShots[s], &kEnemies[e], kDir[d], off, phase, ex, ey, 1);
			tried++; hits[0] += o; hits[1] += g;
			if (o && !g) lost++;
			if (off == 0 && walk == 0) { holes[0] += !o; holes[1] += !g; }		// dead on, and still a miss: it stepped past
		}
		printf("%-20s %-18s original %5.1f %%   generous %5.1f %%\n", kShots[s].name, kEnemies[e].name, 100.0 * hits[0] / tried, 100.0 * hits[1] / tried);
		Check(hits[1] > hits[0], "generous hits more often");
	}
	printf("dead on, yet missed: original %ld, generous %ld\n", holes[0], holes[1]);
	Check(lost == 0, "no shot that hit in the original misses now");
	Check(holes[1] == 0, "a shot dead on never steps past");

	const ShotBox enemy = { 100, 100, 140, 122 };
	const ShotBox head = { 115, 70, 125, 86 }, over = { 115, 60, 125, 76 }, beside = { 146, 104, 156, 120 }, far = { 147, 104, 157, 120 }, big = { 141, 90, 175, 122 };
	Check(!ShotBoxesOverlap(enemy, head) && ShotHitsGenerously(enemy, head), "through the body: a hit now");
	Check(!ShotHitsGenerously(enemy, over), "over its head: still a miss");
	Check(ShotHitsGenerously(enemy, beside) && !ShotHitsGenerously(enemy, far), "6 pixels beside it, not 7");
	Check(!ShotHitsGenerously(enemy, big), "a wide shot does not grow");
	printf(gFailed ? "%d checks failed\n" : "all checks passed\n", gFailed);
	return gFailed != 0;
}
