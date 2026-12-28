// By Dimmskii
//
// ai_comp.h -- competitive bots, see ai_comp.c and ai_comp_roles.c

// The skill that turns them on. 1 to 5 stay id's own bots.
#define BOT_SKILL_COMP		6

#define BotIsComp( bs )		( (bs)->settings.skill >= BOT_SKILL_COMP )

#define MAX_COMP_ITEMS		64

// Kept in every bot_state_t and cleared along with it.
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

	// for ai_comp_roles.c, times are level.time
	int			lastStack;		// health and armor as of the last think
	int			panicUntil;
	int			panicNext;
	int			perchUntil;
	int			perchNext;
	int			lobTime;		// next time to work out a grenade throw
	float		lobPitch;
	qboolean	lobFound;
	int			spot;			// where the role wants to go + 1, 0 for nowhere
} botComp_t;

// What BotComp_ItemGoal wants done
typedef enum {
	COMP_GOAL_NONE,		// nothing worth it, let the vanilla code choose
	COMP_GOAL_MOVE,
	COMP_GOAL_WAIT		// there already, waiting for it to come back
} compGoal_t;

struct bot_state_s;
struct bot_goal_s;

void		BotComp_RegisterCvars( void );
void		BotComp_UpdateCvars( void );
void		BotComp_Think( struct bot_state_s *bs );

// These answer qfalse when they leave the decision to the vanilla code.
qboolean	BotComp_ChooseWeapon( struct bot_state_s *bs );
qboolean	BotComp_AimAtEnemy( struct bot_state_s *bs );
qboolean	BotComp_ChangeViewAngles( struct bot_state_s *bs, float thinktime );

compGoal_t	BotComp_ItemGoal( struct bot_state_s *bs, int tfl, struct bot_goal_s *goal );

// ai_comp_roles.c
float		BotComp_RoleFondness( struct bot_state_s *bs, int weapon, float dist );
float		BotComp_RolePractice( struct bot_state_s *bs );
float		BotComp_RoleItemLove( struct bot_state_s *bs, float *patience );
void		BotComp_RoleDistance( struct bot_state_s *bs, float *dist, float *range );
void		BotComp_RoleThink( struct bot_state_s *bs );
qboolean	BotComp_RoleAggression( struct bot_state_s *bs, float *aggression );
compGoal_t	BotComp_RoleGoal( struct bot_state_s *bs, int tfl, struct bot_goal_s *goal );
void		BotComp_RoleAct( struct bot_state_s *bs );

// shared between the two
qboolean	BotComp_HasItems( void );
qboolean	BotComp_KnowsMap( void );
int			BotComp_FindItemArea( const vec3_t origin );
void		BotComp_AimAlong( struct bot_state_s *bs, const vec3_t angles, const vec3_t spot );

float		BotComp_ReactionTime( struct bot_state_s *bs );
qboolean	BotComp_OnTarget( struct bot_state_s *bs );
