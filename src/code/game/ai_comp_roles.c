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
#include "ai_team.h"

extern bot_state_t	*botstates[MAX_CLIENTS];

typedef enum {
	ROLE_NONE,			// plays it straight
	ROLE_PANICKER,		// runs and hides when hurt
	ROLE_NADER,			// grenades, above all where somebody just went
	ROLE_SNIPER,		// rails and chill
	ROLE_ROCKETEER,		// rockets, also at corners
	ROLE_SHAFTER,		// lightning, at just the right distance
	ROLE_WINGMAN,		// sticks to a team mate
	ROLE_HOARDER,		// lives for armor and mega
	ROLE_COUNT
} compRoleNum_t;

typedef struct {
	int		weapon;			// the favorite, 0 for none
	float	fondness;		// how much better it seems than it is
	float	fondFrom;		// only from this far off
	float	practice;		// what's left of the aim error with it
	float	distance;		// how far off to fight, 0 for as usual
	float	spamTime;		// seconds to keep firing it at where somebody was last seen

	float	panicStack;		// panic below this share of what one starts with
	float	panicTime;		// seconds
	float	panicRest;		// seconds before the next one

	float	perchTime;		// seconds to hold a place with a good view, 0 not to
	float	keepAway;		// gives ground to anybody closer than this
	qboolean	noChase;	// lets them go

	float	mateDistance;	// how far from a team mate to stray, 0 for any
	float	itemLove;		// how much better the big items seem, 0 for as usual
	float	itemPatience;	// extra seconds to wait for one

	int		task;			// TEAMTP_*, 0 for either
} compRole_t;

static const compRole_t compRoles[ROLE_COUNT] = {
//	  weapon				fond	from	pract	dist	spam	panic			perch	away	nochase	mate	love	patience	task
	{ 0,					0,		0,		1,		0,		0,		0, 0, 0,		0,		0,		qfalse,	0,		0,		0,	0 },	// ROLE_NONE
	{ 0,					0,		0,		1,		0,		0,		0.6f, 3.5f, 6,	0,		0,		qfalse,	0,		0,		0,	0 },	// ROLE_PANICKER
	{ WP_GRENADE_LAUNCHER,	2.2f,	0,		0.6f,	0,		4,		0, 0, 0,		0,		0,		qfalse,	0,		0,		0,	TEAMTP_DEFENDER },	// ROLE_NADER
	{ WP_RAILGUN,			2.4f,	200,	0.3f,	650,	0,		0, 0, 0,		10,		0,		qfalse,	0,		0,		0,	TEAMTP_DEFENDER },	// ROLE_SNIPER
	{ WP_ROCKET_LAUNCHER,	1.8f,	0,		0.6f,	280,	1.2f,	0, 0, 0,		0,		0,		qfalse,	0,		0,		0,	TEAMTP_ATTACKER },	// ROLE_ROCKETEER
	{ WP_LIGHTNING,			1.8f,	0,		0.95f,	350,	0,		0, 0, 0,		0,		0,		qfalse,	0,		0,		0,	TEAMTP_ATTACKER },	// ROLE_SHAFTER
	{ 0,					0,		0,		1,		0,		0,		0, 0, 0,		0,		0,		qfalse,	350,	0,		0,	TEAMTP_ATTACKER },	// ROLE_WINGMAN
	{ 0,					0,		0,		1,		0,		0,		0, 0, 0,		0,		0,		qfalse,	0,		1.5f,	2,	0 },	// ROLE_HOARDER
};

// Who has which, and the player it was dealt to.
static struct {
	int		role;
	int		team;
	int		enterTime;
} compDealt[MAX_CLIENTS];


/*
=================
BotComp_RoleFits

Whether a role makes any sense in this game.
=================
*/
static qboolean BotComp_RoleFits( int role ) {
	if ( compRoles[role].mateDistance && !GT_IsTeam( g_gametype.integer ) ) {
		return qfalse;
	}
	if ( compRoles[role].itemLove && !BotComp_HasItems() ) {
		return qfalse;
	}
	return qtrue;
}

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

	// which roles fit depends on what there is to pick up
	if ( !BotComp_KnowsMap() ) {
		return ROLE_NONE;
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
		if ( used[i] < fewest && BotComp_RoleFits( i ) ) {
			fewest = used[i];
		}
	}
	count = 0;
	for ( i = 0 ; i < ROLE_COUNT ; i++ ) {
		count += ( used[i] == fewest && BotComp_RoleFits( i ) );
	}
	pick = (int)( random() * count ) % count;
	for ( i = 0 ; i < ROLE_COUNT ; i++ ) {
		if ( used[i] == fewest && BotComp_RoleFits( i ) && pick-- == 0 ) {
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
=================
BotComp_RoleTask

What the role had rather do in a team, -1 before it's dealt.
=================
*/
int BotComp_RoleTask( bot_state_t *bs ) {
	return BotComp_KnowsMap() ? BotComp_Role( bs )->task : -1;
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
	float	view;			// how far one can see from there on average
	float	viewYaw;		// and where to look
} compSpot_t;

static compSpot_t	compSpots[MAX_COMP_SPOTS];
static int			numCompSpots = -1;

/*
=================
BotComp_MeasureView
=================
*/
static void BotComp_MeasureView( compSpot_t *spot ) {
	bsp_trace_t	trace;
	vec3_t		eye, end, angles, dir;
	float		length, best;
	int			i;

	VectorCopy( spot->origin, eye );
	eye[2] += 26;
	spot->view = 0;
	best = 0;
	for ( i = 0 ; i < 16 ; i++ ) {
		VectorSet( angles, 0, i * 22.5f, 0 );
		AngleVectors( angles, dir, NULL, NULL );
		VectorMA( eye, 2500, dir, end );
		BotAI_Trace( &trace, eye, NULL, NULL, end, ENTITYNUM_NONE, MASK_SOLID );
		length = trace.fraction * 2500;
		spot->view += length / 16;
		if ( length > best ) {
			best = length;
			spot->viewYaw = angles[YAW];
		}
	}
}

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
			BotComp_MeasureView( spot );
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
=================
BotComp_PerchSpot

Somewhere with a view, though not always the same place.
=================
*/
static int BotComp_PerchSpot( bot_state_t *bs, int notThis ) {
	float	score, bestScore;
	int		i, best, time;

	best = -1;
	bestScore = 0;
	for ( i = 0 ; i < numCompSpots ; i++ ) {
		if ( i == notThis ) {
			continue;
		}
		time = trap_AAS_AreaTravelTimeToGoalArea( bs->areanum, bs->origin, compSpots[i].area, TFL_DEFAULT );
		if ( !time || time > 1500 ) {
			continue;
		}
		score = compSpots[i].view * ( 0.6f + 0.4f * random() ) / ( time + 600 );
		if ( score > bestScore ) {
			bestScore = score;
			best = i;
		}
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
float BotComp_RoleFondness( bot_state_t *bs, int weapon, float dist ) {
	const compRole_t	*role = BotComp_Role( bs );

	return ( role->weapon && role->weapon == weapon && dist >= role->fondFrom ) ? role->fondness : 1;
}

/*
=================
BotComp_RolePractice

What to multiply the aim error with. People are better with what they always use,
which also makes up for it not being the best choice all the time.
=================
*/
float BotComp_RolePractice( bot_state_t *bs ) {
	const compRole_t	*role = BotComp_Role( bs );

	return ( role->weapon && role->weapon == bs->weaponnum ) ? role->practice : 1;
}

/*
=================
BotComp_RoleItems

What a role makes of the big items: how much more they're worth, and how much
longer to wait for them.
=================
*/
float BotComp_RoleItemLove( bot_state_t *bs, float *patience ) {
	const compRole_t	*role = BotComp_Role( bs );

	*patience = role->itemPatience;
	return role->itemLove ? role->itemLove : 1;
}

/*
=================
BotComp_RoleDistance
=================
*/
void BotComp_RoleDistance( bot_state_t *bs, float *dist, float *range ) {
	const compRole_t	*role = BotComp_Role( bs );

	if ( role->distance && ( role->perchTime || bs->weaponnum == role->weapon ) ) {
		*dist = role->distance;
		*range = 40 + role->distance * 0.15f;
	}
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
	// too close for comfort
	if ( role->keepAway && bs->weaponnum == role->weapon && level.time > bs->comp.panicNext
		&& bs->enemy >= 0 && bs->enemy < MAX_CLIENTS && bs->comp.seenTime > level.time - 300
		&& Distance( bs->comp.seenSpot, bs->origin ) < role->keepAway ) {
		bs->comp.panicUntil = level.time + 2000;
		bs->comp.panicNext = level.time + 6000;
		bs->comp.spot = BotComp_HidingSpot( bs, bs->comp.seenSpot ) + 1;
	}
	// they know where we sit now
	if ( role->perchTime && stack < bs->comp.lastStack && bs->comp.panicUntil <= level.time ) {
		bs->comp.perchUntil = 0;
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
	if ( BotComp_Role( bs )->noChase && bs->cur_ps.stats[STAT_HEALTH] >= 60 ) {
		*aggression = 50;
		return qtrue;
	}
	return qfalse;
}

/*
=================
BotComp_SpotGoal
=================
*/
compGoal_t BotComp_SpotGoal( const vec3_t origin, int area, bot_goal_t *goal ) {
	memset( goal, 0, sizeof( *goal ) );
	VectorCopy( origin, goal->origin );
	goal->areanum = area;
	VectorSet( goal->mins, -16, -16, -16 );
	VectorSet( goal->maxs, 16, 16, 16 );
	return COMP_GOAL_MOVE;
}

/*
=================
BotComp_PerchGoal

Holds a place with a view for a while, then goes about other things, so two of them
can't wait each other out.
=================
*/
static compGoal_t BotComp_PerchGoal( bot_state_t *bs, const compRole_t *role, bot_goal_t *goal ) {
	const compSpot_t	*spot;
	vec3_t				angles;

	if ( !( bs->cur_ps.stats[STAT_WEAPONS] & ( 1 << role->weapon ) ) || !bs->cur_ps.ammo[ role->weapon ] ) {
		return COMP_GOAL_NONE;
	}
	// fit first, as far as there is anything to get fit with
	if ( BotComp_HasItems() && bs->comp.lastStack < getHealthSoftLimit() ) {
		return COMP_GOAL_NONE;
	}

	if ( level.time > bs->comp.perchUntil ) {
		if ( level.time < bs->comp.perchNext ) {
			return COMP_GOAL_NONE;
		}
		bs->comp.spot = BotComp_PerchSpot( bs, bs->comp.spot - 1 ) + 1;
		if ( !bs->comp.spot ) {
			bs->comp.perchNext = level.time + 5000;
			return COMP_GOAL_NONE;
		}
		bs->comp.perchUntil = level.time + ( 6 + role->perchTime ) * 1000;
		bs->comp.perchNext = bs->comp.perchUntil + role->perchTime * 700;
	}
	if ( !bs->comp.spot ) {
		return COMP_GOAL_NONE;
	}

	spot = &compSpots[ bs->comp.spot - 1 ];
	if ( Distance( spot->origin, bs->origin ) > 60 ) {
		return BotComp_SpotGoal( spot->origin, spot->area, goal );
	}
	if ( random() < bs->thinktime * 0.7f ) {
		VectorSet( angles, 0, spot->viewYaw + crandom() * 60, 0 );
		VectorCopy( angles, bs->ideal_viewangles );
	}
	return COMP_GOAL_WAIT;
}

/*
=================
BotComp_MateGoal

Catches up with the closest team mate, a player rather than a bot.
=================
*/
static compGoal_t BotComp_MateGoal( bot_state_t *bs, const compRole_t *role, bot_goal_t *goal ) {
	gentity_t	*ent, *mate;
	float		dist, best, stray;
	int			i, area;

	mate = NULL;
	best = 99999;
	// loosely while there are items to share out
	stray = BotComp_HasItems() ? role->mateDistance * 2.5f : role->mateDistance;
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		ent = &g_entities[i];
		if ( i == bs->client || !ent->inuse || ent->health <= 0 || !BotSameTeam( bs, i ) || G_FreezeIsFrozen( ent ) ) {
			continue;
		}
		dist = Distance( ent->r.currentOrigin, bs->origin );
		if ( dist < stray ) {
			return COMP_GOAL_NONE;		// close enough to somebody
		}
		if ( ent->r.svFlags & SVF_BOT ) {
			// two of a kind would follow each other in circles
			if ( compRoles[ compDealt[i].role ].mateDistance ) {
				continue;
			}
			dist += 1000;
		}
		if ( dist < best ) {
			best = dist;
			mate = ent;
		}
	}
	if ( !mate ) {
		return COMP_GOAL_NONE;
	}
	area = BotPointAreaNum( mate->r.currentOrigin );
	if ( !area || !trap_AAS_AreaReachability( area ) ) {
		return COMP_GOAL_NONE;
	}
	if ( bs->comp.mate != mate->s.number + 1 && level.time > bs->comp.mateTold ) {
		bs->comp.mate = mate->s.number + 1;
		bs->comp.mateTold = level.time + 45000;
		BotComp_Say( bs, SAY_FOLLOWING, mate->s.number );
	}
	return BotComp_SpotGoal( mate->r.currentOrigin, area, goal );
}

/*
=================
BotComp_RoleGoal

Somewhere the role wants to be, ahead of any item.
=================
*/
compGoal_t BotComp_RoleGoal( bot_state_t *bs, int tfl, bot_goal_t *goal ) {
	const compRole_t	*role = BotComp_Role( bs );
	const compSpot_t	*spot;

	if ( bs->comp.panicUntil > level.time ) {
		if ( !bs->comp.spot ) {
			return COMP_GOAL_NONE;
		}
		spot = &compSpots[ bs->comp.spot - 1 ];
		if ( Distance( spot->origin, bs->origin ) < 60 ) {
			BotComp_GotAway( bs );
			return COMP_GOAL_NONE;		// safe, for what it's worth; see to some health
		}
		return BotComp_SpotGoal( spot->origin, spot->area, goal );
	}

	if ( role->perchTime ) {
		return BotComp_PerchGoal( bs, role, goal );
	}
	if ( role->mateDistance && ( !BotComp_HasItems() || bs->comp.lastStack >= getHealthSoftLimit() ) ) {
		return BotComp_MateGoal( bs, role, goal );
	}
	return COMP_GOAL_NONE;
}


/*
=================
BotComp_PickPost

Somewhere to defend that from: near it, in sight of it if possible, with a view, and not
where a team mate is already. Snipers go further back.
=================
*/
static int BotComp_PickPost( bot_state_t *bs, const bot_goal_t *what ) {
	const compRole_t	*role = BotComp_Role( bs );
	bsp_trace_t			trace;
	vec3_t				from, to;
	float				score, bestScore;
	int					i, j, best, time;

	VectorCopy( what->origin, from );
	from[2] += 40;
	best = -1;
	bestScore = 0;
	for ( i = 0 ; i < numCompSpots ; i++ ) {
		if ( i == bs->comp.post - 1 || Distance( compSpots[i].origin, what->origin ) < 120 ) {
			continue;
		}
		time = trap_AAS_AreaTravelTimeToGoalArea( compSpots[i].area, compSpots[i].origin, what->areanum, TFL_DEFAULT );
		if ( !time || time > ( role->perchTime ? 600 : 350 ) ) {
			continue;
		}
		for ( j = 0 ; j < level.maxclients ; j++ ) {
			if ( j != bs->client && botstates[j] && botstates[j]->inuse && botstates[j]->comp.post == i + 1
				&& botstates[j]->ltgtype == LTG_DEFENDKEYAREA && BotSameTeam( bs, j ) ) {
				break;
			}
		}
		if ( j < level.maxclients ) {
			continue;
		}

		score = ( 600 + compSpots[i].view ) * ( 0.5f + 0.5f * random() );
		VectorCopy( compSpots[i].origin, to );
		to[2] += 26;
		BotAI_Trace( &trace, from, NULL, NULL, to, ENTITYNUM_NONE, MASK_SOLID );
		if ( trace.fraction >= 1 ) {
			score *= 2;
		}
		if ( score > bestScore ) {
			bestScore = score;
			best = i;
		}
	}
	return best;
}

/*
=================
BotComp_DefendGoal

Defending the way the role would, instead of everybody running to the same spot and off
again. Holds a post for a while, has a look at what there is to pick up nearby, and goes
for another one.
=================
*/
compGoal_t BotComp_DefendGoal( bot_state_t *bs, bot_goal_t *goal ) {
	const compRole_t	*role = BotComp_Role( bs );
	const compSpot_t	*spot;
	vec3_t				angles, dir;

	if ( numCompSpots <= 0 ) {
		return COMP_GOAL_NONE;
	}
	// no good to anybody like this
	if ( BotComp_HasItems() && bs->comp.lastStack < getHealthSoftLimit() ) {
		bs->defendaway_time = FloatTime() + 3;
		bs->defendaway_range = 600;
		return COMP_GOAL_NONE;
	}
	if ( !bs->comp.post || bs->comp.postArea != goal->areanum
		|| ( bs->comp.postUntil && level.time > bs->comp.postUntil ) ) {
		// time to go and see to oneself, which is id's idea
		if ( bs->comp.post && bs->comp.postArea == goal->areanum ) {
			bs->defendaway_time = FloatTime() + 2 + 3 * random();
			bs->defendaway_range = 350;
		}
		bs->comp.post = BotComp_PickPost( bs, goal ) + 1;
		bs->comp.postArea = goal->areanum;
		bs->comp.postUntil = 0;
	}
	if ( !bs->comp.post ) {
		return COMP_GOAL_NONE;
	}

	spot = &compSpots[ bs->comp.post - 1 ];
	if ( Distance( spot->origin, bs->origin ) > 60 ) {
		return BotComp_SpotGoal( spot->origin, spot->area, goal );
	}
	if ( !bs->comp.postUntil ) {
		if ( bs->ordered && bs->comp.postOrder != bs->teamgoal_time ) {
			bs->comp.postOrder = bs->teamgoal_time;
			BotComp_Say( bs, SAY_INPOSITION, bs->decisionmaker );
		}
		bs->comp.postUntil = level.time + 1000 * ( role->perchTime ? 8 + 6 * random() : 1 + 2 * random() );
	}
	// mostly the way they'll come from, now and then at what it's all about
	if ( random() < bs->thinktime * 0.8f ) {
		if ( random() < 0.3f ) {
			VectorSubtract( goal->origin, bs->origin, dir );
			vectoangles( dir, angles );
			angles[PITCH] = 0;
		} else {
			VectorSet( angles, 0, spot->viewYaw + crandom() * 60, 0 );
		}
		VectorCopy( angles, bs->ideal_viewangles );
	}
	return COMP_GOAL_WAIT;
}

/*
=======================================================================

NOT THE SAME WAY EVERY TIME

=======================================================================
*/

/*
=================
BotComp_Detour

The engine only ever knows the shortest way. Every now and then goes by way of some
other part of the map, as long as it's no more than that much longer. The key tells one
trip from the next.
=================
*/
qboolean BotComp_Detour( bot_state_t *bs, int tfl, bot_goal_t *goal, int key, float most ) {
	const compSpot_t	*spot;
	int					i, direct, there, on, count;

	if ( bs->enemy >= 0 || !bs->areanum ) {
		return qfalse;
	}

	if ( bs->comp.viaKey != key ) {
		bs->comp.viaKey = key;
		bs->comp.viaSpot = 0;
		direct = trap_AAS_AreaTravelTimeToGoalArea( bs->areanum, bs->origin, goal->areanum, tfl );
		if ( direct < 300 ) {
			return qfalse;
		}
		count = 1;		// straight there is as good as any of them
		for ( i = 0 ; i < numCompSpots ; i++ ) {
			spot = &compSpots[i];
			there = trap_AAS_AreaTravelTimeToGoalArea( bs->areanum, bs->origin, spot->area, tfl );
			if ( there < 150 || there > direct * most ) {
				continue;
			}
			on = trap_AAS_AreaTravelTimeToGoalArea( spot->area, (float *)spot->origin, goal->areanum, tfl );
			if ( on < 100 || there + on > direct * most ) {
				continue;
			}
			count++;
			if ( random() * count < 1 ) {
				bs->comp.viaSpot = i + 1;
				bs->comp.viaUntil = level.time + 2000 + there * 15;
			}
		}
	}

	if ( !bs->comp.viaSpot ) {
		return qfalse;
	}
	spot = &compSpots[ bs->comp.viaSpot - 1 ];
	if ( level.time > bs->comp.viaUntil || Distance( spot->origin, bs->origin ) < 200 ) {
		bs->comp.viaSpot = 0;
		return qfalse;
	}
	BotComp_SpotGoal( spot->origin, spot->area, goal );
	return qtrue;
}

/*
=================
BotComp_Huntable
=================
*/
static qboolean BotComp_Huntable( bot_state_t *bs, const gentity_t *ent ) {
	if ( !ent->inuse || !ent->client || ent->health <= 0 || ent->s.number == bs->client
		|| ent->client->pers.connected != CON_CONNECTED || ent->client->sess.sessionTeam == TEAM_SPECTATOR
		|| ent->client->ps.pm_type != PM_NORMAL || ( ent->flags & FL_NOTARGET ) || G_FreezeIsFrozen( ent ) ) {
		return qfalse;
	}
	return !BotSameTeam( bs, ent->s.number );
}

/*
=================
BotComp_HuntGoal

Nothing to pick up, so what is left is the other side. Somebody different every now and
then, rather whoever is near.
=================
*/
compGoal_t BotComp_HuntGoal( bot_state_t *bs, int tfl, bot_goal_t *goal ) {
	gentity_t	*ent;
	float		weight, total;
	int			i, area, time;

	ent = bs->comp.hunted ? &g_entities[ bs->comp.hunted - 1 ] : NULL;
	if ( !ent || level.time > bs->comp.huntUntil || !BotComp_Huntable( bs, ent ) ) {
		bs->comp.hunted = 0;
		total = 0;
		for ( i = 0 ; i < level.maxclients ; i++ ) {
			ent = &g_entities[i];
			if ( !BotComp_Huntable( bs, ent ) ) {
				continue;
			}
			area = trap_BotReachabilityArea( ent->r.currentOrigin, i );
			time = area ? trap_AAS_AreaTravelTimeToGoalArea( bs->areanum, bs->origin, area, tfl ) : 0;
			if ( !time ) {
				continue;
			}
			weight = ( BotComp_CalledOut( bs, i ) ? 3.0f : 1.0f ) / ( time + 300 );
			total += weight;
			if ( random() * total < weight ) {
				bs->comp.hunted = i + 1;
			}
		}
		if ( !bs->comp.hunted ) {
			return COMP_GOAL_NONE;
		}
		bs->comp.huntUntil = level.time + 8000 + (int)( random() * 8000 );
		bs->comp.viaKey = 0;
		ent = &g_entities[ bs->comp.hunted - 1 ];
	}

	area = trap_BotReachabilityArea( ent->r.currentOrigin, ent->s.number );
	if ( !area ) {
		return COMP_GOAL_NONE;		// midair, most likely
	}
	BotComp_SpotGoal( ent->r.currentOrigin, area, goal );
	BotComp_Detour( bs, tfl, goal, -bs->comp.hunted, 1.6f );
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
