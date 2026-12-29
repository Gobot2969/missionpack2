// By Dimmskii
//
// ai_comp_move.c -- how competitive bots get around
//
// The engine still finds the way. In between it only ever runs, so here we take over
// the controls wherever the way ahead allows it and jump like a player would: circle
// jump to start with, then strafe jumps, one after the other without touching the
// ground for longer than it takes to jump again.
//
// Jumps are flown through beforehand. If there is no floor to land on, or the wrong
// sort, the engine keeps the controls. Which also means that where there is a floor to
// land on across a gap, they take the gap.
//
// Where hurting oneself is off, rockets are for getting around as well.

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
#include "bg_local.h"

// Ways of travelling that need the engine's own footwork
#define TFL_CAREFUL		( TFL_CROUCH | TFL_BARRIERJUMP | TFL_JUMP | TFL_LADDER | TFL_SWIM | TFL_WATERJUMP \
						| TFL_TELEPORT | TFL_ELEVATOR | TFL_ROCKETJUMP | TFL_BFGJUMP | TFL_GRAPPLEHOOK \
						| TFL_DOUBLEJUMP | TFL_RAMPJUMP | TFL_STRAFEJUMP | TFL_JUMPPAD | TFL_WATER \
						| TFL_SLIME | TFL_LAVA | TFL_FUNCBOB )

static const vec3_t	hopMins = { -15, -15, -24 };
static const vec3_t	hopMaxs = { 15, 15, 32 };

/*
=================
BotComp_DeadlySpot

Standing here, or falling onto here from as high as that, is the end of it.
=================
*/
static qboolean BotComp_DeadlySpot( int clientNum, const vec3_t spot, float top ) {
	vec3_t	mins, maxs;
	int		touch[32];
	int		i, count;

	VectorCopy( spot, mins );
	mins[2] -= 20;
	if ( trap_PointContents( mins, clientNum ) & ( CONTENTS_LAVA | CONTENTS_SLIME | CONTENTS_NODROP ) ) {
		return qtrue;
	}

	// some pits have a floor, and something above it that kills
	VectorAdd( spot, hopMins, mins );
	VectorAdd( spot, hopMaxs, maxs );
	maxs[2] = MAX( maxs[2], top );
	count = trap_EntitiesInBox( mins, maxs, touch, ARRAY_LEN( touch ) );
	for ( i = 0 ; i < count ; i++ ) {
		if ( g_entities[touch[i]].classname && !Q_stricmp( g_entities[touch[i]].classname, "trigger_hurt" ) ) {
			return qtrue;
		}
	}
	return qfalse;
}

/*
=================
BotComp_FlyThrough

Where somebody starting like this comes down, and after how many hundredths of a second.
0 if that is nowhere good, or into a wall straight away if there is a choice about it.
=================
*/
int BotComp_FlyThrough( int clientNum, const vec3_t start, const vec3_t speed, vec3_t land, qboolean choice ) {
	vec3_t		origin, velocity, next;
	trace_t		trace;
	int			i;

	VectorCopy( start, origin );
	VectorCopy( speed, velocity );
	for ( i = 0 ; i < 30 ; i++ ) {
		VectorMA( origin, 0.08f, velocity, next );
		next[2] -= 0.5f * g_gravity.value * 0.08f * 0.08f;
		velocity[2] -= g_gravity.value * 0.08f;

		trap_Trace( &trace, origin, hopMins, hopMaxs, next, clientNum, MASK_PLAYERSOLID );
		if ( trace.startsolid ) {
			return 0;
		}
		VectorCopy( trace.endpos, origin );
		if ( trace.fraction < 1 ) {
			if ( trace.plane.normal[2] >= MIN_WALK_NORMAL ) {
				VectorCopy( origin, land );
				// a long way down hurts, and is hard to get back up from
				if ( choice && land[2] < start[2] - 180 ) {
					return 0;
				}
				return BotComp_DeadlySpot( clientNum, land, start[2] - 100 ) ? 0 : ( i + 1 ) * 8;
			}
			if ( choice && i < 3 ) {
				return 0;
			}
			// slides along the wall or bumps its head
			VectorMA( velocity, -1.01f * DotProduct( velocity, trace.plane.normal ), trace.plane.normal, velocity );
		}
	}
	return 0;
}

/*
=================
BotComp_FloorAhead

Is there still something to stand on after going on like that for a bit? Being able to
drop down somewhere safe will do unless it has to be right there.
=================
*/
qboolean BotComp_FloorAhead( int clientNum, const vec3_t start, const vec3_t speed, qboolean near ) {
	vec3_t	from, to;
	trace_t	trace;

	VectorCopy( start, from );
	from[2] += 18;	// a step
	VectorMA( from, 0.2f, speed, to );
	to[2] = from[2];
	trap_Trace( &trace, from, hopMins, hopMaxs, to, clientNum, MASK_PLAYERSOLID );
	VectorCopy( trace.endpos, from );
	VectorCopy( from, to );
	to[2] -= 100;
	trap_Trace( &trace, from, hopMins, hopMaxs, to, clientNum, MASK_PLAYERSOLID );
	if ( trace.fraction < 1 ) {
		return !BotComp_DeadlySpot( clientNum, trace.endpos, from[2] );
	}
	if ( near ) {
		return qfalse;
	}
	VectorCopy( speed, to );
	to[2] = 0;
	return ( BotComp_FlyThrough( clientNum, from, to, from, qfalse ) != 0 );
}

/*
=================
BotComp_SafeFlight

There has to be a landing, and then room to stop or to jump again.
=================
*/
qboolean BotComp_SafeFlight( int clientNum, const vec3_t start, const vec3_t velocity, qboolean choice ) {
	vec3_t	speed, land, next;

	if ( !BotComp_FlyThrough( clientNum, start, velocity, land, choice ) ) {
		return qfalse;
	}
	VectorCopy( velocity, speed );
	speed[2] = 0;
	if ( BotComp_FloorAhead( clientNum, land, speed, qtrue ) ) {
		return qtrue;
	}
	speed[2] = JUMP_VELOCITY;
	return ( BotComp_FlyThrough( clientNum, land, speed, next, qtrue ) != 0 );
}

/*
=================
BotComp_WayClear

Goes along the floor in small steps, so that a lip too high to step onto counts. Gaps
don't, those are for jumping.
=================
*/
static qboolean BotComp_WayClear( int clientNum, const vec3_t start, const vec3_t end ) {
	vec3_t		dir, at, up, next, down;
	trace_t		trace;
	float		left, step;
	int			mask = MASK_PLAYERSOLID & ~CONTENTS_BODY;

	VectorSubtract( end, start, dir );
	dir[2] = 0;
	left = VectorNormalize( dir );

	// most of what is in the way is in the way of this as well, and that's a lot cheaper
	VectorCopy( start, at );
	at[2] += 18;
	VectorCopy( end, next );
	next[2] = MAX( start[2], end[2] ) + 18;
	trap_Trace( &trace, at, hopMins, hopMaxs, next, clientNum, mask );
	if ( trace.startsolid || ( trace.fraction < 1 && trace.plane.normal[2] < MIN_WALK_NORMAL ) ) {
		return qfalse;
	}

	VectorCopy( start, at );
	while ( left > 0 ) {
		step = MIN( left, 32 );
		left -= step;

		VectorCopy( at, up );
		up[2] += 18;	// a step
		VectorMA( up, step, dir, next );
		trap_Trace( &trace, up, hopMins, hopMaxs, next, clientNum, mask );
		if ( trace.fraction < 1 && !trace.startsolid && trace.plane.normal[2] >= MIN_WALK_NORMAL ) {
			// up a slope
			up[2] += 24;
			next[2] += 24;
			trap_Trace( &trace, up, hopMins, hopMaxs, next, clientNum, mask );
		}
		if ( trace.startsolid || trace.fraction < 1 ) {
			return qfalse;
		}
		VectorCopy( next, down );
		down[2] = at[2] - 64;
		trap_Trace( &trace, next, hopMins, hopMaxs, down, clientNum, mask );
		if ( trace.fraction < 1 ) {
			VectorCopy( trace.endpos, at );
		} else {
			at[0] = next[0];
			at[1] = next[1];
		}
	}
	return ( fabs( at[2] - end[2] ) < 64 || at[2] > end[2] );
}

/*
=================
BotComp_FindTarget

How far along the way from here the bot can simply make for in a straight line, up to
where it gets tricky. Leaves the last target alone if there is none.
=================
*/
static qboolean BotComp_FindTarget( bot_state_t *bs, vec3_t from ) {
	static const int	ahead[] = { 350, 240, 160, 100, 50 };	// hundredths of a second, walking
	aas_predictroute_t	route;
	int					i, area;

	area = trap_BotReachabilityArea( from, bs->client );
	if ( !area ) {
		return qfalse;
	}
	for ( i = 0 ; i < ARRAY_LEN( ahead ) ; i++ ) {
		trap_AAS_PredictRoute( &route, area, from, bs->comp.hopGoal, bs->tfl, 40, ahead[i],
			RSE_USETRAVELTYPE, 0, TFL_CAREFUL, 0 );
		if ( route.stopevent == RSE_NOROUTE ) {
			return qfalse;
		}
		if ( !i ) {
			bs->comp.hopRoom = Distance( from, route.endpos );
			bs->comp.hopEnds = ( route.stopevent == RSE_NONE && route.endarea == bs->comp.hopGoal );
		}
		if ( Distance( from, route.endpos ) < 120 ) {
			return qfalse;
		}
		if ( BotComp_WayClear( bs->client, from, route.endpos ) ) {
			VectorCopy( route.endpos, bs->comp.hopTarget );
			bs->comp.hopTime = level.time;
			return qtrue;
		}
	}
	return qfalse;
}

/*
=================
BotComp_FreeRockets

Rocket jumps that cost nothing but the rocket, with rockets to spare.
=================
*/
qboolean BotComp_FreeRockets( bot_state_t *bs ) {
	int		ammo;

	if ( !g_noSelfDamage.integer && !GT_IsArenaGame( g_gametype.integer ) ) {
		return qfalse;
	}
	if ( BotComp_RocketSkill() <= 0 || !bot_rocketjump.integer || !( bs->cur_ps.stats[STAT_WEAPONS] & ( 1 << WP_ROCKET_LAUNCHER ) ) ) {
		return qfalse;
	}
	ammo = bs->cur_ps.ammo[WP_ROCKET_LAUNCHER];
	return ( ammo < 0 || ammo > Com_Clamp( 3, 10, g_startingAmmo_rl.integer / 3 ) );
}

/*
=================
BotComp_SolidFloor

The world, or something that never moves either.
=================
*/
qboolean BotComp_SolidFloor( int entityNum ) {
	return ( entityNum == ENTITYNUM_WORLD || ( entityNum >= MAX_CLIENTS && entityNum < ENTITYNUM_WORLD
		&& g_entities[entityNum].classname && !Q_stricmp( g_entities[entityNum].classname, "func_static" ) ) );
}

/*
=================
BotComp_RocketKick

What jumping and shooting that way does to somebody, going by G_RadiusDamage.
=================
*/
static qboolean BotComp_RocketKick( int clientNum, const vec3_t angles, vec3_t origin, vec3_t velocity ) {
	vec3_t	dir, start, end, kick;
	trace_t	trace;
	float	frame, dist, out, points;
	int		i;

	frame = ( level.time - level.previousTime ) / 1000.0f;
	velocity[2] = JUMP_VELOCITY;
	VectorMA( origin, frame, velocity, origin );

	AngleVectors( angles, dir, NULL, NULL );
	VectorCopy( origin, start );
	start[2] += DEFAULT_VIEWHEIGHT;
	VectorMA( start, 14, dir, start );
	VectorMA( start, 200, dir, end );
	trap_Trace( &trace, start, NULL, NULL, end, clientNum, MASK_SHOT );
	if ( trace.startsolid || trace.fraction >= 1 || !BotComp_SolidFloor( trace.entityNum ) || ( trace.surfaceFlags & SURF_NOIMPACT ) ) {
		return qfalse;
	}

	// it has 50 ms of flight behind it the moment it's fired
	dist = 200 * trace.fraction - 0.05f * g_velocity_rl.integer;
	while ( dist > 0 ) {
		VectorMA( origin, frame, velocity, origin );
		velocity[2] -= g_gravity.value * frame;
		dist -= MAX( 100, g_velocity_rl.integer ) * frame;
	}

	dist = 0;
	for ( i = 0 ; i < 3 ; i++ ) {
		out = MAX( origin[i] + hopMins[i] - 1 - trace.endpos[i], trace.endpos[i] - origin[i] - hopMaxs[i] - 1 );
		if ( out > 0 ) {
			dist += out * out;
		}
	}
	dist = sqrt( dist );
	if ( dist >= g_splashradius_rl.integer ) {
		return qfalse;
	}
	points = MIN( 200, g_splashdamage_rl.integer * ( 1 - dist / g_splashradius_rl.integer ) );

	VectorSubtract( origin, trace.endpos, kick );
	kick[2] += 24;
	VectorNormalize( kick );
	VectorMA( velocity, g_knockback.value * points / 200, kick, velocity );
	return qtrue;
}

/*
=================
BotComp_PlanRocketJump

Tries a few along the way and takes the one that saves the most time, or loses the least.
=================
*/
static qboolean BotComp_PlanRocketJump( bot_state_t *bs ) {
	static const float	pitches[] = { 85, 70, 55, 42 };
	static const int	ahead[] = { 600, 400, 250, 150 };
	playerState_t		*ps = &g_entities[bs->client].client->ps;
	aas_predictroute_t	route;
	vec3_t				origin, velocity, angles, land;
	float				yaw, lastYaw, saved, best, speed, before;
	int					i, j, area, landArea, now, then, flight;

	// the rockets are for them first
	if ( ( bs->enemy >= 0 && level.time - bs->comp.seenTime < 1000 ) || !BotComp_FreeRockets( bs ) ) {
		return qfalse;
	}
	if ( bs->enemy < 0 && bs->weaponnum != WP_ROCKET_LAUNCHER ) {
		bs->weaponnum = WP_ROCKET_LAUNCHER;
		trap_EA_SelectWeapon( bs->client, bs->weaponnum );
	}
	if ( ps->weapon != WP_ROCKET_LAUNCHER || ps->weaponTime > 0 || ps->weaponstate != WEAPON_READY
		|| ( ps->pm_flags & ( PMF_JUMP_HELD | PMF_DUCKED | PMF_RESPAWNED | PMF_NOSHOOT ) ) || ps->powerups[PW_QUAD]
		|| random() > BotComp_RocketSkill() ) {
		return qfalse;
	}

	area = trap_BotReachabilityArea( ps->origin, bs->client );
	now = area ? trap_AAS_AreaTravelTimeToGoalArea( area, ps->origin, bs->comp.hopGoal, bs->tfl ) : 0;
	if ( now < 200 ) {
		return qfalse;
	}

	before = sqrt( ps->velocity[0] * ps->velocity[0] + ps->velocity[1] * ps->velocity[1] );
	best = -30;		// hundredths of a second. a bit slower is fine, a lot costs fights
	lastYaw = 999;
	for ( i = 0 ; i < ARRAY_LEN( ahead ) ; i++ ) {
		trap_AAS_PredictRoute( &route, area, ps->origin, bs->comp.hopGoal, bs->tfl, 60, ahead[i], 0, 0, 0, 0 );
		VectorSubtract( route.endpos, ps->origin, land );
		yaw = vectoyaw( land );
		if ( fabs( AngleSubtract( yaw, lastYaw ) ) < 8 && lastYaw < 999 ) {
			continue;
		}
		lastYaw = yaw;
		for ( j = 0 ; j < ARRAY_LEN( pitches ) ; j++ ) {
			// shot backwards at the floor it pushes forward
			VectorSet( angles, pitches[j], AngleNormalize360( yaw + 180 ), 0 );
			VectorCopy( ps->origin, origin );
			VectorCopy( ps->velocity, velocity );
			if ( !BotComp_RocketKick( bs->client, angles, origin, velocity ) ) {
				continue;
			}
			flight = BotComp_FlyThrough( bs->client, origin, velocity, land, qtrue );
			if ( !flight || !BotComp_FloorAhead( bs->client, land, velocity, qtrue ) ) {
				continue;
			}
			landArea = trap_BotReachabilityArea( land, bs->client );
			then = landArea ? trap_AAS_AreaTravelTimeToGoalArea( landArea, land, bs->comp.hopGoal, bs->tfl ) : 0;
			if ( !then || then >= now ) {
				continue;
			}
			// they'd be hopping otherwise, which is faster than what the engine reckons with
			saved = 0.75f * ( now - then ) - flight;
			// and what it's worth to arrive that fast
			speed = sqrt( velocity[0] * velocity[0] + velocity[1] * velocity[1] );
			saved += 0.1f * ( speed - MAX( before, ps->speed ) );
			if ( saved > best ) {
				best = saved;
				VectorCopy( angles, bs->comp.rocketAngles );
				VectorCopy( land, bs->comp.hopTarget );
				bs->comp.rocketTime = level.time;
				bs->comp.flightTime = level.time;
				bs->comp.hopTime = level.time;
			}
		}
	}
	return ( bs->comp.rocketTime == level.time );
}

/*
=================
BotComp_PlanMove

Called every think after the engine has decided where to go next.
=================
*/
void BotComp_PlanMove( bot_state_t *bs, bot_goal_t *goal, bot_moveresult_t *result ) {
	playerState_t		*ps = &g_entities[bs->client].client->ps;
	vec3_t			dir, land;

	if ( result->failure || result->blocked || ps->pm_type != PM_NORMAL
		|| ( result->flags & ( MOVERESULT_MOVEMENTVIEW | MOVERESULT_SWIMVIEW | MOVERESULT_WAITING | MOVERESULT_MOVEMENTWEAPON
			| MOVERESULT_ONTOPOFOBSTACLE | MOVERESULT_ONTOPOF_FUNCBOB | MOVERESULT_ONTOPOF_ELEVATOR | MOVERESULT_BLOCKEDBYAVOIDSPOT ) )
		|| g_entities[bs->client].waterlevel > 1
		|| ( ps->groundEntityNum != ENTITYNUM_NONE && !BotComp_SolidFloor( ps->groundEntityNum ) ) ) {	// lifts and such
		bs->comp.hopTime = 0;
		return;
	}
	bs->comp.hopGoal = goal->areanum;

	// not getting anywhere like this, so the engine is to have a go
	if ( level.time - bs->comp.stuckTime > 1000 ) {
		if ( level.time - bs->comp.stuckTime < 1500 && Distance( ps->origin, bs->comp.stuckSpot ) < 60 ) {
			bs->comp.hopShun = level.time + 2000;
		}
		bs->comp.stuckTime = level.time;
		VectorCopy( ps->origin, bs->comp.stuckSpot );
	}
	if ( bs->comp.hopShun > level.time ) {
		bs->comp.hopTime = 0;
		return;
	}
	if ( bs->comp.hookTime || BotComp_PlanHook( bs, qfalse ) ) {
		return;
	}
	// halfway through a jump it's about what to do after it
	if ( ps->groundEntityNum == ENTITYNUM_NONE ) {
		if ( bs->comp.hopTime && BotComp_FlyThrough( bs->client, ps->origin, ps->velocity, land, qfalse ) ) {
			BotComp_FindTarget( bs, land );
		}
		return;
	}

	bs->comp.hopTime = 0;
	if ( BotComp_PlanRocketJump( bs ) || BotComp_FindTarget( bs, ps->origin ) ) {
		return;
	}
	// the engine slows down for the last bit, but things are picked up just as well running
	if ( bs->comp.hopEnds && ( goal->flags & GFL_ITEM ) && Distance( ps->origin, goal->origin ) < 200
		&& BotComp_WayClear( bs->client, ps->origin, goal->origin ) ) {
		VectorSubtract( goal->origin, ps->origin, dir );
		dir[2] = 0;
		VectorNormalize( dir );
		VectorMA( goal->origin, 60, dir, bs->comp.hopTarget );
		bs->comp.hopRoom = 0;
		bs->comp.hopTime = level.time;
	}
}

/*
=================
BotComp_StrafeDir

The way to push that gains the most speed: as far off the way one is going as still
adds anything. On the ground that makes a circle jump, in the air a strafe jump.
=================
*/
static void BotComp_StrafeDir( bot_state_t *bs, const vec3_t velocity, const vec3_t want, float push, float most, vec3_t dir ) {
	float	speed, angle, moveYaw, off;

	speed = sqrt( velocity[0] * velocity[0] + velocity[1] * velocity[1] );
	if ( speed < 100 ) {
		VectorCopy( want, dir );
		return;
	}

	moveYaw = RAD2DEG( atan2( velocity[1], velocity[0] ) );
	off = AngleSubtract( RAD2DEG( atan2( want[1], want[0] ) ), moveYaw );

	// swing to whichever side brings it back in line
	if ( off > 3 ) {
		bs->comp.hopSide = 1;
	} else if ( off < -3 ) {
		bs->comp.hopSide = -1;
	} else if ( !bs->comp.hopSide ) {
		bs->comp.hopSide = ( rand() & 256 ) ? 1 : -1;
	}

	angle = ( most - push ) / speed;
	angle = Com_Clamp( 0, 1, angle );
	angle = RAD2DEG( atan2( sqrt( 1 - angle * angle ), angle ) );	// acos
	// it takes practice to hit the right angle
	angle *= bs->comp.hopSkill;
	if ( fabs( off ) > angle ) {
		angle = fabs( off ) > 100 ? 100 : fabs( off );	// never mind the speed, turn
	}

	angle = DEG2RAD( moveYaw + bs->comp.hopSide * angle );
	dir[0] = cos( angle );
	dir[1] = sin( angle );
	dir[2] = 0;
}

/*
=================
BotComp_PushCommand

Makes the command push that way, none at all for no direction.
=================
*/
static void BotComp_PushCommand( bot_state_t *bs, usercmd_t *cmd, const vec3_t dir ) {
	vec3_t	angles, forward, right;
	float	f, r, m;

	VectorSet( angles, 0, bs->viewangles[YAW], 0 );
	AngleVectors( angles, forward, right, NULL );
	f = DotProduct( forward, dir );
	r = DotProduct( right, dir );
	m = MAX( fabs( f ), fabs( r ) );
	cmd->forwardmove = m > 0 ? 127 * f / m : 0;
	cmd->rightmove = m > 0 ? 127 * r / m : 0;
	cmd->buttons &= ~BUTTON_WALKING;
}

/*
=================
BotComp_MindTheGap

Whoever came up with the command, it doesn't get to walk, jump or drift off to somewhere
deadly. id's fighting moves never look.
=================
*/
static void BotComp_MindTheGap( bot_state_t *bs, usercmd_t *cmd ) {
	playerState_t	*ps = &g_entities[bs->client].client->ps;
	vec3_t			angles, forward, right, dir, next, back;
	float			speed, seconds;

	if ( ps->pm_type != PM_NORMAL || g_entities[bs->client].waterlevel > 1 || ( ps->pm_flags & PMF_GRAPPLE_PULL ) ) {
		return;
	}
	speed = sqrt( ps->velocity[0] * ps->velocity[0] + ps->velocity[1] * ps->velocity[1] );
	VectorSet( angles, 0, bs->viewangles[YAW], 0 );
	AngleVectors( angles, forward, right, NULL );
	VectorScale( forward, cmd->forwardmove, dir );
	VectorMA( dir, cmd->rightmove, right, dir );
	VectorNormalize( dir );

	if ( ps->groundEntityNum != ENTITYNUM_NONE ) {
		VectorCopy( ps->origin, bs->comp.lastFloor );
		bs->comp.padFlight = qfalse;
		// just travelling at its own pace the engine knows what it's doing
		if ( bs->enemy < 0 && !bs->comp.hopTime && speed < ps->speed * 1.05f ) {
			return;
		}
		if ( cmd->upmove > 0 ) {
			VectorCopy( ps->velocity, next );
			next[2] = JUMP_VELOCITY;
			if ( BotComp_SafeFlight( bs->client, ps->origin, next, qfalse ) ) {
				return;
			}
			cmd->upmove = 0;
		}
		VectorCopy( ps->velocity, next );
		next[2] = 0;
		if ( speed > 100 && !BotComp_FloorAhead( bs->client, ps->origin, next, qfalse ) ) {
			VectorScale( next, -1 / speed, dir );
			BotComp_PushCommand( bs, cmd, dir );
			return;
		}
		VectorScale( dir, ps->speed, next );
		if ( !BotComp_FloorAhead( bs->client, ps->origin, next, qfalse ) ) {
			BotComp_PushCommand( bs, cmd, vec3_origin );
		}
		return;
	}

	if ( ps->velocity[2] > JUMP_VELOCITY + 30 && level.time - bs->comp.flightTime > 1000 ) {
		bs->comp.padFlight = qtrue;
	}
	if ( bs->comp.padFlight ) {
		return;
	}
	seconds = Com_Clamp( 0.008f, 0.066f, ( level.time - level.previousTime ) / 1000.0f );
	VectorMA( ps->velocity, pm_airaccelerate * seconds * ps->speed, dir, next );
	if ( BotComp_SafeFlight( bs->client, ps->origin, next, qfalse ) ) {
		return;
	}
	if ( BotComp_SafeFlight( bs->client, ps->origin, ps->velocity, qfalse ) ) {
		BotComp_PushCommand( bs, cmd, vec3_origin );
		return;
	}
	if ( BotComp_PlanHook( bs, qtrue ) ) {
		return;
	}
	// back to where there was a floor
	VectorSubtract( bs->comp.lastFloor, ps->origin, back );
	back[2] = 0;
	if ( VectorNormalize( back ) > 0 ) {
		BotComp_PushCommand( bs, cmd, back );
	}
}

/*
=================
BotComp_Hop
=================
*/
static void BotComp_Hop( bot_state_t *bs, usercmd_t *cmd ) {
	playerState_t	*ps = &g_entities[bs->client].client->ps;
	vec3_t			want, dir, velocity, next;
	float			speed, dist, seconds, along;
	int				i;
	qboolean		grounded, touchdown, jump;

	grounded = ( ps->groundEntityNum != ENTITYNUM_NONE );
	touchdown = ( grounded && bs->comp.landTime == level.previousTime );
	if ( !grounded ) {
		bs->comp.landTime = level.time;
	}
	// off a jump pad the engine knows where to steer
	if ( ps->velocity[2] > JUMP_VELOCITY + 30 && level.time - bs->comp.flightTime > 1000 ) {
		bs->comp.hopTime = 0;
	}
	// straight after landing the last plan has to do, waiting for the next one costs all the speed
	if ( !bs->comp.hopTime || level.time - bs->comp.hopTime > ( grounded && level.time - bs->comp.landTime > 150 ? 250 : 1200 )
		|| ps->pm_type != PM_NORMAL || ( ps->pm_flags & ( PMF_TIME_WATERJUMP | PMF_GRAPPLE_PULL ) )
		|| ( grounded && ( ps->pm_flags & PMF_TIME_KNOCKBACK ) ) ) {
		return;
	}
	bs->comp.hopSkill = BotComp_HopSkill();
	if ( bs->comp.hopSkill <= 0 ) {
		return;
	}

	// between two jumps there's no time to wait for the next think
	if ( touchdown && !BotComp_PlanRocketJump( bs ) ) {
		BotComp_FindTarget( bs, ps->origin );
	}
	if ( bs->comp.rocketTime == level.time ) {
		// turned around and back again before anybody notices
		for ( i = 0 ; i < 3 ; i++ ) {
			cmd->angles[i] = ANGLE2SHORT( bs->comp.rocketAngles[i] ) - ps->delta_angles[i];
		}
		cmd->buttons = ( cmd->buttons & ~BUTTON_WALKING ) | BUTTON_ATTACK;
		cmd->weapon = WP_ROCKET_LAUNCHER;
		cmd->forwardmove = -127;
		cmd->rightmove = 0;
		cmd->upmove = 127;
		return;
	}
	VectorSubtract( bs->comp.hopTarget, ps->origin, want );
	want[2] = 0;
	dist = VectorNormalize( want );
	if ( dist < 40 ) {
		return;
	}

	seconds = Com_Clamp( 0.008f, 0.066f, ( level.time - level.previousTime ) / 1000.0f );
	VectorCopy( ps->velocity, velocity );
	velocity[2] = 0;
	speed = VectorLength( velocity );
	along = DotProduct( velocity, want );
	if ( !grounded && along < 0 ) {
		return;		// flew past it
	}

	jump = qfalse;
	if ( grounded ) {
		// push the way a circle jump does, and go once that has done its bit
		VectorCopy( want, dir );
		if ( bs->comp.hopRoom > 200 ) {
			BotComp_StrafeDir( bs, velocity, want, pm_accelerate * seconds * ps->speed, ps->speed, dir );
		}
		// straight off again when still fast, turning is for in the air. nothing gets lost that way
		if ( bs->comp.hopRoom > 200 && ( speed > ps->speed * 1.12f ? along > speed * 0.5f
			: ( along > ps->speed * 0.8f && along > speed * 0.85f && level.time - bs->comp.landTime > 250
				&& dist > speed * 0.6f ) ) ) {
			VectorCopy( velocity, next );
			next[2] = JUMP_VELOCITY;
			jump = BotComp_SafeFlight( bs->client, ps->origin, next, qtrue );
		}
		if ( !jump && speed > ps->speed * 1.05f ) {
			return;		// can't go on like this, let the engine find its feet
		}
	} else {
		BotComp_StrafeDir( bs, velocity, want, pm_airaccelerate * seconds * ps->speed, ps->speed, dir );
	}

	BotComp_PushCommand( bs, cmd, dir );
	cmd->upmove = ( jump && !( ps->pm_flags & PMF_JUMP_HELD ) ) ? 127 : 0;
}

/*
=================
BotComp_MoveCommand

Called with the finished command every time the engine updates the bots. On a listen
server that's every frame drawn, and the game may not have moved on since the last one.
=================
*/
void BotComp_MoveCommand( bot_state_t *bs, usercmd_t *cmd ) {
	usercmd_t	before;
	vec3_t		angles, forward, right;

	if ( g_entities[bs->client].client->ps.pm_flags & PMF_FOLLOW ) {
		return;		// out of the round, that's somebody else's state
	}

	if ( bs->comp.cmdTime == level.time ) {
		// only the view has turned a bit
		if ( bs->comp.cmdOurs ) {
			BotComp_PushCommand( bs, cmd, bs->comp.cmdDir );
			cmd->upmove = bs->comp.cmdUp;
		}
		if ( g_grapple.integer ) {
			cmd->buttons = ( cmd->buttons & ~BUTTON_HOOK ) | ( bs->comp.cmdButtons & BUTTON_HOOK );
		}
		return;
	}

	before = *cmd;
	BotComp_Hop( bs, cmd );
	if ( bs->comp.rocketTime != level.time ) {
		BotComp_MindTheGap( bs, cmd );
	}
	BotComp_HookCommand( bs, cmd );

	// those two turn the view as well, and are quickly done
	if ( bs->comp.rocketTime == level.time || bs->comp.hookTime == level.time ) {
		return;
	}
	bs->comp.cmdTime = level.time;
	bs->comp.cmdOurs = ( cmd->forwardmove != before.forwardmove || cmd->rightmove != before.rightmove || cmd->upmove != before.upmove );
	VectorSet( angles, 0, bs->viewangles[YAW], 0 );
	AngleVectors( angles, forward, right, NULL );
	VectorScale( forward, cmd->forwardmove, bs->comp.cmdDir );
	VectorMA( bs->comp.cmdDir, cmd->rightmove, right, bs->comp.cmdDir );
	bs->comp.cmdUp = cmd->upmove;
	bs->comp.cmdButtons = cmd->buttons;
}
