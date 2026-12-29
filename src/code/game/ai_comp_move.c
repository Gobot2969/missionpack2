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
BotComp_FlyThrough

Where somebody starting like this comes down. qfalse if that is nowhere good, or
into a wall straight away if there is a choice about it.
=================
*/
static qboolean BotComp_FlyThrough( int clientNum, const vec3_t start, const vec3_t speed, vec3_t land, qboolean choice ) {
	vec3_t		origin, velocity, next;
	trace_t		trace;
	int			i;

	VectorCopy( start, origin );
	VectorCopy( speed, velocity );
	for ( i = 0 ; i < 18 ; i++ ) {
		VectorMA( origin, 0.08f, velocity, next );
		next[2] -= 0.5f * g_gravity.value * 0.08f * 0.08f;
		velocity[2] -= g_gravity.value * 0.08f;

		trap_Trace( &trace, origin, hopMins, hopMaxs, next, clientNum, MASK_PLAYERSOLID );
		if ( trace.startsolid ) {
			return qfalse;
		}
		VectorCopy( trace.endpos, origin );
		if ( trace.fraction < 1 ) {
			if ( trace.plane.normal[2] >= MIN_WALK_NORMAL ) {
				VectorCopy( origin, land );
				// a long way down hurts, and is hard to get back up from
				if ( choice && land[2] < start[2] - 180 ) {
					return qfalse;
				}
				next[0] = land[0];
				next[1] = land[1];
				next[2] = land[2] - 20;
				return !( trap_PointContents( next, clientNum ) & ( CONTENTS_LAVA | CONTENTS_SLIME | CONTENTS_NODROP ) );
			}
			if ( choice && i < 3 ) {
				return qfalse;
			}
			// slides along the wall or bumps its head
			VectorMA( velocity, -1.01f * DotProduct( velocity, trace.plane.normal ), trace.plane.normal, velocity );
		}
	}
	return qfalse;
}

/*
=================
BotComp_FloorAhead

Is there still something to stand on after sliding on for a bit?
=================
*/
static qboolean BotComp_FloorAhead( int clientNum, const vec3_t start, const vec3_t speed ) {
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
	if ( trace.fraction >= 1 ) {
		return qfalse;
	}
	VectorCopy( trace.endpos, to );
	to[2] -= 20;
	return !( trap_PointContents( to, clientNum ) & ( CONTENTS_LAVA | CONTENTS_SLIME | CONTENTS_NODROP ) );
}

/*
=================
BotComp_GoodJump

There has to be a landing, and then room to stop or to jump again.
=================
*/
static qboolean BotComp_GoodJump( int clientNum, const vec3_t start, const vec3_t velocity ) {
	vec3_t	speed, land, next;

	VectorCopy( velocity, speed );
	speed[2] = JUMP_VELOCITY;
	if ( !BotComp_FlyThrough( clientNum, start, speed, land, qtrue ) ) {
		return qfalse;
	}
	return ( BotComp_FloorAhead( clientNum, land, velocity ) || BotComp_FlyThrough( clientNum, land, speed, next, qtrue ) );
}

/*
=================
BotComp_WayClear
=================
*/
static qboolean BotComp_WayClear( int clientNum, const vec3_t start, const vec3_t end ) {
	static const vec3_t	mins = { -15, -15, -6 };
	vec3_t				to;
	trace_t				trace;

	VectorCopy( end, to );
	if ( to[2] < start[2] ) {
		to[2] = start[2];
	}
	trap_Trace( &trace, start, mins, hopMaxs, to, clientNum, MASK_PLAYERSOLID & ~CONTENTS_BODY );
	return ( !trace.startsolid && trace.fraction >= 1 );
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
		|| g_entities[bs->client].waterlevel > 1 ) {
		bs->comp.hopTime = 0;
		return;
	}
	bs->comp.hopGoal = goal->areanum;
	// halfway through a jump it's about what to do after it
	if ( ps->groundEntityNum == ENTITYNUM_NONE ) {
		if ( bs->comp.hopTime && BotComp_FlyThrough( bs->client, ps->origin, ps->velocity, land, qfalse ) ) {
			BotComp_FindTarget( bs, land );
		}
		return;
	}

	bs->comp.hopTime = 0;
	if ( BotComp_FindTarget( bs, ps->origin ) ) {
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
BotComp_MoveCommand

Called every frame with the finished command, and changes it if there is a plan.
=================
*/
void BotComp_MoveCommand( bot_state_t *bs, usercmd_t *cmd ) {
	playerState_t	*ps = &g_entities[bs->client].client->ps;
	vec3_t			want, dir, velocity, angles, forward, right, land;
	float			speed, dist, seconds, along, f, r, m;
	qboolean		grounded, touchdown, jump;

	grounded = ( ps->groundEntityNum != ENTITYNUM_NONE );
	touchdown = ( grounded && bs->comp.landTime == level.previousTime );
	if ( !grounded ) {
		bs->comp.landTime = level.time;
	}
	// straight after landing the last plan has to do, waiting for the next one costs all the speed
	if ( !bs->comp.hopTime || level.time - bs->comp.hopTime > ( grounded && level.time - bs->comp.landTime > 150 ? 250 : 1200 )
		|| ps->pm_type != PM_NORMAL || ( ps->pm_flags & ( PMF_TIME_KNOCKBACK | PMF_TIME_WATERJUMP | PMF_GRAPPLE_PULL ) ) ) {
		return;
	}
	bs->comp.hopSkill = BotComp_HopSkill();
	if ( bs->comp.hopSkill <= 0 ) {
		return;
	}

	if ( touchdown ) {
		BotComp_FindTarget( bs, ps->origin );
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
			jump = BotComp_GoodJump( bs->client, ps->origin, velocity );
		}
		if ( !jump && speed > ps->speed * 1.05f ) {
			if ( BotComp_FloorAhead( bs->client, ps->origin, velocity ) ) {
				return;		// can't go on like this, let the engine find its feet
			}
			VectorScale( velocity, -1 / speed, dir );
		} else
		if ( !jump && !BotComp_FlyThrough( bs->client, ps->origin, velocity, land, qfalse ) ) {
			return;		// no floor to run on that way either
		}
	} else {
		BotComp_StrafeDir( bs, velocity, want, pm_airaccelerate * seconds * ps->speed, ps->speed, dir );
		// overshooting something: hold back
		if ( ps->velocity[2] < 0 && !BotComp_FlyThrough( bs->client, ps->origin, ps->velocity, land, qfalse ) ) {
			VectorCopy( want, dir );
			if ( speed > 1 && along > 0 ) {
				VectorScale( velocity, -1 / speed, dir );
			}
		}
	}

	VectorSet( angles, 0, bs->viewangles[YAW], 0 );
	AngleVectors( angles, forward, right, NULL );
	f = DotProduct( forward, dir );
	r = DotProduct( right, dir );
	m = fabs( f ) > fabs( r ) ? fabs( f ) : fabs( r );
	if ( m <= 0 ) {
		return;
	}
	cmd->forwardmove = 127 * f / m;
	cmd->rightmove = 127 * r / m;
	cmd->upmove = ( jump && !( ps->pm_flags & PMF_JUMP_HELD ) ) ? 127 : 0;
	cmd->buttons &= ~BUTTON_WALKING;
}
