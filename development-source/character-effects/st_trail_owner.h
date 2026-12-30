#ifndef ST_TRAIL_OWNER_H
#define ST_TRAIL_OWNER_H

// Client-only tag on the CTrail import. This bit has other meanings on
// non-trail primitives. Consume it before setting runtime effect flags.
#define ST_FX_LOCAL_SABER_TRAIL 0x00010000

static inline int ST_TrailOwnerFlag(int player, int owner, int localClient,
                                    int demo, int following)
{
	return player && owner == localClient && !demo && !following
		? ST_FX_LOCAL_SABER_TRAIL : 0;
}

static inline int ST_TrailMode(int ownerFlag, int personalMode, int globalMode)
{
	return ownerFlag && personalMode >= 0 && personalMode <= 2 ? personalMode : globalMode;
}
#endif
