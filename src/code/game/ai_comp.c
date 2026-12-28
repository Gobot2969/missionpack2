// By Dimmskii
//
// ai_comp.c -- competitive bots
//
// Bots added with skill 6 think here instead of in id's code, a decision at a
// time: the vanilla function asks its BotComp_ counterpart first and carries on
// as usual if that declines. What isn't listed in ai_comp.h is still vanilla.
//
// Decisions go by the rules in play (damage, reload, velocity, what the bot is
// carrying) rather than by gametype, so factories need no special cases.
//
// Cvars only these bots read start with bot_comp_.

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
#include "chars.h"
#include "inv.h"

static vmCvar_t	bot_comp_strength;

/*
=================
BotComp_RegisterCvars
=================
*/
void BotComp_RegisterCvars( void ) {
	trap_Cvar_Register( &bot_comp_strength, "bot_comp_strength", "50", CVAR_ARCHIVE );
}

/*
=================
BotComp_UpdateCvars
=================
*/
void BotComp_UpdateCvars( void ) {
	trap_Cvar_Update( &bot_comp_strength );
}

/*
=================
BotComp_Scale

Somewhere between the two values, by bot_comp_strength.
=================
*/
static float BotComp_Scale( float weakest, float strongest ) {
	return weakest + ( strongest - weakest ) * Com_Clamp( 0, 100, bot_comp_strength.value ) / 100.0f;
}


/*
=======================================================================

  WEAPONS

=======================================================================
*/

typedef struct {
	float	damage;			// a full direct hit, all pellets
	float	splash;
	float	radius;
	float	reload;			// msec
	float	speed;			// projectile speed, 0 for hitscan
	float	spread;			// hitscan spread, as the weapon code has it
	float	range;			// 0 for no limit
	qboolean	lobbed;		// falls with gravity
} compWeapon_t;

/*
=================
BotComp_WeaponInfo

What a weapon does under the current rules. Mirrors g_weapon.c and g_missile.c.
=================
*/
static qboolean BotComp_WeaponInfo( int weapon, compWeapon_t *info ) {
	memset( info, 0, sizeof( *info ) );

	switch ( weapon ) {
	case WP_GAUNTLET:
		info->damage = g_damage_g.integer;
		info->reload = weapon_reload_gauntlet.integer;
		info->range = 48;
		break;
	case WP_MACHINEGUN:
		info->damage = g_damage_mg.integer;
		info->reload = weapon_reload_mg.integer;
		info->spread = 200;
		break;
	case WP_SHOTGUN:
		info->damage = g_damage_sg.integer * g_sgPellets.integer;
		info->reload = weapon_reload_sg.integer;
		info->spread = g_sgPelletSpread.integer;
		break;
	case WP_GRENADE_LAUNCHER:
		info->damage = g_damage_gl.integer;
		info->splash = g_splashdamage_gl.integer;
		info->radius = g_splashradius_gl.integer;
		info->reload = weapon_reload_gl.integer;
		info->speed = 700;
		info->lobbed = qtrue;
		break;
	case WP_ROCKET_LAUNCHER:
		info->damage = g_damage_rl.integer;
		info->splash = g_splashdamage_rl.integer;
		info->radius = g_splashradius_rl.integer;
		info->reload = weapon_reload_rl.integer;
		info->speed = g_velocity_rl.integer;
		break;
	case WP_LIGHTNING:
		info->damage = g_damage_lg.integer;
		info->reload = weapon_reload_lg.integer;
		info->range = LIGHTNING_RANGE;
		break;
	case WP_RAILGUN:
		info->damage = g_damage_rg.integer;
		info->reload = weapon_reload_rg.integer;
		break;
	case WP_PLASMAGUN:
		info->damage = g_damage_pg.integer;
		info->splash = g_splashdamage_pg.integer;
		info->radius = g_splashradius_pg.integer;
		info->reload = weapon_reload_pg.integer;
		info->speed = 2000;
		break;
	case WP_BFG:
		info->damage = g_damage_bfg.integer;
		info->splash = g_splashdamage_bfg.integer;
		info->radius = g_splashradius_bfg.integer;
		info->reload = weapon_reload_bfg.integer;
		info->speed = 2000;
		break;
	case WP_NAILGUN:
		info->damage = g_damage_ng.integer * 15;
		info->reload = weapon_reload_ng.integer;
		info->speed = 1450;		// 555 to 2355
		info->spread = 500;
		break;
	case WP_PROX_LAUNCHER:
		info->damage = g_damage_pl.integer;
		info->splash = g_splashdamage_pl.integer;
		info->radius = g_splashradius_pl.integer;
		info->reload = weapon_reload_prox.integer;
		info->speed = 700;
		info->lobbed = qtrue;
		break;
	case WP_CHAINGUN:
		info->damage = g_damage_cg.integer;
		info->reload = weapon_reload_cg.integer;
		info->spread = 600;
		break;
	case WP_HMG:
		info->damage = g_damage_hmg.integer;
		info->reload = weapon_reload_hmg.integer;
		info->spread = 350;
		break;
	default:
		return qfalse;		// the hook is for travelling
	}

	if ( info->reload < 1 ) {
		info->reload = 1;
	}
	return qtrue;
}

/*
=================
BotComp_WeaponScore

Damage per second to expect at this distance. The constants are fitted to what
these bots really did with each weapon in logged matches, so measure again after
changing the aim below.
=================
*/
static float BotComp_WeaponScore( const compWeapon_t *info, float dist ) {
	float	hit, splash, width;

	if ( info->range && dist > info->range + 24 ) {
		return 0;
	}
	if ( info->range && info->range < 100 ) {
		// getting there and staying there is the hard part
		return info->damage * 0.25f * 1000.0f / info->reload;
	}

	splash = 0;
	hit = BotComp_Scale( 0.45f, 0.85f );
	if ( info->speed ) {
		// the longer it flies, the more time there is to sidestep it
		hit /= 1 + 6 * dist / info->speed;
		if ( info->lobbed ) {
			hit *= 0.4f;
		}
		splash = info->splash * hit * 0.6f * info->radius / 100.0f;
	}

	// how much of the cone a player fills
	width = info->spread / 8192.0f * dist;
	if ( !info->speed ) {
		width += dist * BotComp_Scale( 0.06f, 0.016f );
	}
	if ( width > 15 ) {
		hit *= 15 / width;
	}

	return ( info->damage * hit + splash ) * 1000.0f / info->reload;
}

/*
=================
BotComp_ChooseWeapon
=================
*/
qboolean BotComp_ChooseWeapon( bot_state_t *bs ) {
	compWeapon_t		info;
	aas_entityinfo_t	entinfo;
	vec3_t				dir;
	float				dist, score, bestScore, currentScore, seconds;
	int					i, best, ammo;

	if ( bs->cur_ps.weaponstate == WEAPON_RAISING || bs->cur_ps.weaponstate == WEAPON_DROPPING ) {
		return qfalse;
	}

	// carry something useful around while there's nobody to fight
	dist = 500;
	if ( bs->enemy >= 0 ) {
		BotEntityInfo( bs->enemy, &entinfo );
		VectorSubtract( entinfo.origin, bs->origin, dir );
		dist = VectorLength( dir );
	}

	best = WP_NONE;
	bestScore = currentScore = 0;
	for ( i = WP_GAUNTLET ; i < WP_NUM_WEAPONS ; i++ ) {
		if ( !( bs->cur_ps.stats[STAT_WEAPONS] & ( 1 << i ) ) || !BotComp_WeaponInfo( i, &info ) ) {
			continue;
		}
		ammo = bs->cur_ps.ammo[i];
		if ( !ammo ) {
			continue;
		}

		score = BotComp_WeaponScore( &info, dist );
		// about to run dry
		seconds = ammo * info.reload / 1000.0f;
		if ( ammo > 0 && seconds < 1.5f ) {
			score *= 0.4f + 0.4f * seconds;
		}
		// it would hurt us as much as them
		if ( info.splash && dist < info.radius && !g_noSelfDamage.integer ) {
			score *= 0.3f;
		}

		if ( i == bs->weaponnum ) {
			currentScore = score;
		}
		if ( score > bestScore ) {
			bestScore = score;
			best = i;
		}
	}

	if ( best == WP_NONE ) {
		return qfalse;
	}

	// switching takes time, so it has to be worth it
	if ( best != bs->weaponnum && currentScore > 0
		&& ( bestScore < currentScore * 1.3f || bs->comp.weaponTime > FloatTime() - 0.8f ) ) {
		best = bs->weaponnum;
	}

	if ( best != bs->weaponnum ) {
		bs->weaponnum = best;
		bs->weaponchange_time = FloatTime();
		bs->comp.weaponTime = FloatTime();
	}
	trap_EA_SelectWeapon( bs->client, bs->weaponnum );
	return qtrue;
}


/*
=======================================================================

  AIM

=======================================================================
*/

/*
=================
BotComp_ReactionTime

Seconds between seeing somebody and shooting at them.
=================
*/
float BotComp_ReactionTime( bot_state_t *bs ) {
	return BotComp_Scale( 0.75f, 0.15f );
}

/*
=================
BotComp_PredictEnemy

Where a shot fired now should meet the enemy.
=================
*/
static void BotComp_PredictEnemy( bot_state_t *bs, const aas_entityinfo_t *entinfo, const compWeapon_t *info, vec3_t spot ) {
	vec3_t			velocity, dir, mins, maxs, end;
	float			time;
	int				i;
	qboolean		airborne;
	bsp_trace_t		trace;

	VectorCopy( entinfo->origin, spot );
	if ( !info->speed || entinfo->update_time <= 0 ) {
		return;
	}

	VectorSubtract( entinfo->origin, entinfo->lastvisorigin, velocity );
	VectorScale( velocity, 1 / entinfo->update_time, velocity );
	if ( VectorLengthSquared( velocity ) > Square( 2000 ) ) {
		return;		// teleported
	}
	airborne = ( g_entities[ bs->enemy ].s.groundEntityNum == ENTITYNUM_NONE );
	if ( !airborne ) {
		velocity[2] = 0;
	}
	VectorScale( velocity, BotComp_Scale( 0.5f, 1 ), velocity );

	time = 0;
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorMA( entinfo->origin, time, velocity, spot );
		if ( airborne ) {
			spot[2] -= 0.5f * g_gravity.value * time * time;
		}
		VectorSubtract( spot, bs->eye, dir );
		time = VectorLength( dir ) / info->speed;
		if ( time > 1.5f ) {
			time = 1.5f;
		}
	}

	// they can't go through the world to get there
	VectorSet( mins, -15, -15, -20 );
	VectorSet( maxs, 15, 15, 20 );
	VectorCopy( spot, end );
	BotAI_Trace( &trace, (float *)entinfo->origin, mins, maxs, end, bs->enemy, MASK_PLAYERSOLID & ~CONTENTS_BODY );
	if ( !trace.startsolid ) {
		VectorCopy( trace.endpos, spot );
	}
}

/*
=================
BotComp_AimAtFeet

Moves the spot to the floor by the enemy when splash is sure to reach them there.
=================
*/
static void BotComp_AimAtFeet( bot_state_t *bs, const compWeapon_t *info, vec3_t spot ) {
	vec3_t		end, dir;
	bsp_trace_t	trace;

	if ( info->radius < 80 || info->lobbed || spot[2] > bs->origin[2] + 24 ) {
		return;
	}

	VectorCopy( spot, end );
	end[2] -= 64;
	BotAI_Trace( &trace, spot, NULL, NULL, end, bs->enemy, MASK_SOLID );
	if ( trace.fraction >= 1 || trace.startsolid ) {
		return;		// in the air, go for the body
	}
	VectorCopy( trace.endpos, end );
	end[2] += 1;

	VectorSubtract( end, bs->eye, dir );
	if ( VectorLengthSquared( dir ) < Square( info->radius + 20 ) ) {
		return;
	}
	BotAI_Trace( &trace, bs->eye, NULL, NULL, end, bs->client, MASK_SOLID );
	if ( trace.fraction >= 1 ) {
		VectorCopy( end, spot );
	}
}

/*
=================
BotComp_AimAtEnemy

Works out the ideal view every think; BotComp_ChangeViewAngles follows it in
between. The error wanders instead of jumping about, and is worse just after
spotting somebody and against anybody quick across the view.
=================
*/
qboolean BotComp_AimAtEnemy( bot_state_t *bs ) {
	aas_entityinfo_t	entinfo;
	compWeapon_t		info;
	bsp_trace_t			trace;
	vec3_t				spot, dir, angles;
	float				dist, time, amount, elapsed, turn;
	int					i;

	bs->comp.aimOwned = qfalse;

	// obelisks and people out of sight are for the vanilla code
	if ( bs->enemy < 0 || bs->enemy >= MAX_CLIENTS || !BotComp_WeaponInfo( bs->weaponnum, &info ) ) {
		return qfalse;
	}
	if ( !BotEntityVisible( bs->entitynum, bs->eye, bs->viewangles, 360, bs->enemy ) ) {
		return qfalse;
	}
	BotEntityInfo( bs->enemy, &entinfo );

	BotComp_PredictEnemy( bs, &entinfo, &info, spot );
	if ( info.radius ) {
		BotComp_AimAtFeet( bs, &info, spot );
	} else {
		spot[2] += 4;
	}

	BotAI_Trace( &trace, bs->eye, NULL, NULL, spot, bs->entitynum, MASK_SHOT );
	VectorCopy( trace.endpos, bs->aimtarget );

	VectorSubtract( spot, bs->eye, dir );
	dist = VectorLength( dir );
	if ( info.lobbed ) {
		// g_weapon.c throws these a little upwards already
		time = dist / info.speed;
		dir[2] += 0.5f * g_gravity.value * time * time - 0.2f * dist;
	}
	vectoangles( dir, angles );

	// how fast they cross the view
	elapsed = FloatTime() - bs->comp.aimTime;
	turn = 0;
	for ( i = 0 ; i < 2 ; i++ ) {
		if ( bs->comp.aimEnemy == bs->enemy && elapsed > 0.01f && elapsed < 0.5f ) {
			bs->comp.aimSpeed[i] = Com_Clamp( -360, 360, AngleSubtract( angles[i], bs->comp.aimAngles[i] ) / elapsed );
		} else if ( elapsed >= 0.5f || bs->comp.aimEnemy != bs->enemy ) {
			bs->comp.aimSpeed[i] = 0;
		}
		turn += fabs( bs->comp.aimSpeed[i] );
	}

	amount = BotComp_Scale( 8.0f, 0.6f ) * ( 1 + turn / BotComp_Scale( 60, 240 ) );
	time = FloatTime() - bs->enemysight_time;
	if ( time < 1 ) {
		amount *= 2 - time;
	}
	if ( entinfo.powerups & ( 1 << PW_INVIS ) ) {
		amount *= 4;
	}

	for ( i = 0 ; i < 2 ; i++ ) {
		bs->comp.aimError[i] = bs->comp.aimError[i] * 0.7f + crandom() * amount * ( i == PITCH ? 0.35f : 0.7f );
		bs->comp.aimAngles[i] = angles[i];
		bs->ideal_viewangles[i] = AngleMod( angles[i] + bs->comp.aimError[i] );
	}
	bs->ideal_viewangles[ROLL] = 0;

	bs->comp.aimTime = FloatTime();
	bs->comp.aimEnemy = bs->enemy;
	bs->comp.aimOwned = qtrue;
	return qtrue;
}

/*
=================
BotComp_ChangeViewAngles

Runs every frame. Turns fast when far off and settles onto the target, leading it
by its own speed between thinks.
=================
*/
qboolean BotComp_ChangeViewAngles( bot_state_t *bs, float thinktime ) {
	float	diff, step, most;
	int		i;

	if ( !bs->comp.aimOwned || bs->enemy < 0 || FloatTime() - bs->comp.aimTime > 0.25f ) {
		return qfalse;
	}

	most = BotComp_Scale( 270, 900 ) * thinktime;
	for ( i = 0 ; i < 2 ; i++ ) {
		bs->ideal_viewangles[i] += bs->comp.aimSpeed[i] * thinktime;
		diff = AngleSubtract( bs->ideal_viewangles[i], bs->viewangles[i] );
		step = Com_Clamp( 0, 1, BotComp_Scale( 8, 22 ) * thinktime ) * diff;
		bs->viewangles[i] = AngleMod( bs->viewangles[i] + Com_Clamp( -most, most, step ) );
		bs->ideal_viewangles[i] = AngleMod( bs->ideal_viewangles[i] );
	}
	if ( bs->viewangles[PITCH] > 180 ) {
		bs->viewangles[PITCH] -= 360;
	}
	trap_EA_View( bs->client, bs->viewangles );
	return qtrue;
}

/*
=================
BotComp_OnTarget

Whether the view has come round far enough to shoot. Weapons that take long to
reload are worth waiting for.
=================
*/
qboolean BotComp_OnTarget( bot_state_t *bs ) {
	compWeapon_t	info;
	float			limit, size;
	vec3_t			dir;

	if ( !bs->comp.aimOwned || !BotComp_WeaponInfo( bs->weaponnum, &info ) ) {
		return qtrue;
	}

	VectorSubtract( bs->aimtarget, bs->eye, dir );
	size = RAD2DEG( atan2( 20, VectorLength( dir ) + 1 ) );
	limit = size + ( info.reload >= 500 ? 2 : 8 );

	return ( fabs( AngleSubtract( bs->ideal_viewangles[YAW], bs->viewangles[YAW] ) ) < limit
		&& fabs( AngleSubtract( bs->ideal_viewangles[PITCH], bs->viewangles[PITCH] ) ) < limit );
}
