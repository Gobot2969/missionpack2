// By Dimmskii

// g_newgame.c
//
// Factory storage/parsing/inheritance now lives in bg_newgame.c/.h
// (bg_factories, bg_numFactories, BG_LoadFactoriesFile,
// BG_ResolveFactoryInheritance, BG_FindFactoryById) since it's shared,
// module-agnostic machinery. What stays server-side here is: scanning
// scripts/*.factories (needs trap_FS_GetFileList, which cgame lacks - see
// bg_newgame.h), and actually applying a factory's cvars to the engine.
//
// G_LoadFactories is the canonical (re-)load entrypoint, called at map
// init. G_ApplySelectedFactory is split out separately so the "which
// factory does g_factory currently name, and apply it" step can be
// re-run later (e.g. after g_factory changes mid-game) without repeating
// the full file load.
void G_LoadFactories( void );
void G_ApplySelectedFactory( void );



// CA and FFA Arena gamemode stuff

#define	ARENA_ROUND_DELAY_TIME	2000

void 		Arena_BeginRound(void);
void 		Arena_EndRound(team_t winningTeam);
void 		Arena_TimeoutRound(void);
void 		Arena_CheckRules(void);
void 		Arena_ForceRespawnDead(void);
void 		Arena_FreezeSurvivorWeapons(void);
void 		Arena_ResetMatchScores(void);

qboolean	Arena_MatchDecided(void);


// SPAWNING

void		G_FindSpawnRoom( gentity_t *ent, vec3_t origin );


// FREEZE TAG

// The single gate for the freeze/thaw mechanic. Everything - server and client
// alike - asks this rather than testing the gametype, so freeze can be switched
// on inside other round-based gametypes via g_freeze.
qboolean	G_FreezeEnabled(void);
qboolean	G_FreezeIsNativeGametype(void);

// g_freeze.c
qboolean	G_FreezeIsFrozen( const gentity_t *ent );
void		G_FreezeInitClient( gentity_t *ent );
void		G_FreezeFreezeClient( gentity_t *ent, qboolean environmental );
void		G_FreezeThawClient( gentity_t *ent, qboolean wasAuto, int helperNum );
void		G_FreezeRunFrame( void );
qboolean	G_FreezeHandlePlayerDeath( gentity_t *self, gentity_t *attacker, int meansOfDeath );
void		G_FreezeThawWinningTeam( team_t winner );
qboolean	G_FreezeResetClientsForRound( void );
void		G_FreezeCheckTeamWipe( void );

int getHealthSoftLimit( void );


// TEAM LIMITS, SHUFFLE AND DUEL QUEUE

qboolean	G_TeamIsFull( team_t team, int ignoreClientNum );
qboolean	G_ArenaIsFull( void );
qboolean	G_PlacesPlayers( void );
void		G_LockTeams( qboolean lock );
qboolean	G_TeamsReadyForMatch( int red, int blue );
qboolean	G_ValidTeamsizeVote( int clientNum, const char *arg );
void		G_QueueShuffle( void );
void		G_RunShuffle( void );
void		G_NumberDuelQueue( void );
void		G_RefreshDuelQueue( void );


// WARMUP, READY-UP AND ROUND STATE

void		G_SetWarmupTime( int warmupTime );
void		G_SetRoundState( roundState_t state, int transitionTime );
qboolean	G_InWarmup( void );
void		G_ThawWeapons( void );
const char	*G_ReadyUpBlockedReason( void );
void		G_SetClientReady( int clientNum, qboolean ready );
void		G_ClearReady( void );
void		G_ReadyEveryone( void );
void		G_CheckWarmup( void );
void		G_ClientForfeit( gentity_t *ent );
