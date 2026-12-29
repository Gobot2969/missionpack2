// By Dimmskii
//
// ai_comp_team.c -- how competitive bots work with their team
//
// id's team leader keeps giving the orders, to them as to anybody else, and players can
// too. What is in here tells the leader what they are good at, and carries orders out
// in their own way.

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
#include "ai_team.h"

/*
=================
BotComp_Strategy

How many the leader sends forward. id's leaders start out cautious and flip a coin every
few minutes. These go by the score and the clock once it matters, and until then the
better they are the more they press.
=================
*/
static int BotComp_Strategy( bot_state_t *bs ) {
	int		team = BotTeam( bs );
	int		ahead, left;

	if ( g_timelimit.integer > 0 && !G_InWarmup() ) {
		ahead = level.teamScores[team] - level.teamScores[ OtherTeam( team ) ];
		left = g_timelimit.integer * 60000 - ( level.time - level.startTime );
		if ( ahead && left < g_timelimit.integer * 60000 / 4 ) {
			return ahead > 0 ? 0 : CTFS_AGRESSIVE;
		}
	}
	return bot_comp_strength.value >= 40 ? CTFS_AGRESSIVE : 0;
}

/*
=================
BotComp_TeamThink

Called every think before anything is decided.
=================
*/
void BotComp_TeamThink( bot_state_t *bs ) {
	int		task, i;

	if ( !GT_IsTeam( g_gametype.integer ) ) {
		return;
	}

	// What the role is good for, once it's known. Whatever a rune or somebody else makes
	// of it later stands.
	task = BotComp_RoleTask( bs );
	if ( task >= 0 && bs->comp.taskTeam != BotTeam( bs ) ) {
		bs->comp.taskTeam = BotTeam( bs );
		if ( task && !( bs->teamtaskpreference & ( TEAMTP_ATTACKER | TEAMTP_DEFENDER ) ) ) {
			bs->teamtaskpreference |= task;
			BotSetTeamMateTaskPreference( bs, bs->client, task );
		}
	}

	// only matters while it's the leader
	i = BotComp_Strategy( bs );
	if ( ( bs->ctfstrategy & CTFS_AGRESSIVE ) != i ) {
		bs->ctfstrategy = ( bs->ctfstrategy & ~CTFS_AGRESSIVE ) | i;
		bs->forceorders = qtrue;
	}
}
