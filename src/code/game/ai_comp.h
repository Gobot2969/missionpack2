// By Dimmskii
//
// ai_comp.h -- competitive bots, see ai_comp.c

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

float		BotComp_ReactionTime( struct bot_state_s *bs );
qboolean	BotComp_OnTarget( struct bot_state_s *bs );
