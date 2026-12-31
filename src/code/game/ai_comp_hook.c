// By Dimmskii
//
// ai_comp_hook.c -- how competitive bots use the grappling hook
//
// No map's aas file knows any ways for the hook, so they are found on the spot: look
// at a few places to hook onto, fly through being pulled there and thrown from various
// points along the line, and see if that beats hopping. The hook is on a button of its
// own, so the weapon stays in hand.
//
// It also gets them out of the void.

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

#define HOOK_REACH			1800
#define HOOK_SHORT			300		// not worth it below that
#define HOOK_TRIES			16
#define HOOK_NOWAY			99999.0f

static const vec3_t	hookMins = { -15, -15, -24 };
static const vec3_t	hookMaxs = { 15, 15, 32 };

/*
=================
BotComp_HookReady
=================
*/
static qboolean BotComp_HookReady( bot_state_t *bs ) {
	gentity_t	*ent = &g_entities[bs->client];

	return ( g_grapple.integer && g_grapplePull.integer > 0 && g_grappleSpeed.integer > 0
		&& ent->client->ps.weapon != WP_GRAPPLING_HOOK && ent->client->ps.pm_type == PM_NORMAL
		&& !bs->comp.hookTime && !ent->client->hook && ent->timestamp <= level.time
		&& !( ent->client->ps.pm_flags & PMF_RESPAWNED ) && BotComp_RocketSkill() > 0 );
}

/*
=================
BotComp_HookFlight

Being pulled from there to there: when to let go, and how long until the bot is where it
wants to be, in hundredths of a second. HOOK_NOWAY if it doesn't lead anywhere good.
=================
*/
static float BotComp_HookFlight( bot_state_t *bs, const vec3_t from, const vec3_t point, qboolean rescue, vec3_t release, vec3_t land ) {
	static const float	parts[] = { 0.35f, 0.65f, 1.0f };
	vec3_t				dir, velocity, end, spot;
	trace_t				trace;
	float				length, cost, best, pull, fall, reach;
	int					i, area, then, flight;

	VectorSubtract( point, from, dir );
	length = VectorNormalize( dir );
	// a little lower down as well, so it doesn't get caught under a ledge
	VectorCopy( from, end );
	end[2] -= 24;
	trap_Trace( &trace, end, hookMins, hookMaxs, point, bs->client, MASK_PLAYERSOLID );
	reach = trace.startsolid ? 1 : trace.fraction;
	trap_Trace( &trace, from, hookMins, hookMaxs, point, bs->client, MASK_PLAYERSOLID );
	if ( trace.startsolid ) {
		return HOOK_NOWAY;
	}
	reach = MIN( reach, trace.fraction );
	// the last bit is slow, and leaves no speed
	length = MIN( length * reach - 10, length - 110 );
	if ( length < ( rescue ? 40 : 150 ) ) {
		return HOOK_NOWAY;
	}

	pull = g_grapplePull.integer;
	VectorScale( dir, pull, velocity );
	best = HOOK_NOWAY;
	for ( i = 0 ; i < ARRAY_LEN( parts ) ; i++ ) {
		VectorMA( from, length * parts[i], dir, end );
		flight = BotComp_FlyThrough( bs->client, end, velocity, spot, qfalse );
		if ( !flight || ( !rescue && spot[2] < from[2] - 300 ) || !BotComp_FloorAhead( bs->client, spot, velocity, qtrue ) ) {
			continue;
		}
		area = trap_BotReachabilityArea( spot, bs->client );
		if ( !area ) {
			continue;
		}
		cost = 100 * length * parts[i] / pull + flight;
		if ( !rescue ) {
			then = trap_AAS_AreaTravelTimeToGoalArea( area, spot, bs->comp.hopGoal, bs->tfl );
			if ( !then ) {
				continue;
			}
			// as in BotComp_PlanRocketJump: hopping beats what the engine reckons with, and so does arriving fast
			fall = sqrt( Square( velocity[2] ) + 2 * g_gravity.value * MAX( 0, end[2] - spot[2] ) );
			if ( fall > 630 && !( g_dmflags.integer & DF_NO_FALLING ) && !GT_IsArenaGame( g_gametype.integer ) ) {
				cost += fall > 770 ? 200 : 100;		// lands hard, see EV_FALL_MEDIUM
			}
			cost += 0.75f * then - 0.05f * ( pull * sqrt( dir[0] * dir[0] + dir[1] * dir[1] ) - g_speed.value );
		}
		if ( cost < best ) {
			best = cost;
			VectorCopy( end, release );
			VectorCopy( spot, land );
		}
	}
	return best;
}

/*
=================
BotComp_PlanHook

Looks for somewhere to hook onto. Fires in the next frame if there is.
=================
*/
qboolean BotComp_PlanHook( bot_state_t *bs, qboolean rescue ) {
	playerState_t		*ps = &g_entities[bs->client].client->ps;
	aas_predictroute_t	route;
	trace_t				trace;
	vec3_t				start, end, dir, angles, at, land, release;
	float				yaw, cost, best, seconds;
	int					i, area, now, flight;
	qboolean			grounded;

	if ( !BotComp_HookReady( bs ) ) {
		return qfalse;
	}
	grounded = ( ps->groundEntityNum != ENTITYNUM_NONE );

	yaw = 0;
	best = HOOK_NOWAY;
	if ( !rescue ) {
		// the aim is for them first
		if ( ( bs->enemy >= 0 && level.time - bs->comp.seenTime < 1000 ) || random() > BotComp_RocketSkill() ) {
			return qfalse;
		}
		// how long it takes without
		flight = 0;
		VectorCopy( ps->origin, land );
		if ( !grounded ) {
			flight = BotComp_FlyThrough( bs->client, ps->origin, ps->velocity, land, qfalse );
			if ( !flight ) {
				return qfalse;
			}
		}
		area = trap_BotReachabilityArea( land, bs->client );
		now = area ? trap_AAS_AreaTravelTimeToGoalArea( area, land, bs->comp.hopGoal, bs->tfl ) : 0;
		if ( now < 200 ) {
			return qfalse;
		}
		best = flight + 0.75f * now - 30;

		trap_AAS_PredictRoute( &route, area, land, bs->comp.hopGoal, bs->tfl, 60, ( rand() & 256 ) ? 250 : 600, 0, 0, 0, 0 );
		VectorSubtract( route.endpos, ps->origin, dir );
		yaw = vectoyaw( dir );
	}

	for ( i = 0 ; i < HOOK_TRIES ; i++ ) {
		angles[YAW] = AngleNormalize360( rescue ? 360 * random() : yaw + 50 * crandom() );
		angles[PITCH] = rescue ? 20 - 90 * random() : -5 - 50 * random();
		angles[ROLL] = 0;
		AngleVectors( angles, dir, NULL, NULL );
		VectorCopy( ps->origin, start );
		start[2] += ps->viewheight;
		VectorMA( start, 14, dir, start );
		VectorMA( start, HOOK_REACH, dir, end );
		trap_Trace( &trace, start, NULL, NULL, end, bs->client, MASK_SHOT );
		if ( trace.startsolid || trace.fraction >= 1 || ( trace.surfaceFlags & SURF_NOIMPACT ) || !BotComp_SolidFloor( trace.entityNum ) ) {
			continue;
		}
		VectorCopy( trace.endpos, end );
		if ( !rescue && HOOK_REACH * trace.fraction < HOOK_SHORT ) {
			continue;
		}
		seconds = HOOK_REACH * trace.fraction / g_grappleSpeed.integer;

		// where it is by the time that holds, two frames for aiming and hitting included
		seconds += ( level.time - level.previousTime ) * 0.002f;
		VectorMA( ps->origin, seconds, ps->velocity, at );
		if ( !grounded ) {
			at[2] -= 0.5f * g_gravity.value * seconds * seconds;
		}
		trap_Trace( &trace, ps->origin, hookMins, hookMaxs, at, bs->client, MASK_PLAYERSOLID );
		VectorCopy( trace.endpos, at );

		cost = 100 * seconds + BotComp_HookFlight( bs, at, end, rescue, release, land );
		if ( cost < best ) {
			best = cost;
			bs->comp.hookTime = level.time;
			VectorCopy( angles, bs->comp.hookAngles );
		}
	}
	if ( bs->comp.hookTime != level.time ) {
		return qfalse;
	}
	bs->comp.hookPulled = 0;
	bs->comp.hookRescue = rescue;
	return qtrue;
}

/*
=================
BotComp_HookCommand

Called every frame with the finished command, to hold on or to let go. qtrue while the
hook does the moving.
=================
*/
qboolean BotComp_HookCommand( bot_state_t *bs, usercmd_t *cmd ) {
	gentity_t		*ent = &g_entities[bs->client];
	playerState_t	*ps = &ent->client->ps;
	vec3_t			dir, left;
	float			turn, forward, right;
	int				i;
	qboolean		letGo;

	if ( !g_grapple.integer ) {
		return qfalse;
	}
	cmd->buttons &= ~BUTTON_HOOK;		// id's bots nod with it
	if ( !bs->comp.hookTime ) {
		return qfalse;
	}
	if ( ps->pm_type != PM_NORMAL ) {
		bs->comp.hookTime = 0;
		return qfalse;
	}

	if ( bs->comp.hookTime == level.time ) {
		// Hook_Fire goes by the view of the frame before, so look there first and shoot in the
		// next frame. keeps going where it was going
		turn = DEG2RAD( bs->comp.hookAngles[YAW] - bs->viewangles[YAW] );
		forward = cmd->forwardmove;
		right = cmd->rightmove;
		cmd->forwardmove = Com_Clamp( -127, 127, forward * cos( turn ) - right * sin( turn ) );
		cmd->rightmove = Com_Clamp( -127, 127, forward * sin( turn ) + right * cos( turn ) );
		for ( i = 0 ; i < 3 ; i++ ) {
			cmd->angles[i] = ANGLE2SHORT( bs->comp.hookAngles[i] ) - ps->delta_angles[i];
		}
		bs->comp.hookFired = 0;
		return qfalse;
	}
	// this may well be called again before the game runs, see BotComp_MoveCommand
	if ( !bs->comp.hookFired || bs->comp.hookFired == level.time ) {
		bs->comp.hookFired = level.time;
		cmd->buttons |= BUTTON_HOOK;
		return qfalse;
	}

	if ( !ent->client->hook ) {
		bs->comp.hookTime = 0;		// went into the sky, or took too long
		return qfalse;
	}
	if ( !( ps->pm_flags & PMF_GRAPPLE_PULL ) ) {
		if ( level.time - bs->comp.hookTime < 1500 ) {
			cmd->buttons |= BUTTON_HOOK;
		} else {
			bs->comp.hookTime = 0;
		}
		return qfalse;
	}

	// being pulled
	letGo = qfalse;
	if ( !bs->comp.hookPulled ) {
		bs->comp.hookPulled = level.time;
		// never quite what was planned
		if ( BotComp_HookFlight( bs, ps->origin, ps->grapplePoint, bs->comp.hookRescue, bs->comp.hookRelease, bs->comp.hopTarget ) >= HOOK_NOWAY ) {
			VectorAdd( ps->origin, ps->grapplePoint, bs->comp.hookRelease );
			VectorScale( bs->comp.hookRelease, 0.5f, bs->comp.hookRelease );
			VectorCopy( ps->grapplePoint, bs->comp.hopTarget );
		}
	}
	bs->comp.flightTime = level.time;

	VectorSubtract( ps->grapplePoint, ps->origin, dir );
	VectorSubtract( bs->comp.hookRelease, ps->origin, left );
	VectorNormalize( dir );
	if ( ( DotProduct( left, dir ) < g_grapplePull.integer * ( level.time - level.previousTime ) * 0.0005f
			&& BotComp_SafeFlight( bs->client, ps->origin, ps->velocity, qfalse ) )
		|| ( level.time - bs->comp.hookPulled > 250 && VectorLength( ps->velocity ) < g_grapplePull.integer * 0.4f )
		|| level.time - bs->comp.hookPulled > 3000 ) {
		letGo = qtrue;
	}

	if ( letGo ) {
		bs->comp.hookTime = 0;
		bs->comp.hopTime = level.time;		// carry on from there
		return qfalse;
	}
	cmd->buttons |= BUTTON_HOOK;
	cmd->forwardmove = cmd->rightmove = cmd->upmove = 0;
	return qtrue;
}
