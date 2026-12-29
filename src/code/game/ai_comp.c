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
#include "ai_dmnet.h"
#include "chars.h"
#include "inv.h"

vmCvar_t	bot_comp_strength;

extern bot_state_t	*botstates[MAX_CLIENTS];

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
=================
BotComp_HopSkill

How well they jump about. Not at all at first, and all there is to it by strength 50.
=================
*/
float BotComp_HopSkill( void ) {
	return Com_Clamp( 0, 1, ( bot_comp_strength.value - 10 ) / 40.0f );
}

/*
=================
BotComp_RocketSkill

How often they see a rocket jump when there is one.
=================
*/
float BotComp_RocketSkill( void ) {
	return Com_Clamp( 0, 1, ( bot_comp_strength.value - 20 ) / 40.0f );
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
BotComp_WeaponTaste

What people on a public server like to have out, whatever the distance. On the
same scale as BotComp_WeaponScore.
=================
*/
static float BotComp_WeaponTaste( int weapon ) {
	switch ( weapon ) {
	case WP_BFG:				return 80;
	case WP_ROCKET_LAUNCHER:	return 60;
	case WP_RAILGUN:			return 55;
	case WP_SHOTGUN:
	case WP_CHAINGUN:			return 38;
	case WP_PLASMAGUN:
	case WP_LIGHTNING:
	case WP_HMG:				return 33;
	case WP_NAILGUN:			return 30;
	case WP_GRENADE_LAUNCHER:	return 25;
	case WP_MACHINEGUN:			return 18;
	default:					return 5;
	}
}

/*
=================
BotComp_WeaponAppeal

How much this bot wants to use a weapon at this distance. The weaker it is, the
more it goes by taste and the less by what works; the strongest only care for that,
which mostly means lightning up close and rail far off.
=================
*/
static float BotComp_WeaponAppeal( bot_state_t *bs, int weapon, const compWeapon_t *info, float dist ) {
	float	score, taste, fondness;

	score = BotComp_WeaponScore( info, dist );
	if ( score <= 0 ) {
		return 0;		// out of reach
	}
	taste = BotComp_Scale( 1, 0 );
	taste = 0.9f * taste * taste;
	score += ( BotComp_WeaponTaste( weapon ) - score ) * taste;

	// a role's favorite is an excuse for some and a habit for others
	fondness = 1 + ( BotComp_RoleFondness( bs, weapon, dist ) - 1 ) * BotComp_Scale( 1.3f, 0.7f );
	return score * fondness;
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

		score = BotComp_WeaponAppeal( bs, i, &info, dist );
		// about to run dry
		seconds = ammo * info.reload / 1000.0f;
		if ( ammo > 0 && seconds < 1.5f ) {
			score *= 0.4f + 0.4f * seconds;
		}
		// it would hurt us as much as them
		if ( info.splash && dist < info.radius && !g_noSelfDamage.integer && !GT_IsArenaGame( g_gametype.integer ) ) {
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
	return BotComp_Scale( 0.75f, 0.1f );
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
	bs->comp.seenTime = level.time;
	BotComp_CallOut( bs, bs->enemy, g_entities[bs->enemy].r.currentOrigin );
	VectorCopy( entinfo.origin, bs->comp.seenSpot );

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

	amount = BotComp_Scale( 8.0f, 0.45f ) * ( 1 + turn / BotComp_Scale( 60, 240 ) );
	amount *= BotComp_RolePractice( bs );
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
BotComp_AimAlong

Aims somewhere there is nobody to see, for the shot to end up at the spot.
=================
*/
void BotComp_AimAlong( bot_state_t *bs, const vec3_t angles, const vec3_t spot ) {
	VectorCopy( angles, bs->ideal_viewangles );
	bs->ideal_viewangles[YAW] += crandom() * BotComp_Scale( 6, 2 );
	VectorCopy( spot, bs->aimtarget );

	bs->comp.aimSpeed[0] = bs->comp.aimSpeed[1] = 0;
	bs->comp.aimTime = FloatTime();
	bs->comp.aimEnemy = -1;
	bs->comp.aimOwned = qtrue;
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

	if ( !bs->comp.aimOwned || FloatTime() - bs->comp.aimTime > 0.25f ) {
		return qfalse;
	}

	most = BotComp_Scale( 270, 1200 ) * thinktime;
	for ( i = 0 ; i < 2 ; i++ ) {
		bs->ideal_viewangles[i] += bs->comp.aimSpeed[i] * thinktime;
		diff = AngleSubtract( bs->ideal_viewangles[i], bs->viewangles[i] );
		step = Com_Clamp( 0, 1, BotComp_Scale( 8, 27 ) * thinktime ) * diff;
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


/*
=======================================================================

  ITEMS

  Which item to go for next, and when to set off so as to be there when it
  comes back. Bots play by the players' rules: they get exact times only for
  what the server shows everybody a timer for. The rest they have to see or
  hear being taken, or find missing.

=======================================================================
*/

typedef struct {
	gentity_t	*ent;
	bot_goal_t	goal;
	qboolean	there;			// as of the last look
	int			takenTime;
} compItem_t;

static compItem_t	compItems[MAX_COMP_ITEMS];
static int			numCompItems;
static int			compItemsTime;		// level.time of the last look
static int			compItemsNext;		// next time to search the map, 0 if it never was

/*
=================
BotComp_HasItems

Whether there is anything on the map to go for. Not in Clan Arena and the like.
=================
*/
qboolean BotComp_HasItems( void ) {
	return ( numCompItems > 0 );
}

/*
=================
BotComp_KnowsMap

Whether anybody has looked for items yet.
=================
*/
qboolean BotComp_KnowsMap( void ) {
	return ( compItemsNext > 0 );
}

/*
=================
BotComp_ItemMajor

Armor, mega and powerups are worth standing around for.
=================
*/
static qboolean BotComp_ItemMajor( const gentity_t *ent ) {
	return ( ent->item->giType == IT_POWERUP || ent->item->giType == IT_ARMOR
		|| ( ent->item->giType == IT_HEALTH && ent->item->quantity >= 100 ) );
}

/*
=================
BotComp_ItemThere
=================
*/
static qboolean BotComp_ItemThere( const gentity_t *ent ) {
	return !( ent->s.eFlags & EF_NODRAW ) && !( ent->r.svFlags & SVF_NOCLIENT );
}

/*
=================
BotComp_ItemTimed

Whether players get to see a respawn timer for it, as in CheckItemPositions.
=================
*/
static qboolean BotComp_ItemTimed( const gentity_t *ent ) {
	if ( !g_itemVisibility.integer || !g_itemTimers.integer || GT_IsRoundBased( g_gametype.integer ) ) {
		return qfalse;
	}
	return ( ent->item->giType == IT_POWERUP || ent->item->giType == IT_HOLDABLE
		|| !strcmp( ent->item->classname, "item_armor_body" )
		|| !strcmp( ent->item->classname, "item_health_mega" ) );
}

/*
=================
BotComp_FindItemArea

An area bots can walk to that touches the item.
=================
*/
int BotComp_FindItemArea( const vec3_t origin ) {
	static const float	offsets[5][2] = { { 0, 0 }, { 20, 0 }, { -20, 0 }, { 0, 20 }, { 0, -20 } };
	vec3_t	spot;
	int		i, z, area;

	for ( z = 0 ; z <= 24 ; z += 12 ) {
		for ( i = 0 ; i < 5 ; i++ ) {
			VectorSet( spot, origin[0] + offsets[i][0], origin[1] + offsets[i][1], origin[2] + z );
			area = trap_AAS_PointAreaNum( spot );
			if ( area && trap_AAS_AreaReachability( area ) ) {
				return area;
			}
		}
	}
	return 0;
}

/*
=================
BotComp_FindItems

Lists what is worth planning for. Ammo and shards get picked up in passing.
=================
*/
static void BotComp_FindItems( void ) {
	gentity_t	*ent;
	compItem_t	*item;
	int			i;

	numCompItems = 0;
	for ( i = MAX_CLIENTS ; i < level.num_entities && numCompItems < MAX_COMP_ITEMS ; i++ ) {
		ent = &g_entities[i];
		if ( !ent->inuse || ent->s.eType != ET_ITEM || !ent->item || ( ent->flags & FL_DROPPED_ITEM ) ) {
			continue;
		}
		switch ( ent->item->giType ) {
		case IT_WEAPON:
		case IT_POWERUP:
			break;
		case IT_ARMOR:
		case IT_HEALTH:
			if ( ent->item->quantity < 25 ) {
				continue;
			}
			break;
		default:
			continue;
		}

		item = &compItems[numCompItems];
		memset( item, 0, sizeof( *item ) );
		item->goal.areanum = BotComp_FindItemArea( ent->r.currentOrigin );
		if ( !item->goal.areanum ) {
			continue;
		}
		item->ent = ent;
		item->there = BotComp_ItemThere( ent );
		VectorCopy( ent->r.currentOrigin, item->goal.origin );
		VectorSet( item->goal.mins, -15, -15, -15 );
		VectorSet( item->goal.maxs, 15, 15, 15 );
		item->goal.entitynum = i;
		numCompItems++;
	}
}

/*
=================
BotComp_WatchItems

Notes what was taken since the last frame, once for all the bots.
=================
*/
static void BotComp_WatchItems( void ) {
	compItem_t	*item;
	qboolean	there;
	int			i;

	if ( compItemsTime == level.time ) {
		return;
	}
	// items drop into place in the first moments of a map
	if ( !numCompItems && level.framenum > 20 && level.time >= compItemsNext ) {
		compItemsNext = level.time + 2000;
		BotComp_FindItems();
	}
	compItemsTime = level.time;

	for ( i = 0, item = compItems ; i < numCompItems ; i++, item++ ) {
		there = BotComp_ItemThere( item->ent );
		if ( item->there && !there ) {
			item->takenTime = level.time;
		}
		item->there = there;
	}
}

/*
=================
BotComp_ItemReturns

When it really comes back, as closely as this bot can keep count.
=================
*/
static int BotComp_ItemReturns( const compItem_t *item, qboolean exact ) {
	int		when = item->ent->nextthink;

	if ( when <= level.time ) {
		return level.time + 60000;		// not on a timer
	}
	if ( !exact ) {
		when += crandom() * BotComp_Scale( 6000, 300 );
	}
	return when;
}

/*
=================
BotComp_ItemGone

A guess for something found missing. It went some time in the last respawn's
length, so half of that is left on average.
=================
*/
static int BotComp_ItemGone( const compItem_t *item ) {
	int		length = SpawnTime( item->ent, qfalse );

	if ( length < 4000 ) {
		length = 4000;
	}
	return level.time + length / 2;
}

/*
=================
BotComp_Think

Called every think, fighting or not: keeps up with what happens to the items.
=================
*/
void BotComp_Think( bot_state_t *bs ) {
	compItem_t	*item;
	vec3_t		dir;
	float		dist;
	int			i, last;
	int			*back;

	bs->comp.cmdTime = 0;		// new decisions, so do not repeat the old movement, see BotComp_MoveCommand
	BotComp_RoleThink( bs );
	BotComp_TeamThink( bs );

	BotComp_WatchItems();
	last = bs->comp.itemThinkTime;
	bs->comp.itemThinkTime = level.time;

	for ( i = 0, item = compItems ; i < numCompItems ; i++, item++ ) {
		back = &bs->comp.itemBack[i];

		if ( BotComp_ItemTimed( item->ent ) ) {
			*back = item->there ? 0 : BotComp_ItemReturns( item, qtrue );
			continue;
		}

		// everybody knows what starts out missing, like the powerups
		if ( !last && !item->there ) {
			*back = BotComp_ItemReturns( item, qfalse );
			continue;
		}

		VectorSubtract( item->goal.origin, bs->eye, dir );
		dist = VectorLength( dir );

		// heard it go; powerups everybody hears
		if ( !item->there && item->takenTime > last
			&& ( dist < 700 || item->ent->item->giType == IT_POWERUP ) ) {
			*back = BotComp_ItemReturns( item, qfalse );
			continue;
		}

		// looking right at the place
		if ( dist < 1200 && ( ( level.framenum + i ) & 3 ) == 0 ) {
			vec3_t		angles;
			bsp_trace_t	trace;

			vectoangles( dir, angles );
			if ( InFieldOfVision( bs->viewangles, 90, angles ) ) {
				BotAI_Trace( &trace, bs->eye, NULL, NULL, item->goal.origin, bs->client, MASK_SOLID );
				if ( trace.fraction >= 1 ) {
					if ( item->there ) {
						*back = 0;
					} else if ( *back <= level.time ) {
						// gone, for who knows how long
						*back = BotComp_ItemGone( item );
					}
				}
			}
		}
	}
}

/*
=================
BotComp_WeaponWorth

How much the bot would like to have a weapon, for up close and further off.
=================
*/
static float BotComp_WeaponWorth( bot_state_t *bs, int weapon ) {
	compWeapon_t	info;

	if ( !BotComp_WeaponInfo( weapon, &info ) ) {
		return 0;
	}
	return ( BotComp_WeaponAppeal( bs, weapon, &info, 250 ) + BotComp_WeaponAppeal( bs, weapon, &info, 600 ) ) * 0.5f;
}

/*
=================
BotComp_ItemValue

How much this bot could do with it right now.
=================
*/
static float BotComp_ItemValue( bot_state_t *bs, const gentity_t *ent, float bestWeapon ) {
	const gitem_t	*item = ent->item;
	float			have, most, gain;

	switch ( item->giType ) {
	case IT_WEAPON:
		if ( bs->cur_ps.stats[STAT_WEAPONS] & ( 1 << item->giTag ) ) {
			return 0;
		}
		return Com_Clamp( 0, 70, 10 + ( BotComp_WeaponWorth( bs, item->giTag ) - bestWeapon ) * 1.2f );
	case IT_POWERUP:
		return item->giTag == PW_QUAD ? 160 : 90;
	case IT_ARMOR:
		if ( !BG_CanItemBeGrabbed( g_gametype.integer, &ent->s, &bs->cur_ps ) ) {
			return 0;
		}
		have = bs->cur_ps.stats[STAT_ARMOR];
		most = bs->cur_ps.stats[STAT_MAX_HEALTH] * 2;
		gain = most - have < item->quantity ? most - have : item->quantity;
		// the big ones are worth keeping from the others too
		return gain * 0.9f + ( item->quantity >= 100 ? 20 : 0 );
	case IT_HEALTH:
		have = bs->cur_ps.stats[STAT_HEALTH];
		most = bs->cur_ps.stats[STAT_MAX_HEALTH] * ( item->quantity >= 100 ? 2 : 1 );
		gain = most - have < item->quantity ? most - have : item->quantity;
		if ( gain <= 0 ) {
			return 0;
		}
		return gain * ( have < 60 ? 1.6f : 0.9f ) + ( item->quantity >= 100 ? 20 : 0 );
	default:
		return 0;
	}
}

/*
=================
BotComp_TeammateHeading

Whether a team mate is already on the way there and closer.
=================
*/
static qboolean BotComp_TeammateHeading( bot_state_t *bs, int index, float travel ) {
	bot_state_t	*other;
	vec3_t		dir;
	int			i;

	if ( !GT_IsTeam( g_gametype.integer ) ) {
		return qfalse;
	}
	for ( i = 0 ; i < level.maxclients ; i++ ) {
		other = botstates[i];
		if ( !other || other == bs || !other->inuse || other->comp.itemGoal != index + 1 || !BotSameTeam( bs, i ) ) {
			continue;
		}
		VectorSubtract( compItems[index].goal.origin, other->origin, dir );
		if ( VectorLength( dir ) / 320.0f < travel ) {
			return qtrue;
		}
	}
	return qfalse;
}

/*
=================
BotComp_PickItem
=================
*/
static void BotComp_PickItem( bot_state_t *bs, int tfl ) {
	compItem_t	*item;
	float		travel, wait, value, score, bestScore, bestTravel, bestWait, bestWeapon, worth;
	float		love, patience;
	int			i, best, time;

	love = BotComp_RoleItemLove( bs, &patience );

	bestWeapon = 0;
	for ( i = WP_GAUNTLET ; i < WP_NUM_WEAPONS ; i++ ) {
		if ( ( bs->cur_ps.stats[STAT_WEAPONS] & ( 1 << i ) ) && bs->cur_ps.ammo[i] ) {
			worth = BotComp_WeaponWorth( bs, i );
			if ( worth > bestWeapon ) {
				bestWeapon = worth;
			}
		}
	}

	best = -1;
	bestScore = bestTravel = bestWait = 0;
	for ( i = 0, item = compItems ; i < numCompItems ; i++, item++ ) {
		if ( bs->comp.itemShun[i] > level.time ) {
			continue;
		}
		wait = ( bs->comp.itemBack[i] - level.time ) / 1000.0f;
		if ( wait > 25 ) {
			continue;
		}
		value = BotComp_ItemValue( bs, item->ent, bestWeapon );
		if ( BotComp_ItemMajor( item->ent ) ) {
			value *= love;
		}
		if ( value <= 0 ) {
			continue;
		}
		time = trap_AAS_AreaTravelTimeToGoalArea( bs->areanum, bs->origin, item->goal.areanum, tfl );
		if ( !time ) {
			continue;
		}
		travel = time / 100.0f;
		// how long it would have to stand around there
		wait = wait > travel ? wait - travel : 0;
		if ( wait > ( BotComp_ItemMajor( item->ent ) ? BotComp_Scale( 0, 8 ) + patience : 0.5f ) ) {
			continue;
		}

		score = value / ( travel + wait * 1.5f + 4 );
		if ( bs->comp.itemGoal == i + 1 ) {
			score *= 1.4f;		// don't dither
		}
		if ( BotComp_TeammateHeading( bs, i, travel ) ) {
			score *= 0.3f;
		}
		if ( score > bestScore ) {
			bestScore = score;
			bestTravel = travel;
			bestWait = wait;
			best = i;
		}
	}

	// not worth a trip of its own
	if ( bestScore < 2 ) {
		best = -1;
	}
	if ( best + 1 != bs->comp.itemGoal ) {
		bs->comp.itemGoal = best + 1;
		bs->comp.itemGoalTime = level.time;
		if ( best >= 0 && BotComp_ItemMajor( compItems[best].ent ) && bestTravel > 2 ) {
			BotComp_SayItem( bs, "getitem_start", compItems[best].ent->item->pickup_name );
		}
		bs->comp.itemGoalLimit = level.time + 8000 + (int)( ( bestTravel * 2 + bestWait ) * 1000 );
		trap_BotResetLastAvoidReach( bs->ms );
	}
}

/*
=================
BotComp_ItemGoal

Stands in for id's choice of a long term item goal.
=================
*/
compGoal_t BotComp_ItemGoal( bot_state_t *bs, int tfl, bot_goal_t *goal ) {
	compItem_t	*item;
	vec3_t		dir;
	int			index;
	compGoal_t	role;

	if ( bs->areanum && ( role = BotComp_RoleGoal( bs, tfl, goal ) ) != COMP_GOAL_NONE ) {
		return role;
	}
	if ( !bs->areanum ) {
		return COMP_GOAL_NONE;
	}
	// the big items don't wait
	if ( ( !bs->comp.itemGoal || !BotComp_ItemMajor( compItems[ bs->comp.itemGoal - 1 ].ent ) )
		&& BotComp_BackupGoal( bs, tfl, goal ) == COMP_GOAL_MOVE ) {
		return COMP_GOAL_MOVE;
	}
	if ( !numCompItems ) {
		return BotComp_KnowsMap() ? BotComp_HuntGoal( bs, tfl, goal ) : COMP_GOAL_NONE;
	}

	index = bs->comp.itemGoal - 1;
	if ( index >= 0 && level.time > bs->comp.itemGoalLimit ) {
		bs->comp.itemShun[index] = level.time + 15000;
		bs->comp.itemPickTime = 0;
	}
	if ( level.time >= bs->comp.itemPickTime ) {
		bs->comp.itemPickTime = level.time + 500;
		BotComp_PickItem( bs, tfl );
		index = bs->comp.itemGoal - 1;
	}
	if ( index < 0 ) {
		return COMP_GOAL_NONE;
	}

	item = &compItems[index];
	memcpy( goal, &item->goal, sizeof( *goal ) );

	VectorSubtract( item->goal.origin, bs->origin, dir );
	if ( fabs( dir[0] ) < 24 && fabs( dir[1] ) < 24 && fabs( dir[2] ) < 48 ) {
		if ( item->there ) {
			// it should be ours already, so something is in the way
			bs->comp.itemShun[index] = level.time + 5000;
			bs->comp.itemPickTime = 0;
		} else if ( bs->comp.itemBack[index] <= level.time - 2000 ) {
			// counted wrong, or somebody was quicker
			bs->comp.itemBack[index] = BotComp_ItemGone( item );
			bs->comp.itemPickTime = 0;
		}
		// look around meanwhile
		if ( random() < bs->thinktime * 0.8f ) {
			BotRoamGoal( bs, dir );
			VectorSubtract( dir, bs->origin, dir );
			vectoangles( dir, bs->ideal_viewangles );
			bs->ideal_viewangles[PITCH] = 0;
		}
		return COMP_GOAL_WAIT;
	}
	// the big ones are about being on time
	if ( !BotComp_ItemMajor( item->ent ) ) {
		BotComp_Detour( bs, tfl, goal, bs->comp.itemGoalTime, 1.3f );
	}
	return COMP_GOAL_MOVE;
}
