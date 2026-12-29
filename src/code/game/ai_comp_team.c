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
BotComp_TeamThink

Called every think before anything is decided.
=================
*/
void BotComp_TeamThink( bot_state_t *bs ) {
	int		task;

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
}
