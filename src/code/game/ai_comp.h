// By Dimmskii
//
// ai_comp.h -- competitive bots, see ai_comp.c

// The skill that turns them on. 1 to 5 stay id's own bots.
#define BOT_SKILL_COMP		6

#define BotIsComp( bs )		( (bs)->settings.skill >= BOT_SKILL_COMP )

// Kept in every bot_state_t and cleared along with it.
typedef struct {
	float		weaponTime;		// last time the bot picked another weapon
	float		aimTime;		// last time the ideal view was worked out
	int			aimEnemy;		// who that was for
	vec3_t		aimAngles;		// where the enemy was, without the error
	float		aimSpeed[2];	// how fast that moves, degrees per second
	float		aimError[2];	// drifts around, degrees
	qboolean	aimOwned;		// the view is ours to turn until aimTime runs out
} botComp_t;

struct bot_state_s;

void		BotComp_RegisterCvars( void );
void		BotComp_UpdateCvars( void );

// These answer qfalse when they leave the decision to the vanilla code.
qboolean	BotComp_ChooseWeapon( struct bot_state_s *bs );
qboolean	BotComp_AimAtEnemy( struct bot_state_s *bs );
qboolean	BotComp_ChangeViewAngles( struct bot_state_s *bs, float thinktime );

float		BotComp_ReactionTime( struct bot_state_s *bs );
qboolean	BotComp_OnTarget( struct bot_state_s *bs );
