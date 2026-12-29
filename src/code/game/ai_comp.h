// By Dimmskii
//
// ai_comp.h -- competitive bots, see ai_comp.c, ai_comp_hook.c, ai_comp_move.c, ai_comp_roles.c
// and ai_comp_team.c

// The skill that turns them on. 1 to 5 stay id's own bots.
#define BOT_SKILL_COMP		6

#define BUTTON_HOOK			32		// see Hook_Fire

#define BotIsComp( bs )		( (bs)->settings.skill >= BOT_SKILL_COMP )

#define MAX_COMP_ITEMS		64

// Kept in every bot_state_t and cleared along with it.
// What there is to say to the team, see compSays
typedef enum {
	SAY_OFFENSE,
	SAY_DEFENSE,
	SAY_INPOSITION,
	SAY_FOLLOWING,
	SAY_FLAGTAKEN,
	SAY_BASEATTACK,
	SAY_PRAISE,
	SAY_COUNT
} compSay_t;

typedef struct {
	float		weaponTime;		// last time the bot picked another weapon
	float		aimTime;		// last time the ideal view was worked out
	int			aimEnemy;		// who that was for
	vec3_t		aimAngles;		// where the enemy was, without the error
	float		aimSpeed[2];	// how fast that moves, degrees per second
	float		aimError[2];	// drifts around, degrees
	qboolean	aimOwned;		// the view is ours to turn until aimTime runs out

	// indexed like compItems in ai_comp.c
	int			itemBack[MAX_COMP_ITEMS];	// level.time the bot thinks it's back, 0 if it's there
	int			itemShun[MAX_COMP_ITEMS];	// leave it alone until then, it couldn't be reached
	int			itemGoal;		// what it is going for + 1, 0 for nothing
	int			itemGoalTime;	// since when
	int			itemGoalLimit;	// give up then
	int			itemPickTime;	// next time to reconsider
	int			itemThinkTime;	// last BotComp_Think

	int			seenTime;		// last time the bot had an enemy in sight to aim at
	vec3_t		seenSpot;		// where that was

	// for ai_comp_move.c, times are level.time
	int			hopTime;		// when the plan was made, 0 for no plan
	vec3_t		hopTarget;		// straight ahead to there
	int			hopGoal;		// area it's going to
	qboolean	hopEnds;		// and nothing tricky before that
	float		hopRoom;		// how far until the way gets tricky
	float		hopSkill;		// 0 to 1
	int			hopSide;		// which way it's strafing, 1 or -1
	int			landTime;		// last time in the air
	int			stuckTime;		// when it was at stuckSpot
	vec3_t		stuckSpot;
	int			hopShun;		// leave it to the engine until then
	int			rocketTime;		// when to rocket jump, looking that way
	vec3_t		rocketAngles;
	int			cmdTime;		// when the command below was worked out
	qboolean	cmdOurs;		// it isn't what the engine came up with
	vec3_t		cmdDir;
	int			cmdUp;
	int			cmdButtons;
	int			flightTime;		// last rocket jump or hook, up in the air on purpose
	vec3_t		lastFloor;		// where it last stood
	qboolean	padFlight;		// off a jump pad, until it lands

	// for ai_comp_hook.c, times are level.time
	int			hookTime;		// when it was fired, 0 if it isn't out
	int			hookPulled;		// since when it pulls, 0 if it doesn't yet
	int			hookFired;		// when the button went down
	vec3_t		hookAngles;
	vec3_t		hookRelease;	// let go there
	qboolean	hookRescue;		// anywhere with a floor will do

	// for ai_comp_roles.c, times are level.time
	int			lastStack;		// health and armor as of the last think
	int			panicUntil;
	int			panicNext;
	int			panicSaid;		// said something about the one that ends then
	int			perchUntil;
	int			perchNext;
	int			lobTime;		// next time to work out a grenade throw
	float		lobPitch;
	qboolean	lobFound;
	int			spot;			// where the role wants to go + 1, 0 for nowhere

	int			viaKey;			// the trip viaSpot was chosen for
	int			viaSpot;		// go by there first + 1, 0 for straight there
	int			viaUntil;
	int			hunted;			// client + 1
	int			huntUntil;

	// for ai_comp_team.c, times are level.time
	int			taskTeam;		// the team that knows what it's good at
	int			post;			// where it's defending from + 1, 0 for nowhere yet
	int			postArea;		// what it's defending
	int			postUntil;		// 0 until it gets there
	float		postOrder;		// the order it said it's in position for
	int			taskTell;		// tell the leader then, 0 for done

	compSay_t	say;			// about to say that
	int			sayTo;			// client, or -1 for the team
	int			sayTime;		// then, 0 for nothing
	int			sayItemTime;	// not about items again before that
	int			killsSeen;
	int			scoreSeen;
	int			flagGone;
	qboolean	hadQuad;
	int			mate;			// who it said it's following + 1
	int			mateTold;		// not again before that

	int			backup;			// helping out against that client + 1
	int			backupUntil;
	int			backupNext;		// next time to consider it
} botComp_t;

// What BotComp_ItemGoal wants done
typedef enum {
	COMP_GOAL_NONE,		// nothing worth it, let the vanilla code choose
	COMP_GOAL_MOVE,
	COMP_GOAL_WAIT		// there already, waiting for it to come back
} compGoal_t;

#ifndef MAX
#define MAX( a, b )		( ( a ) > ( b ) ? ( a ) : ( b ) )
#define MIN( a, b )		( ( a ) < ( b ) ? ( a ) : ( b ) )
#endif

struct bot_state_s;
struct bot_goal_s;
struct bot_moveresult_s;

extern vmCvar_t	bot_comp_strength;

void		BotComp_RegisterCvars( void );
void		BotComp_UpdateCvars( void );
void		BotComp_Think( struct bot_state_s *bs );

// These answer qfalse when they leave the decision to the vanilla code.
qboolean	BotComp_ChooseWeapon( struct bot_state_s *bs );
qboolean	BotComp_AimAtEnemy( struct bot_state_s *bs );
qboolean	BotComp_ChangeViewAngles( struct bot_state_s *bs, float thinktime );

compGoal_t	BotComp_ItemGoal( struct bot_state_s *bs, int tfl, struct bot_goal_s *goal );

// ai_comp_move.c
void		BotComp_PlanMove( struct bot_state_s *bs, struct bot_goal_s *goal, struct bot_moveresult_s *result );
void		BotComp_MoveCommand( struct bot_state_s *bs, usercmd_t *cmd );
float		BotComp_HopSkill( void );
float		BotComp_RocketSkill( void );
qboolean	BotComp_FreeRockets( struct bot_state_s *bs );

int			BotComp_FlyThrough( int clientNum, const vec3_t start, const vec3_t speed, vec3_t land, qboolean choice );
qboolean	BotComp_FloorAhead( int clientNum, const vec3_t start, const vec3_t speed, qboolean near );
qboolean	BotComp_SafeFlight( int clientNum, const vec3_t start, const vec3_t velocity, qboolean choice );
qboolean	BotComp_SolidFloor( int entityNum );

// ai_comp_hook.c
qboolean	BotComp_PlanHook( struct bot_state_s *bs, qboolean rescue );
qboolean	BotComp_HookCommand( struct bot_state_s *bs, usercmd_t *cmd );

// ai_comp_team.c
void		BotComp_TeamThink( struct bot_state_s *bs );
void		BotComp_Say( struct bot_state_s *bs, compSay_t what, int to );
void		BotComp_SayItem( struct bot_state_s *bs, const char *phrase, const char *name );
void		BotComp_GotAway( struct bot_state_s *bs );
void		BotComp_CallOut( struct bot_state_s *bs, int enemy, vec3_t origin );
qboolean	BotComp_CalledOut( struct bot_state_s *bs, int enemy );
compGoal_t	BotComp_BackupGoal( struct bot_state_s *bs, int tfl, struct bot_goal_s *goal );
compGoal_t	BotComp_DefendGoal( struct bot_state_s *bs, struct bot_goal_s *goal );

// ai_comp_roles.c
int			BotComp_RoleTask( struct bot_state_s *bs );
compGoal_t	BotComp_SpotGoal( const vec3_t origin, int area, struct bot_goal_s *goal );
float		BotComp_RoleFondness( struct bot_state_s *bs, int weapon, float dist );
float		BotComp_RolePractice( struct bot_state_s *bs );
float		BotComp_RoleItemLove( struct bot_state_s *bs, float *patience );
void		BotComp_RoleDistance( struct bot_state_s *bs, float *dist, float *range );
void		BotComp_RoleThink( struct bot_state_s *bs );
qboolean	BotComp_RoleAggression( struct bot_state_s *bs, float *aggression );
compGoal_t	BotComp_RoleGoal( struct bot_state_s *bs, int tfl, struct bot_goal_s *goal );
compGoal_t	BotComp_HuntGoal( struct bot_state_s *bs, int tfl, struct bot_goal_s *goal );
qboolean	BotComp_Detour( struct bot_state_s *bs, int tfl, struct bot_goal_s *goal, int key, float most );
void		BotComp_RoleAct( struct bot_state_s *bs );

// shared between the two
qboolean	BotComp_HasItems( void );
qboolean	BotComp_KnowsMap( void );
int			BotComp_FindItemArea( const vec3_t origin );
void		BotComp_AimAlong( struct bot_state_s *bs, const vec3_t angles, const vec3_t spot );

float		BotComp_ReactionTime( struct bot_state_s *bs );
qboolean	BotComp_OnTarget( struct bot_state_s *bs );
