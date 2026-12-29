#include "g_local.h"

/*
=================
G_ApplyFactory

Resets every GFACTORY_CVARS entry to its registered default, then overlays
this factory's specific cvar_values on top. The reset pass means switching
factories never leaves a cvar the new factory doesn't mention stuck at
whatever the previously applied factory left it at.
=================
*/
static void G_ApplyFactory( const gfactory_t *factory ) {
	int i;
	if ( !factory ) {
		return;
	}
	Com_Printf( "G_ApplyFactory: applying '%s' (%s)\n", factory->id, factory->title );

	for ( i = 0; i < GFACTORY_CVARS_COUNT; i++ ) {
		const char *defaultString = G_GetCvarDefaultString( GFACTORY_CVARS[i] );
		if ( defaultString ) {
			trap_Cvar_Set( GFACTORY_CVARS[i], defaultString );
		} else {
			Com_Printf( "G_ApplyFactory: no registered default for gfactory cvar '%s'.\n", GFACTORY_CVARS[i] );
		}
	}

	for ( i = 0; i < GFACTORY_CVARS_COUNT; i++ ) {
		if ( factory->cvar_values[i] != NULL ) {
			trap_Cvar_Set( GFACTORY_CVARS[i], factory->cvar_values[i] );
		}
	}
}

/*
=================
G_ApplySelectedFactory

Looks up whichever factory g_factory currently names (falling back to
bg_factories[0] if it doesn't match any loaded factory) and applies it via
G_ApplyFactory. Split out from G_LoadFactories so this "which factory does
g_factory name right now, and apply it" step can be re-run on its own
later (e.g. after g_factory changes mid-game) without repeating the full
file load/parse/inheritance pass.
=================
*/
void G_ApplySelectedFactory( void ) {
	// g_factory is CVAR_LATCH - like g_gametype, a change only takes effect
	// on the next map init. Force the register here (ahead of
	// G_RegisterCvars(), which runs after G_LoadFactories) so
	// g_factory.string is actually populated with either the engine's
	// already-set value (server.cfg/+set) or the "ffa" default - reading it
	// before any registration would just see an empty, unregistered cvar.
	trap_Cvar_Register( &g_factory, "g_factory", "ffa", CVAR_SERVERINFO | CVAR_USERINFO | CVAR_LATCH );

	// An empty g_factory means "just expose the parsed factory list (e.g.
	// for the UI's host game screen), don't force any cvars" - under no
	// circumstance do we touch any cvar in that case.
	if ( !g_factory.string[0] ) {
		Com_Printf( "G_ApplySelectedFactory: g_factory is empty, skipping factory application.\n" );
		return;
	}

	if ( bg_numFactories > 0 ) {
		gfactory_t *selected = BG_FindFactoryById( g_factory.string );
		if ( !selected ) {
			Com_Printf( "G_ApplySelectedFactory: g_factory '%s' not found, defaulting to '%s'.\n",
			            g_factory.string, bg_factories[0].id );
			selected = &bg_factories[0];
		}
		G_ApplyFactory( selected );
	}
}

/*
=================
G_LoadFactories

Canonical server-side (re-)load entrypoint. The actual file reading,
parsing, and basegt inheritance resolution now live in bg_newgame.c/.h as
shared, module-agnostic machinery (BG_LoadFactoriesFile,
BG_ResolveFactoryInheritance) - this just scans scripts/*.factories
(trap_FS_GetFileList isn't available to cgame, so that scan can't live in
bg_newgame.c) and then applies whatever g_factory currently selects.
=================
*/
void G_LoadFactories( void ) {
	char dirlist[4096];
	char *dirptr;
	char filename[128];
	int numdirs, dirlen, i;

	bg_numFactories = 0;

	BG_LoadFactoriesFile( "scripts/factories.txt" );

	// Third-party/add-on factory definitions: any scripts/*.factories file
	// gets parsed and appended after the base list. Load order (whatever
	// the engine's directory listing gives, alphabetical in practice)
	// doesn't matter for correctness - BG_ResolveFactoryInheritance below
	// is a second pass over the fully combined list, run once everything
	// from every file has been loaded.
	numdirs = trap_FS_GetFileList( "scripts", ".factories", dirlist, sizeof( dirlist ) );
	dirptr = dirlist;
	for ( i = 0; i < numdirs; i++, dirptr += dirlen + 1 ) {
		dirlen = (int)strlen( dirptr );
		Com_sprintf( filename, sizeof( filename ), "scripts/%s", dirptr );
		BG_LoadFactoriesFile( filename );
	}

	// Second pass: every factory from every file is loaded now, so basegt
	// inheritance can be resolved (a basegt may name a factory that
	// appears later or in a different file, or one that itself still
	// needs its own basegt resolved first).
	BG_ResolveFactoryInheritance();

	Com_Printf( "G_LoadFactories: %d factories loaded.\n", bg_numFactories );

	G_ApplySelectedFactory();
}




/*
=============
G_FreezeEnabled

The single gate for the whole freeze/thaw mechanic. QL-SRP tests the gametype
directly in ~12 places on top of its own predicate; we deliberately funnel
everything through here instead, so g_freeze can enable freeze inside any
team-based gametype and there is exactly one place to change the rule. The
client agrees for free - G_UpdateServerSettingsConfigstrings publishes this
result, not the raw cvar.
=============
*/
qboolean G_FreezeEnabled( void ) {
	if ( g_gametype.integer == GT_FREEZE ) {
		return qtrue;
	}
	// Freeze cannot be enabled in non-team games
	if ( !GT_IsTeam( g_gametype.integer ) ) {
		return qfalse;
	}
	return g_freeze.integer ? qtrue : qfalse;
}

/*
=============
G_FreezeIsNativeGametype

True only for GT_FREEZE - the one mode we owe QL behavioural parity. Everything
else reaches the mechanic through the g_freeze cvar, which QL has no equivalent
of, so it takes our own defaults instead of inheriting QL's quirks.

A named predicate rather than a bare == GT_FREEZE so the intent reads, and so
there is still exactly one place to change the rule.
=============
*/
qboolean G_FreezeIsNativeGametype( void ) {
	return ( g_gametype.integer == GT_FREEZE ) ? qtrue : qfalse;
}


// ARENA / CA GAMETYPE LOGIC


void Arena_BeginRound( void ) {
	int			i;
	gclient_t	*client;

	// Reset spectator follow state for dead arena players before respawning
	for ( i = 0; i < level.maxclients; i++ ) {
		client = &level.clients[i];
		if ( client->pers.connected != CON_CONNECTED ) {
			continue;
		}
		if ( client->sess.sessionTeam == TEAM_SPECTATOR ) {
			continue;
		}
		client->sess.spectatorState = SPECTATOR_NOT;
		client->sess.spectatorClient = i;
		client->ps.pm_flags &= ~PMF_FOLLOW;
	}

	level.roundNumber++;
	G_SetRoundState( ROUND_WARMUP, level.time + ( g_roundWarmupDelay.integer > 0 ? g_roundWarmupDelay.integer : 0 ) );

	G_ResetMapEntities();

	// Freeze can restart a round in place instead of respawning everyone; it
	// returns qfalse at the stock defaults, which is the normal respawnAll path.
	if ( !G_FreezeResetClientsForRound() ) {
		respawnAll();
	}
	Arena_FreezeSurvivorWeapons();
	CalculateRanks(); // Make sure scoreboard is sorted immediately? -- AKA Fix my scores please fresh out of spec mod
}

/*
=============
Arena_StartRound

The countdown is over and the round goes live.
=============
*/
static void Arena_StartRound( void ) {
	// Freeze has item pickups during the countdown, so it starts over from spawn
	// points; the arena modes only bring back anyone who managed to die.
	if ( G_FreezeIsNativeGametype() ) {
		G_ResetMapEntities();
		respawnAll();
	} else {
		Arena_ForceRespawnDead();
	}

	G_SetRoundState( ROUND_ACTIVE, 0 );
	G_ThawWeapons();

	// round clock, for roundtimelimit and the HUD timers
	level.startTime = level.time;
	trap_SetConfigstring( CS_LEVEL_START_TIME, va( "%i", level.startTime ) );
}

/*
=============
Arena_ResetMatchScores

Wipes match scoring when a segment ends - the server drops below two players and
CheckTournament falls back to "Waiting for players", so whatever was being played
is abandoned. G_WarmupEnd can't do this for arena the way it does for every other
gametype: it runs at the end of EVERY round's warmup, so resetting there would
stop anyone ever accumulating round wins.

CalculateRanks re-publishes CS_SCORES1/2 itself, correctly for both the team and
non-team cases, so don't set those configstrings here.
=============
*/
void Arena_ResetMatchScores( void ) {
	int			i;
	gclient_t	*client;

	memset( level.teamScores, 0, sizeof( level.teamScores ) );

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		client = level.clients + i;
		if ( client->pers.connected == CON_DISCONNECTED ) {
			continue;
		}
		client->ps.persistant[PERS_ROUNDWINS] = 0;
		client->ps.persistant[PERS_SCORE] = 0;
		client->ps.persistant[PERS_CAPTURES] = 0;
		client->ps.persistant[PERS_IMPRESSIVE_COUNT] = 0;
		client->ps.persistant[PERS_EXCELLENT_COUNT] = 0;
		client->ps.persistant[PERS_DEFEND_COUNT] = 0;
		client->ps.persistant[PERS_ASSIST_COUNT] = 0;
		client->ps.persistant[PERS_GAUNTLET_FRAG_COUNT] = 0;

		// matchStats lives outside persistant[], so nothing else clears it here.
		// ClientConnect memsets it per map; this covers an abandoned segment.
		memset( &client->matchStats, 0, sizeof( client->matchStats ) );
	}

	CalculateRanks();
}

/*
=============
G_SpawnRoomTaken

Whether a player at that place would be inside another one, or in something that does
things to whoever touches it.
=============
*/
static qboolean G_SpawnRoomTaken( const gentity_t *ent, const vec3_t origin, qboolean playersOnly ) {
	int			touch[MAX_GENTITIES];
	int			i, num;
	vec3_t		mins, maxs;
	gentity_t	*hit;

	VectorSet( mins, origin[0] - 15, origin[1] - 15, origin[2] - 24 );
	VectorSet( maxs, origin[0] + 15, origin[1] + 15, origin[2] + 32 );
	num = trap_EntitiesInBox( mins, maxs, touch, MAX_GENTITIES );
	for ( i = 0 ; i < num ; i++ ) {
		hit = &g_entities[ touch[i] ];
		if ( hit == ent ) {
			continue;
		}
		if ( hit->client ) {
			return qtrue;
		}
		if ( !playersOnly && ( hit->r.contents & CONTENTS_TRIGGER ) && hit->s.eType != ET_ITEM ) {
			return qtrue;
		}
	}
	return qfalse;
}

/*
=============
G_FindSpawnRoom

With more players than spawn points somebody gets one that is taken. Rather than killing
whoever stands there, or getting stuck in them if they're frozen, moves the origin to
free floor right next to it. Leaves it alone if there is none.
=============
*/
void G_FindSpawnRoom( gentity_t *ent, vec3_t origin ) {
	static vec3_t	mins = { -15, -15, -24 };
	static vec3_t	maxs = { 15, 15, 32 };
	trace_t			trace;
	vec3_t			to, down;
	float			yaw, dist;
	int				i, mask;

	if ( !G_SpawnRoomTaken( ent, origin, qtrue ) ) {
		return;
	}

	mask = MASK_PLAYERSOLID & ~CONTENTS_BODY;
	yaw = random() * 360;
	for ( dist = 48 ; dist <= 192 ; dist += 48 ) {
		for ( i = 0 ; i < 8 ; i++ ) {
			VectorCopy( origin, to );
			to[0] += dist * cos( DEG2RAD( yaw + i * 45 ) );
			to[1] += dist * sin( DEG2RAD( yaw + i * 45 ) );
			// in reach of the spawn point, so not behind a wall
			trap_Trace( &trace, origin, mins, maxs, to, ent->s.number, mask );
			if ( trace.startsolid || trace.fraction < 1 ) {
				continue;
			}
			VectorCopy( to, down );
			down[2] -= 64;
			trap_Trace( &trace, to, mins, maxs, down, ent->s.number, mask );
			if ( trace.fraction >= 1 || trace.plane.normal[2] < 0.7f || trace.entityNum != ENTITYNUM_WORLD ) {
				continue;
			}
			VectorCopy( trace.endpos, down );
			down[2] -= 25;
			if ( trap_PointContents( down, ent->s.number ) & ( CONTENTS_LAVA | CONTENTS_SLIME | CONTENTS_NODROP ) ) {
				continue;
			}
			VectorCopy( trace.endpos, to );
			to[2] += 9;		// like any other spawn point
			if ( G_SpawnRoomTaken( ent, to, qfalse ) ) {
				continue;
			}
			VectorCopy( to, origin );
			return;
		}
	}
}

/*
=============
G_ThawWeapons

Lifts the countdown's weapon freeze from everyone.
=============
*/
void G_ThawWeapons( void ) {
	int			i;

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		if ( level.clients[i].pers.connected == CON_CONNECTED ) {
			level.clients[i].ps.pm_flags &= ~PMF_NOSHOOT;
		}
	}
}

/*
=============
Arena_FreezeSurvivorWeapons

Takes weapons away from everyone alive, for countdowns and for the
ARENA_ROUND_DELAY_TIME gap after a decided round. G_ThawWeapons undoes it.
=============
*/
void Arena_FreezeSurvivorWeapons( void ) {
	int			i;
	gentity_t	*ent;

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		ent = g_entities + i;
		if ( !ent->inuse || !ent->client ) {
			continue;
		}
		if ( ent->client->pers.connected != CON_CONNECTED ) {
			continue;
		}
		if ( ent->client->sess.sessionTeam == TEAM_SPECTATOR ) {
			continue;
		}
		if ( ent->health <= 0 ) {
			continue;
		}
		ent->client->ps.pm_flags |= PMF_NOSHOOT;
	}
}

vec3_t zeroVec3 = {0, 0, 0};
void Arena_EndRound( team_t winningTeam ) {
	int		delay;

	// Freeze runs a longer gap between rounds than the arena modes do.
	delay = ARENA_ROUND_DELAY_TIME;
	if ( G_FreezeEnabled() && g_freezeRoundDelay.integer > 0 ) {
		delay = g_freezeRoundDelay.integer;
	}
	// First, so nothing below can end the same round twice.
	G_SetRoundState( ROUND_COMPLETE, level.time + delay );

	Arena_FreezeSurvivorWeapons();

	if ( winningTeam == TEAM_RED || winningTeam == TEAM_BLUE ) { // CA
		// Freeze: the winning side's frozen players are freed as part of winning,
		// not left waiting for the round reset. No-op outside freeze.
		G_FreezeThawWinningTeam( winningTeam );

		AddTeamScore(zeroVec3, winningTeam, 1);
		trap_SetConfigstring( CS_SCORES1, va("%i", level.teamScores[TEAM_RED]) );
		trap_SetConfigstring( CS_SCORES2, va("%i", level.teamScores[TEAM_BLUE]) );
		CalculateRanks(); // Make sure clan arena scoreboard is sorted immediately
	} else if ( winningTeam != TEAM_SPECTATOR ) { // FFA
		int			i, aliveCount;
		gentity_t	*clientEnt;
		gentity_t	*clientEntWon;
	
		// Loop through all clients
		aliveCount = 0;
		for ( i = 0 ; i < level.maxclients ; i++ ) {
			clientEnt = g_entities + i;
			if ( !clientEnt->inuse )
				continue;
			
			// If not spectator and still fighting, add arena score. Frozen players
			// sit at health 1, so the frozen test matters here too or the round
			// win goes unawarded when freeze is on.
			if ( clientEnt->client->sess.sessionTeam != TEAM_SPECTATOR
				&& clientEnt->health > 0
				&& !G_FreezeIsFrozen( clientEnt ) ) {
				clientEntWon = clientEnt;
				aliveCount ++;
			}
		}
		
		if (aliveCount == 1) { // We only award FFA arena point if exactly one person remains in the round (to conider: we assume it's a timeout draw otherwise)
			clientEntWon->client->ps.persistant[PERS_ROUNDWINS] ++;
			//clientEntWon->client->ps.persistant[PERS_CAPTURES] ++; // Temp hack to display
			CalculateRanks(); // Make sure FFA arena scoreboard is sorted immediately
			if ( g_roundlimit.integer ) {
				if ( clientEntWon->client->ps.persistant[PERS_ROUNDWINS] >= g_roundlimit.integer ) {
					return;
				}
			}
		}
	}
}

/*
=============
Arena_TimeoutRound

Resolves a round that ran out the clock rather than ending by elimination.

QL decides this on living player count first and only falls through to health to
break a count tie - G_CAResolveRoundWinner and G_FreezeEvaluateRoundWinner share
the same ladder, so every round-based mode there resolves identically. Health
means health alone; armor is never part of either stage.

FFA arena falls straight through both stages, since its players are TEAM_FREE and
both tallies come back zero. Arena_EndRound's own survivor check handles it.
=============
*/
void Arena_TimeoutRound( void ) {
	int countRed, countBlue;
	int healthRed, healthBlue;

	countRed = Team_PlayerCountFighting( TEAM_RED );
	countBlue = Team_PlayerCountFighting( TEAM_BLUE );

	if ( countRed != countBlue ) {
		Arena_EndRound( ( countRed > countBlue ) ? TEAM_RED : TEAM_BLUE );
		return;
	}

	healthRed = Team_CountTotalHealth( TEAM_RED, qfalse );
	healthBlue = Team_CountTotalHealth( TEAM_BLUE, qfalse );

	if ( healthRed != healthBlue ) {
		Arena_EndRound( ( healthRed > healthBlue ) ? TEAM_RED : TEAM_BLUE );
		return;
	}

	Arena_EndRound( TEAM_FREE ); // FFA Arena and undecided Team Arena round end
}

/*
=============
Arena_MatchDecided

True once a side/player has already reached g_roundlimit. Lets callers in the
round-timeout path know the match outcome is final so they don't keep
re-triggering round-end logic (and re-broadcasting/re-scoring) while waiting
for CheckExitRules to queue the intermission.
=============
*/
qboolean Arena_MatchDecided( void ) {
	if ( !g_roundlimit.integer ) {
		return qfalse;
	}

	if ( g_gametype.integer == GT_ARENA ) {
		int			i;
		gclient_t	*cl;

		for ( i = 0 ; i < level.maxclients ; i++ ) {
			cl = level.clients + i;
			if ( cl->pers.connected != CON_CONNECTED ) {
				continue;
			}
			if ( cl->sess.sessionTeam != TEAM_FREE ) {
				continue;
			}
			if ( cl->ps.persistant[PERS_ROUNDWINS] >= g_roundlimit.integer ) {
				return qtrue;
			}
		}
		return qfalse;
	} else if ( g_gametype.integer == GT_CLAN_ARENA || g_gametype.integer == GT_FREEZE ) {
		return ( level.teamScores[TEAM_RED] >= g_roundlimit.integer || level.teamScores[TEAM_BLUE] >= g_roundlimit.integer );
	}

	return qfalse;
}

/*
=============
Arena_ForceRespawnDead

Round-start revive: anyone still dead goes straight back in, ignoring
respawnTime / g_forcerespawn / attack-button gating (all of which live in
ClientThink_real, not respawn()). A round must never begin with a player dead -
they'd lose it without ever playing it. Only the dead are touched, so living
players keep the positions they held during warmup.
=============
*/
void Arena_ForceRespawnDead( void ) {
	int			i;
	gentity_t	*ent;

	for ( i = 0 ; i < level.maxclients ; i++ ) {
		ent = g_entities + i;
		if ( !ent->inuse || !ent->client ) {
			continue;
		}
		if ( ent->client->pers.connected != CON_CONNECTED ) {
			continue;
		}
		if ( ent->client->sess.sessionTeam == TEAM_SPECTATOR ) {
			continue;
		}
		// Frozen counts as "not in the fight" even though health is 1, so a player
		// still frozen when a round goes live gets respawned rather than starting
		// the round stuck. respawn() -> ClientSpawn() clears the frozen state.
		if ( ent->health > 0 && !G_FreezeIsFrozen( ent ) ) {
			continue;
		}
		respawn( ent );
	}
}

void Arena_CheckRules( void ) {
	if ( level.warmupTime || level.intermissiontime || level.intermissionQueued ) {
		return;
	}

	if ( level.numPlayingClients < 2 ) {
		return;
	}

	switch ( level.roundState ) {
	case ROUND_INACTIVE:
		Arena_BeginRound();
		return;
	case ROUND_WARMUP:
		if ( level.time >= level.roundTransitionTime ) {
			Arena_StartRound();
		}
		return;
	case ROUND_COMPLETE:
		// CheckExitRules queues the intermission once the match is decided
		if ( level.time >= level.roundTransitionTime && !Arena_MatchDecided() ) {
			Arena_BeginRound();
		}
		return;
	default:
		break;
	}

	// Team_PlayerCountFighting, not ...Alive: a frozen player sits at health 1 and
	// would otherwise keep the round open forever. Identical to the alive count
	// when freeze is off, so this needs no gating.
	if ( g_gametype.integer == GT_ARENA ) {
		// Check if one person remains on FFA team
		if ( Team_PlayerCountFighting(TEAM_FREE) < 2 ) {
			Arena_EndRound( TEAM_FREE ); // The round wins the round
		}
	} else if ( g_gametype.integer == GT_CLAN_ARENA || g_gametype.integer == GT_FREEZE ) {
		// Check if either team has no players remaining ; if so, call Arena_EndRound
		if ( Team_PlayerCountFighting(TEAM_RED) < 1 ) {
			Arena_EndRound( TEAM_BLUE ); // Blue wins the round
		} else if ( Team_PlayerCountFighting(TEAM_BLUE) < 1 ) {
			Arena_EndRound( TEAM_RED ); // Red wins the round
		}
	}
}




//   MISC THINGS   //

#define	DEFAULT_HEALTH_SOFT_LIMIT	100

/*
===========
getHealthSoftLimit

Returns whatever HEALTH_SOFT_LIMIT was used for.
Also, some places still had hard-coded literal
int 100.
============
*/
int getHealthSoftLimit( void ) {
	if (g_startingHealth.integer < 1) {
		return DEFAULT_HEALTH_SOFT_LIMIT;
	}
	return g_startingHealth.integer;
}


/*
=======================================================================

  TEAM LIMITS, SHUFFLE AND DUEL QUEUE

=======================================================================
*/

/*
=================
G_TeamIsFull

Whether teamsize leaves no room on a team, not counting ignoreClientNum.
=================
*/
qboolean G_TeamIsFull( team_t team, int ignoreClientNum ) {
	if ( g_teamsize.integer <= 0 || !GT_IsTeam( g_gametype.integer ) ) {
		return qfalse;
	}
	if ( team != TEAM_RED && team != TEAM_BLUE ) {
		return qfalse;
	}
	return ( TeamCount( ignoreClientNum, team ) >= g_teamsize.integer );
}

/*
=================
G_ArenaIsFull

teamsize also caps the players in non-team gametypes. Duel has its own limit.
=================
*/
qboolean G_ArenaIsFull( void ) {
	if ( g_teamsize.integer <= 0 || GT_IsTeam( g_gametype.integer )
		|| g_gametype.integer == GT_TOURNAMENT || g_gametype.integer == GT_SINGLE_PLAYER ) {
		return qfalse;
	}
	return ( level.numNonSpectatorClients >= g_teamsize.integer );
}

/*
=================
G_PlacesPlayers

Whether joining players go to the smaller team whichever one they ask for. QL
always does this once the countdown starts; here g_teamForceBalance turns it off.
The one place that decides, should it get a cvar of its own.
=================
*/
qboolean G_PlacesPlayers( void ) {
	return ( g_teamForceBalance.integer && level.warmupTime >= 0 );
}

/*
=================
G_LockTeams

lock and unlock [red|blue], both teams if not given.
=================
*/
void G_LockTeams( qboolean lock ) {
	char	arg[MAX_TOKEN_CHARS];
	int		team;

	if ( !GT_IsTeam( g_gametype.integer ) ) {
		G_Printf( "Only team gametypes have teams to lock.\n" );
		return;
	}
	trap_Argv( 1, arg, sizeof( arg ) );
	if ( arg[0] && tolower( arg[0] ) != 'r' && tolower( arg[0] ) != 'b' ) {
		G_Printf( "Usage: %s [red|blue]\n", lock ? "lock" : "unlock" );
		return;
	}

	for ( team = TEAM_RED; team <= TEAM_BLUE; team++ ) {
		if ( arg[0] && ( tolower( arg[0] ) == 'r' ) != ( team == TEAM_RED ) ) {
			continue;
		}
		if ( level.teamLocked[team] != lock ) {
			level.teamLocked[team] = lock;
			trap_SendServerCommand( -1, va( "print \"The %s team is now %slocked\n\"", team == TEAM_RED ? "Red" : "Blue", lock ? "" : "un" ) );
		}
	}
}

/*
=================
G_TeamsReadyForMatch

Whether both teams have the players a match needs. g_teamSizeMin and
g_teamForceBalance only hold up the start; once under way a match goes on
until a team is empty.
=================
*/
qboolean G_TeamsReadyForMatch( int red, int blue ) {
	int		minimum = 1;

	if ( level.warmupTime != 0 ) {
		if ( g_teamForcePresent.integer ) {
			minimum = g_teamSizeMin.integer;
		}
		if ( g_teamsize.integer > 0 && minimum > g_teamsize.integer ) {
			minimum = g_teamsize.integer;
		}
		if ( minimum < 1 ) {
			minimum = 1;
		}
		if ( g_teamForceBalance.integer && ( red > blue + 1 || blue > red + 1 ) ) {
			return qfalse;
		}
	}
	return ( red >= minimum && blue >= minimum );
}

/*
=================
G_ValidTeamsizeVote

Checks a "callvote teamsize <players>", telling the caller what is wrong.
=================
*/
qboolean G_ValidTeamsizeVote( int clientNum, const char *arg ) {
	int			i, size, minimum, maximum, most;
	qboolean	isTeam = GT_IsTeam( g_gametype.integer );

	if ( g_gametype.integer == GT_TOURNAMENT ) {
		trap_SendServerCommand( clientNum, "print \"Teamsize is not available in Duel.\n\"" );
		return qfalse;
	}
	if ( !arg[0] ) {
		trap_SendServerCommand( clientNum, "print \"Missing desired teamsize.\n\"" );
		return qfalse;
	}
	for ( i = 0; arg[i]; i++ ) {
		if ( arg[i] < '0' || arg[i] > '9' ) {
			trap_SendServerCommand( clientNum, "print \"Invalid desired teamsize, parameter must be an integer.\n\"" );
			return qfalse;
		}
	}

	// 0 lifts the limit
	size = atoi( arg );
	if ( size == 0 && i < 4 ) {
		return qtrue;
	}

	minimum = isTeam && g_teamSizeMin.integer > 1 ? g_teamSizeMin.integer : 1;
	maximum = isTeam ? level.maxclients / 2 : level.maxclients;
	if ( i > 3 || size < minimum || size > maximum ) {
		trap_SendServerCommand( clientNum, va( "print \"Invalid team size. (Valid Range: %i - %i)\n\"", minimum, maximum ) );
		return qfalse;
	}

	if ( isTeam ) {
		most = TeamCount( -1, TEAM_RED );
		if ( TeamCount( -1, TEAM_BLUE ) > most ) {
			most = TeamCount( -1, TEAM_BLUE );
		}
	} else {
		most = level.numNonSpectatorClients;
	}
	if ( most > size ) {
		trap_SendServerCommand( clientNum, va( "print \"" S_COLOR_RED "There are more than %i players. Players must leave before this teamsize can be set.\n\"", size ) );
		return qfalse;
	}
	return qtrue;
}

static qboolean	shuffleQueued;

/*
=================
G_ShuffleSort

Best score first.
=================
*/
static int QDECL G_ShuffleSort( const void *a, const void *b ) {
	return level.clients[*(const int *)b].ps.persistant[PERS_SCORE]
		- level.clients[*(const int *)a].ps.persistant[PERS_SCORE];
}

/*
=================
G_ShuffleTeams

Deals the players out by score, one to each team in turn.
=================
*/
static void G_ShuffleTeams( void ) {
	int			slots[MAX_CLIENTS];
	int			i, count, moved;
	team_t		team;
	gclient_t	*client;

	count = 0;
	for ( i = 0; i < level.maxclients; i++ ) {
		client = &level.clients[i];
		if ( client->pers.connected == CON_CONNECTED
			&& ( client->sess.sessionTeam == TEAM_RED || client->sess.sessionTeam == TEAM_BLUE ) ) {
			slots[count++] = i;
		}
	}
	qsort( slots, count, sizeof( slots[0] ), G_ShuffleSort );

	moved = 0;
	team = ( random() < 0.5f ) ? TEAM_RED : TEAM_BLUE;
	for ( i = 0; i < count; i++ ) {
		client = &level.clients[slots[i]];
		if ( client->sess.sessionTeam != team ) {
			G_ForceTeam( &g_entities[slots[i]], team == TEAM_RED ? "red" : "blue" );
			client->switchTeamTime = level.time + 5000;
			moved++;
		}
		team = ( team == TEAM_RED ) ? TEAM_BLUE : TEAM_RED;
	}

	trap_SendServerCommand( -1, moved ? "print \"Shuffling Teams.\n\"" : "print \"No players shuffled.\n\"" );
}

/*
=================
G_QueueShuffle
=================
*/
void G_QueueShuffle( void ) {
	if ( !GT_IsTeam( g_gametype.integer ) ) {
		G_Printf( "Shuffle is only available in team gametypes.\n" );
		return;
	}
	shuffleQueued = qtrue;
}

/*
=================
G_RunShuffle

Switching teams costs a life, so a live round is left to finish first.
=================
*/
void G_RunShuffle( void ) {
	if ( !shuffleQueued || level.intermissiontime ) {
		return;
	}
	if ( level.roundState == ROUND_ACTIVE ) {
		return;
	}
	shuffleQueued = qfalse;
	G_ShuffleTeams();
}

/*
=================
G_NumberDuelQueue

Hands out places in line. CalculateRanks has the spectators sorted by how long
they've waited, which is also the order AddTournamentPlayer picks them in.
=================
*/
void G_NumberDuelQueue( void ) {
	int			i, place, position;
	gclient_t	*client;

	place = 0;
	for ( i = 0; i < level.numConnectedClients; i++ ) {
		client = &level.clients[ level.sortedClients[i] ];
		position = 0;
		if ( g_gametype.integer == GT_TOURNAMENT && client->sess.sessionTeam == TEAM_SPECTATOR
			&& !client->sess.spectateOnly ) {
			position = ++place;
		}
		if ( client->sess.queuePosition != position ) {
			client->sess.queuePosition = position;
			client->sess.queueChanged = qtrue;
		}
	}
}

/*
=================
G_RefreshDuelQueue

Sends out changed places. Kept out of CalculateRanks, which runs in the middle
of connects and team changes.
=================
*/
void G_RefreshDuelQueue( void ) {
	int		i;

	for ( i = 0; i < level.maxclients; i++ ) {
		if ( level.clients[i].pers.connected == CON_CONNECTED && level.clients[i].sess.queueChanged ) {
			level.clients[i].sess.queueChanged = qfalse;
			ClientUserinfoChanged( i );
		}
	}
}


/*
=======================================================================

  WARMUP, READY-UP AND ROUND STATE

  See docs/devmemos/WARMUP_READYUP.md.

=======================================================================
*/

/*
=================
G_SetWarmupTime

The only place level.warmupTime changes, so clients always hear about it.
-1 waits for players, 0 is a live match, anything else is when it goes live.
=================
*/
void G_SetWarmupTime( int warmupTime ) {
	level.warmupTime = warmupTime;
	trap_SetConfigstring( CS_WARMUP, warmupTime ? va( "%i", warmupTime ) : "" );
}

/*
=================
G_SetRoundState

The only place level.roundState changes. Clients get the round number and, while
it counts down, when the round starts.
=================
*/
void G_SetRoundState( roundState_t state, int transitionTime ) {
	level.roundState = state;
	level.roundTransitionTime = transitionTime;
	trap_SetConfigstring( CS_MATCH_STATE, va( "\\time\\%i\\round\\%i",
		state == ROUND_WARMUP ? transitionTime : 0, level.roundNumber ) );
}

/*
=================
G_InWarmup

Whether nothing counts yet: waiting, or counting down to a match or a round.
=================
*/
qboolean G_InWarmup( void ) {
	if ( level.warmupTime ) {
		return qtrue;
	}
	return ( GT_IsRoundBased( g_gametype.integer )
		&& ( level.roundState == ROUND_INACTIVE || level.roundState == ROUND_WARMUP ) );
}

/*
=================
G_EnoughPlayers
=================
*/
static qboolean G_EnoughPlayers( void ) {
	if ( g_gametype.integer == GT_TOURNAMENT ) {
		return ( level.numPlayingClients == 2 );
	}
	if ( GT_IsTeam( g_gametype.integer ) ) {
		return G_TeamsReadyForMatch( TeamConnectedCount( -1, TEAM_RED ), TeamConnectedCount( -1, TEAM_BLUE ) );
	}
	return ( level.numPlayingClients >= 2 );
}

/*
=================
G_ReadyUpBlockedReason

Why nobody can ready up right now, or NULL if they can.
=================
*/
const char *G_ReadyUpBlockedReason( void ) {
	if ( G_EnoughPlayers() ) {
		return NULL;
	}
	if ( !GT_IsTeam( g_gametype.integer ) ) {
		return "Cannot ready up until more players are present.";
	}
	if ( !TeamConnectedCount( -1, TEAM_RED ) || !TeamConnectedCount( -1, TEAM_BLUE ) ) {
		return "Players cannot ready up until both teams are present.";
	}
	return "Players cannot ready up until both teams are fully present.";
}

/*
=================
G_SetClientReady
=================
*/
void G_SetClientReady( int clientNum, qboolean ready ) {
	if ( level.clients[clientNum].pers.ready != ready ) {
		level.clients[clientNum].pers.ready = ready;
		ClientUserinfoChanged( clientNum );
	}
}

/*
=================
G_ClearReady
=================
*/
void G_ClearReady( void ) {
	int		i;

	for ( i = 0; i < level.maxclients; i++ ) {
		if ( level.clients[i].pers.connected != CON_CONNECTED ) {
			continue;
		}
		G_SetClientReady( i, qfalse );
		level.clients[i].ps.stats[STAT_CLIENTS_READY] = 0;
	}
}

/*
=================
G_ReadyEveryone

The allready command.
=================
*/
void G_ReadyEveryone( void ) {
	int		i;

	if ( level.warmupTime >= 0 ) {
		G_Printf( "The match has already started.\n" );
		return;
	}
	for ( i = 0; i < level.maxclients; i++ ) {
		if ( level.clients[i].pers.connected == CON_CONNECTED && level.clients[i].sess.sessionTeam != TEAM_SPECTATOR ) {
			G_SetClientReady( i, qtrue );
		}
	}
}

/*
=================
G_PlayersReady

Whether enough of the players are ready, the way QL counts it: bots are always
ready, but at least one human has to be too. Unlike QL, bots start by themselves
on a dedicated server with no human on it, not even one still choosing a team.
=================
*/
static qboolean G_PlayersReady( void ) {
	int			i, players, humans, ready, readyHumans, mask;
	gclient_t	*client;

	players = humans = ready = readyHumans = mask = 0;
	for ( i = 0; i < level.maxclients; i++ ) {
		client = &level.clients[i];
		if ( client->pers.connected == CON_DISCONNECTED ) {
			continue;
		}
		if ( !( g_entities[i].r.svFlags & SVF_BOT ) ) {
			humans++;
		}
		if ( client->pers.connected != CON_CONNECTED || client->sess.sessionTeam == TEAM_SPECTATOR ) {
			continue;
		}
		players++;
		if ( g_entities[i].r.svFlags & SVF_BOT ) {
			if ( !bot_autoReady.integer && !client->pers.ready ) {
				continue;
			}
		} else {
			if ( !client->pers.ready ) {
				continue;
			}
			readyHumans++;
		}
		ready++;
		if ( i < 16 ) {
			mask |= 1 << i;
		}
	}

	// the scoreboard marks who is ready
	for ( i = 0; i < level.maxclients; i++ ) {
		if ( level.clients[i].pers.connected == CON_CONNECTED ) {
			level.clients[i].ps.stats[STAT_CLIENTS_READY] = mask;
		}
	}

	if ( ( !humans && g_dedicated.integer ) || !g_doWarmup.integer || sv_warmupReadyPercentage.value <= 0 ) {
		return qtrue;
	}
	if ( g_gametype.integer == GT_TOURNAMENT ) {
		return ( ready == players );
	}
	return ( readyHumans && (float)ready / players >= sv_warmupReadyPercentage.value );
}

/*
=================
G_SetReadyUpDeadline
=================
*/
static void G_SetReadyUpDeadline( int deadline ) {
	if ( level.readyUpDeadline != deadline ) {
		level.readyUpDeadline = deadline;
		trap_SetConfigstring( CS_READY_UP, va( "%i", deadline ) );
	}
}

/*
=================
G_CheckReadyDelay

g_warmupReadyDelay: once one duelist is ready, the other has that many seconds
before they are sent to spectate (action 1) or readied anyway (action 2).
=================
*/
static void G_CheckReadyDelay( void ) {
	int			i, unready, ready;
	gclient_t	*client;

	unready = -1;
	ready = 0;
	if ( g_gametype.integer == GT_TOURNAMENT && g_doWarmup.integer && g_warmupReadyDelay.integer > 0
		&& level.numPlayingClients == 2 ) {
		for ( i = 0; i < level.maxclients; i++ ) {
			client = &level.clients[i];
			if ( client->pers.connected != CON_CONNECTED || client->sess.sessionTeam == TEAM_SPECTATOR ) {
				continue;
			}
			if ( client->pers.ready || ( ( g_entities[i].r.svFlags & SVF_BOT ) && bot_autoReady.integer ) ) {
				ready++;
			} else {
				unready = i;
			}
		}
	}

	if ( ready != 1 || unready < 0 ) {
		G_SetReadyUpDeadline( 0 );
		return;
	}
	if ( !level.readyUpDeadline ) {
		G_SetReadyUpDeadline( level.time + g_warmupReadyDelay.integer * 1000 );
		return;
	}
	if ( level.time <= level.readyUpDeadline ) {
		return;
	}

	G_SetReadyUpDeadline( 0 );
	if ( g_warmupReadyDelayAction.integer == 2 ) {
		G_SetClientReady( unready, qtrue );
	} else {
		G_ForceTeam( &g_entities[unready], "s" );
	}
}

/*
=================
G_WaitForPlayers

Back to waiting, from a countdown or a match that can't go on.
=================
*/
static void G_WaitForPlayers( void ) {
	qboolean	wasLive = ( level.warmupTime == 0 );

	G_SetWarmupTime( -1 );
	G_ClearReady();
	G_ThawWeapons();

	if ( GT_IsRoundBased( g_gametype.integer ) ) {
		level.roundNumber = 0;
		G_SetRoundState( ROUND_INACTIVE, 0 );
		// an abandoned match must not bleed into the next one
		if ( wasLive ) {
			Arena_ResetMatchScores();
		}
	}
	G_LogPrintf( "Warmup:\n" );
}

/*
=================
G_ShouldForfeit

Whether a live match has nobody left to play against. Checked once a frame, never
from inside a team change or a shuffle, where a team can be empty for a moment.
=================
*/
static qboolean G_ShouldForfeit( void ) {
	if ( level.warmupTime || level.time - level.startTime < 2000 ) {
		return qfalse;
	}
	// a round that hasn't started goes back to waiting instead
	if ( G_InWarmup() ) {
		return qfalse;
	}
	if ( GT_IsTeam( g_gametype.integer ) ) {
		return ( TeamCount( -1, TEAM_RED ) < 1 || TeamCount( -1, TEAM_BLUE ) < 1 );
	}
	// not numPlayingClients, so somebody still loading counts
	return ( level.numNonSpectatorClients < 2 );
}

/*
=================
G_Forfeit

Ends the match. Empty teams have forfeited, and so has forfeitTeam if given.
=================
*/
static void G_Forfeit( team_t forfeitTeam ) {
	int		team;

	if ( GT_IsTeam( g_gametype.integer ) ) {
		for ( team = TEAM_RED; team <= TEAM_BLUE; team++ ) {
			if ( team == forfeitTeam || TeamCount( -1, team ) < 1 ) {
				level.teamScores[team] = SCORE_FORFEIT;
			}
		}
	}

	trap_SendServerCommand( -1, "print \"Game has been forfeited.\n\"" );
	LogExit( "Players have forfeited." );
	CalculateRanks();
}

/*
=================
G_ClientForfeit

The forfeit command. In Duel only from behind, in team gametypes only as the last
player of the losing team.
=================
*/
void G_ClientForfeit( gentity_t *ent ) {
	int			clientNum = ent - g_entities;
	team_t		team = ent->client->sess.sessionTeam;
	const char	*refusal;

	if ( team == TEAM_SPECTATOR || level.intermissiontime || level.intermissionQueued ) {
		return;
	}

	refusal = NULL;
	if ( !g_allowForfeit.integer ) {
		refusal = "Forfeits are not enabled on this server.";
	} else if ( level.warmupTime ) {
		refusal = "Forfeit is not available in warmup.";
	} else if ( G_InWarmup() ) {
		refusal = "Forfeit is not available during a round countdown.";
	} else if ( g_gametype.integer == GT_TOURNAMENT ) {
		if ( ent->client->ps.persistant[PERS_SCORE] >= level.clients[ level.sortedClients[0] ].ps.persistant[PERS_SCORE] ) {
			refusal = "Forfeit is only available to the losing player.";
		}
	} else if ( !GT_IsTeam( g_gametype.integer ) ) {
		refusal = "Forfeit is only available in Duel and team gametypes.";
	} else if ( level.teamScores[team] >= level.teamScores[ team == TEAM_RED ? TEAM_BLUE : TEAM_RED ] ) {
		refusal = "Forfeit is only available to members of the losing team.";
	} else if ( TeamCount( -1, team ) > 1 ) {
		refusal = "Forfeit is only available to the last remaining player on the losing team.";
	}

	if ( refusal ) {
		trap_SendServerCommand( clientNum, va( "print \"%s\n\"", refusal ) );
		return;
	}
	if ( g_gametype.integer == GT_TOURNAMENT ) {
		ent->client->ps.persistant[PERS_SCORE] = SCORE_FORFEIT;
	}
	G_Forfeit( team );
}

/*
=================
G_CheckWarmup

Runs every frame: wait for players, wait for them to ready up, count down, go.
=================
*/
void G_CheckWarmup( void ) {
	qboolean	ready;

	if ( level.intermissiontime || level.intermissionQueued || level.exiting ) {
		return;
	}

	if ( G_ShouldForfeit() ) {
		G_Forfeit( TEAM_FREE );
		return;
	}

	if ( level.warmupTime == 0 ) {
		// barely begun, or between rounds: just wait for someone else
		if ( ( g_gametype.integer == GT_TOURNAMENT || GT_IsRoundBased( g_gametype.integer ) ) && !G_EnoughPlayers() ) {
			G_WaitForPlayers();
		}
		return;
	}

	// if the warmup is changed at the console, restart it
	if ( g_warmup.modificationCount != level.warmupModificationCount ) {
		level.warmupModificationCount = g_warmup.modificationCount;
		if ( level.warmupTime > 0 ) {
			G_SetWarmupTime( level.time + g_warmup.integer * 1000 );
		}
	}

	if ( level.warmupTime > 0 ) {
		if ( !G_EnoughPlayers() ) {
			G_WaitForPlayers();
		} else if ( level.time >= level.warmupTime ) {
			G_WarmupEnd();
		}
		return;
	}

	// keep the ready marks current even when something else is missing
	ready = G_PlayersReady();
	G_CheckReadyDelay();
	if ( !ready || !G_EnoughPlayers() ) {
		return;
	}
	// give a dedicated server's players time to load the map
	if ( g_dedicated.integer && g_doWarmup.integer && g_gametype.integer != GT_TOURNAMENT
		&& level.time - level.startTime < g_warmupDelay.integer * 1000 ) {
		return;
	}

	G_SetReadyUpDeadline( 0 );
	if ( g_warmup.integer <= 0 ) {
		G_WarmupEnd();
		return;
	}
	G_SetWarmupTime( level.time + g_warmup.integer * 1000 );
	Arena_FreezeSurvivorWeapons();
}
