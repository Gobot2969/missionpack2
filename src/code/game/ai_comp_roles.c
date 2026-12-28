// By Dimmskii
//
// ai_comp_roles.c -- what sort of player a competitive bot is
//
// Every competitive bot is dealt a role when it joins, different ones within a team
// as far as they go round. A role changes habits, not strength: that stays with
// bot_comp_strength. Nobody is told who has which.
//
// Everything about a role is in compRoles, so that any of it can become a
// bot_comp_roles_ cvar.

#include "g_local.h"
#include "botlib.h"
#include "be_aas.h"
#include "be_ea.h"
#include "be_ai_char.h"
#include "be_ai_chat.h"
#include "be_ai_gen.h"
#include "be_ai_goal.h"
#include "be_ai_move.h"
#include "be_ai_weap.h"
#include "ai_main.h"
#include "ai_dmq3.h"

typedef enum {
	ROLE_NONE,			// plays it straight
	ROLE_PANICKER,		// runs and hides when hurt
	ROLE_NADER,			// grenades, above all where somebody just went
	ROLE_COUNT
} compRoleNum_t;

typedef struct {
	int		weapon;			// the favorite, 0 for none
	float	fondness;		// how much better it seems than it is
	float	spamTime;		// seconds to keep firing it at where somebody was last seen
	float	panicStack;		// panic below this share of what one starts with
	float	panicTime;		// seconds
	float	panicRest;		// seconds before the next one
} compRole_t;

static const compRole_t compRoles[ROLE_COUNT] = {
	{ 0 },
	{ 0, 0, 0, 0.6f, 3.5f, 6 },						// ROLE_PANICKER
	{ WP_GRENADE_LAUNCHER, 2.2f, 4, 0, 0, 0 },	// ROLE_NADER
};

// Who has which, and the player it was dealt to.
static struct {
	int		role;
	int		team;
	int		enterTime;
} compDealt[MAX_CLIENTS];


/*
=================
BotComp_RoleNum

Deals a role the first time it is asked for, and again after changing teams.
=================
*/
static int BotComp_RoleNum( int clientNum ) {
	gclient_t	*cl = &level.clients[clientNum];
	int			used[ROLE_COUNT];
	int			i, fewest, count, pick;

	if ( compDealt[clientNum].enterTime == cl->pers.enterTime + 1
		&& compDealt[clientNum].team == cl->sess.sessionTeam ) {
		return compDealt[clientNum].role;
	}

	memset( used, 0, sizeof( used ) );
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( i != clientNum && compDealt[i].enterTime && level.clients[i].pers.connected == CON_CONNECTED
			&& compDealt[i].enterTime == level.clients[i].pers.enterTime + 1
			&& compDealt[i].team == cl->sess.sessionTeam ) {
			used[ compDealt[i].role ]++;
		}
	}

	// one of the roles the team has fewest of
	fewest = MAX_CLIENTS;
	for ( i = 0 ; i < ROLE_COUNT ; i++ ) {
		if ( used[i] < fewest ) {
			fewest = used[i];
		}
	}
	count = 0;
	for ( i = 0 ; i < ROLE_COUNT ; i++ ) {
		count += ( used[i] == fewest );
	}
	pick = (int)( random() * count ) % count;
	for ( i = 0 ; i < ROLE_COUNT ; i++ ) {
		if ( used[i] == fewest && pick-- == 0 ) {
			break;
		}
	}

	compDealt[clientNum].role = i;
	compDealt[clientNum].team = cl->sess.sessionTeam;
	compDealt[clientNum].enterTime = cl->pers.enterTime + 1;
	return i;
}

static const compRole_t *BotComp_Role( bot_state_t *bs ) {
	return &compRoles[ BotComp_RoleNum( bs->client ) ];
}


/*
=======================================================================

  PLACES

  Spawn points double as places to go. Every map has them, spread out and easy to
  reach, also in gametypes without any items.

=======================================================================
*/

#define MAX_COMP_SPOTS		48

typedef struct {
	vec3_t	origin;
	int		area;
} compSpot_t;

static compSpot_t	compSpots[MAX_COMP_SPOTS];
static int			numCompSpots = -1;

/*
=================
BotComp_FindSpots
=================
*/
static void BotComp_FindSpots( void ) {
	gentity_t	*ent;
	compSpot_t	*spot;
	int			i;

	numCompSpots = 0;
	for ( i = MAX_CLIENTS ; i < level.num_entities && numCompSpots < MAX_COMP_SPOTS ; i++ ) {
		ent = &g_entities[i];
		if ( !ent->inuse || !ent->classname
			|| ( Q_stricmpn( ent->classname, "info_player_deathmatch", 22 ) && Q_stricmpn( ent->classname, "team_CTF_", 9 ) )
			|| ( ent->item ) ) {
			continue;
		}
		spot = &compSpots[numCompSpots];
		VectorCopy( ent->s.origin, spot->origin );
		spot->area = BotComp_FindItemArea( spot->origin );
		if ( spot->area ) {
			numCompSpots++;
		}
	}
}

/*
=================
BotComp_HidingSpot

Somewhere close by that the enemy can't see, further from them than from us.
=================
*/
static int BotComp_HidingSpot( bot_state_t *bs, const vec3_t enemyEye ) {
	bsp_trace_t	trace;
	vec3_t		top;
	float		score, bestScore, away;
	int			i, best, time;

	best = -1;
	bestScore = 0;
	for ( i = 0 ; i < numCompSpots ; i++ ) {
		time = trap_AAS_AreaTravelTimeToGoalArea( bs->areanum, bs->origin, compSpots[i].area, TFL_DEFAULT );
		if ( !time || time > 700 ) {
			continue;
		}
		away = Distance( compSpots[i].origin, enemyEye );
		if ( away < 400 ) {
			continue;
		}
		score = away / ( time + 100 );
		if ( score <= bestScore ) {
			continue;
		}
		VectorCopy( compSpots[i].origin, top );
		top[2] += 24;
		BotAI_Trace( &trace, (float *)enemyEye, NULL, NULL, top, bs->client, MASK_SOLID );
		if ( trace.fraction >= 1 ) {
			continue;
		}
		bestScore = score;
		best = i;
	}
	return best;
}


/*
=======================================================================

  HABITS

=======================================================================
*/

/*
=================
BotComp_RoleFondness

What to multiply a weapon's score with.
=================
*/
float BotComp_RoleFondness( bot_state_t *bs, int weapon ) {
	const compRole_t	*role = BotComp_Role( bs );

	return ( role->weapon && role->weapon == weapon ) ? role->fondness : 1;
}

/*
=================
BotComp_RoleThink

Called every think before anything is decided.
=================
*/
void BotComp_RoleThink( bot_state_t *bs ) {
	const compRole_t	*role = BotComp_Role( bs );
	float				start;
	int					stack;

	if ( numCompSpots < 0 ) {
		BotComp_FindSpots();
	}

	stack = bs->cur_ps.stats[STAT_HEALTH] + bs->cur_ps.stats[STAT_ARMOR];
	start = getHealthSoftLimit() + g_startingHealthBonus.integer + g_startingArmor.integer;

	if ( role->panicTime && stack > 0 && stack < bs->comp.lastStack && level.time > bs->comp.panicNext
		&& stack < start * role->panicStack && bs->enemy >= 0 && bs->enemy < MAX_CLIENTS ) {
		bs->comp.panicUntil = level.time + role->panicTime * 1000;
		bs->comp.panicNext = bs->comp.panicUntil + role->panicRest * 1000;
		bs->comp.spot = BotComp_HidingSpot( bs, g_entities[bs->enemy].r.currentOrigin ) + 1;
	}
	bs->comp.lastStack = stack;
}

/*
=================
BotComp_RoleAggression

Below 50 backs off, above chases, 50 does neither. Stands in for BotAggression when
the role has something to say about it.
=================
*/
qboolean BotComp_RoleAggression( bot_state_t *bs, float *aggression ) {
	if ( bs->comp.panicUntil > level.time ) {
		*aggression = 0;
		return qtrue;
	}
	return qfalse;
}

/*
=================
BotComp_RoleGoal

Somewhere the role wants to be, ahead of any item.
=================
*/
compGoal_t BotComp_RoleGoal( bot_state_t *bs, int tfl, bot_goal_t *goal ) {
	const compSpot_t	*spot;

	if ( bs->comp.panicUntil <= level.time || !bs->comp.spot ) {
		return COMP_GOAL_NONE;
	}

	spot = &compSpots[ bs->comp.spot - 1 ];
	if ( Distance( spot->origin, bs->origin ) < 60 ) {
		return COMP_GOAL_NONE;		// safe, for what it's worth; see to some health
	}
	memset( goal, 0, sizeof( *goal ) );
	VectorCopy( spot->origin, goal->origin );
	goal->areanum = spot->area;
	VectorSet( goal->mins, -16, -16, -16 );
	VectorSet( goal->maxs, 16, 16, 16 );
	return COMP_GOAL_MOVE;
}

/*
=================
BotComp_GrenadeRest

Where a grenade thrown at this pitch goes off if it hits nobody, bounces and all.
Same as G_BounceMissile, in steps of a tenth of a second.
=================
*/
static void BotComp_GrenadeRest( bot_state_t *bs, float yaw, float pitch, vec3_t rest ) {
	vec3_t		angles, velocity, next;
	bsp_trace_t	trace;
	float		dot;
	int			i;

	VectorSet( angles, pitch, yaw, 0 );
	AngleVectors( angles, velocity, NULL, NULL );
	velocity[2] += 0.2f;
	VectorNormalize( velocity );
	VectorScale( velocity, 700, velocity );
	VectorCopy( bs->eye, rest );

	for ( i = 0 ; i < 25 ; i++ ) {
		VectorMA( rest, 0.1f, velocity, next );
		next[2] -= 0.5f * DEFAULT_GRAVITY * 0.01f;
		velocity[2] -= DEFAULT_GRAVITY * 0.1f;
		BotAI_Trace( &trace, rest, NULL, NULL, next, bs->client, MASK_SOLID );
		VectorCopy( trace.endpos, rest );
		if ( trace.fraction < 1 ) {
			dot = DotProduct( velocity, trace.plane.normal );
			VectorMA( velocity, -2 * dot, trace.plane.normal, velocity );
			VectorScale( velocity, 0.65f, velocity );
			if ( trace.plane.normal[2] > 0.2f && VectorLength( velocity ) < 40 ) {
				return;
			}
			VectorAdd( rest, trace.plane.normal, rest );
		}
	}
}

/*
=================
BotComp_FindLob

Tries some pitches for one that gets a grenade to the spot by the time it goes off.
=================
*/
static qboolean BotComp_FindLob( bot_state_t *bs, const vec3_t spot, float yaw, float *pitch ) {
	vec3_t	rest;
	float	miss, best;
	int		i;

	if ( level.time < bs->comp.lobTime ) {
		*pitch = bs->comp.lobPitch;
		return bs->comp.lobFound;
	}
	bs->comp.lobTime = level.time + 500;

	best = 160;
	bs->comp.lobFound = qfalse;
	for ( i = 0 ; i < 8 ; i++ ) {
		BotComp_GrenadeRest( bs, yaw, 30 - i * 11, rest );
		miss = Distance( rest, spot );
		if ( miss < best && Distance( rest, bs->origin ) > g_splashradius_gl.integer + 40 ) {
			best = miss;
			bs->comp.lobPitch = 30 - i * 11;
			bs->comp.lobFound = qtrue;
		}
	}
	*pitch = bs->comp.lobPitch;
	return bs->comp.lobFound;
}

/*
=================
BotComp_RoleAct

Called every think after everything else, so it has the last word on what to shoot
at: the place somebody just disappeared from.
=================
*/
void BotComp_RoleAct( bot_state_t *bs ) {
	const compRole_t	*role = BotComp_Role( bs );
	bsp_trace_t			trace;
	vec3_t				dir, end, angles;
	float				dist, pitch;
	int					i;

	if ( !role->spamTime || G_InWarmup() || BotIsDead( bs ) || BotIsObserver( bs ) || BotIntermission( bs ) ) {
		return;
	}
	// still or again looking at somebody
	if ( bs->comp.seenTime > level.time - 200 || bs->comp.seenTime < level.time - role->spamTime * 1000 ) {
		return;
	}
	if ( !( bs->cur_ps.stats[STAT_WEAPONS] & ( 1 << role->weapon ) ) || bs->cur_ps.ammo[ role->weapon ] == 0 ) {
		return;
	}

	VectorSubtract( bs->comp.seenSpot, bs->eye, dir );
	dist = VectorNormalize( dir );
	if ( dist < 250 || dist > 900 ) {
		return;
	}
	// nor at a friend
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( i != bs->client && g_entities[i].inuse && g_entities[i].health > 0 && BotSameTeam( bs, i )
			&& Distance( g_entities[i].r.currentOrigin, bs->comp.seenSpot ) < 220 ) {
			return;
		}
	}

	vectoangles( dir, angles );
	if ( role->weapon == WP_GRENADE_LAUNCHER ) {
		if ( !BotComp_FindLob( bs, bs->comp.seenSpot, angles[YAW], &pitch ) ) {
			return;
		}
		angles[PITCH] = pitch;
	} else {
		// not into the wall in front of us
		VectorMA( bs->eye, 200, dir, end );
		BotAI_Trace( &trace, bs->eye, NULL, NULL, end, bs->client, MASK_SHOT );
		if ( trace.fraction < 1 ) {
			return;
		}
	}

	bs->weaponnum = role->weapon;
	bs->comp.weaponTime = FloatTime();
	BotComp_AimAlong( bs, angles, bs->comp.seenSpot );
	if ( bs->cur_ps.weapon == role->weapon && bs->cur_ps.weaponstate == WEAPON_READY && BotComp_OnTarget( bs ) ) {
		trap_EA_Attack( bs->client );
	}
}
