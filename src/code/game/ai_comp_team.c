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
#include "ai_chat.h"
#include "../../ui/menudef.h"		// for the voice chats

extern bot_state_t	*botstates[MAX_CLIENTS];

/*
=======================================================================

  SAYING SO

  With the voices and phrases that are there for id's bots already. bot_nochat keeps
  them quiet.

=======================================================================
*/

static const struct {
	char	*voice;
	int		gap;		// milliseconds until anybody in the team says it again
} compSays[SAY_COUNT] = {
	{ VOICECHAT_WANTONOFFENSE,	0 },		// SAY_OFFENSE
	{ VOICECHAT_WANTONDEFENSE,	0 },		// SAY_DEFENSE
	{ VOICECHAT_INPOSITION,		0 },		// SAY_INPOSITION
	{ VOICECHAT_ONFOLLOW,		0 },		// SAY_FOLLOWING
	{ VOICECHAT_ENEMYHASFLAG,	10000 },	// SAY_FLAGTAKEN
	{ VOICECHAT_BASEATTACK,		20000 },	// SAY_BASEATTACK
	{ VOICECHAT_PRAISE,			10000 },	// SAY_PRAISE
};

static int	compSaid[TEAM_NUM_TEAMS][SAY_COUNT];	// level.time

/*
=================
BotComp_Say

Says something to a team mate or to the team (-1), in a moment. One thing at a time,
and only what nobody else has just said.
=================
*/
void BotComp_Say( bot_state_t *bs, compSay_t what, int to ) {
	if ( bot_nochat.integer || !GT_IsTeam( g_gametype.integer ) || bs->comp.sayTime || to == bs->client ) {
		return;
	}
	// players who are after winning keep each other posted, others less so
	if ( compSays[what].gap && random() > 0.4f + 0.006f * bot_comp_strength.value ) {
		return;
	}
	bs->comp.say = what;
	bs->comp.sayTo = to;
	bs->comp.sayTime = level.time + 400 + (int)( random() * 1500 );
}

/*
=================
BotComp_SayItem

Lets the team know about one of the big items, so they don't all go there.
=================
*/
void BotComp_SayItem( bot_state_t *bs, const char *phrase, const char *name ) {
	static int	said[TEAM_NUM_TEAMS];
	int			team = BotTeam( bs );

	if ( bot_nochat.integer || !GT_IsTeam( g_gametype.integer ) || BotNumTeamMates( bs ) < 2
		|| level.time < bs->comp.sayItemTime || ( said[team] && level.time - said[team] < 10000 )
		|| random() > 0.2f + 0.006f * bot_comp_strength.value ) {
		return;
	}
	said[team] = level.time;
	bs->comp.sayItemTime = level.time + 25000;
	BotAI_BotInitialChat( bs, (char *)phrase, name, NULL );
	trap_BotEnterChat( bs->cs, 0, CHAT_TEAM );
}

/*
=================
BotComp_GotAway

Panicked and lived to tell. Only says anything where id's bots do, not to a team.
=================
*/
void BotComp_GotAway( bot_state_t *bs ) {
	// once each time
	if ( bs->enemy < 0 || bs->comp.panicSaid == bs->comp.panicUntil ) {
		return;
	}
	bs->comp.panicSaid = bs->comp.panicUntil;
	if ( BotChat_HitNoDeath( bs ) ) {
		trap_BotEnterChat( bs->cs, 0, bs->chatto );
	}
}

/*
=================
BotComp_Chatter
=================
*/
static void BotComp_Chatter( bot_state_t *bs ) {
	int			team = BotTeam( bs );
	int			score, gone;
	qboolean	quad;

	// a bit of showing off after a kill, the more casual the more of it
	if ( bs->num_kills != bs->comp.killsSeen ) {
		if ( bs->num_kills > bs->comp.killsSeen && bs->enemy < 0 && random() < 0.3f - 0.0025f * bot_comp_strength.value ) {
			trap_EA_Gesture( bs->client );
		}
		bs->comp.killsSeen = bs->num_kills;
	}

	if ( !GT_IsTeam( g_gametype.integer ) || ( team != TEAM_RED && team != TEAM_BLUE ) ) {
		return;
	}

	if ( bs->comp.sayTime && level.time >= bs->comp.sayTime ) {
		bs->comp.sayTime = 0;
		if ( !compSays[bs->comp.say].gap || !compSaid[team][bs->comp.say]
			|| level.time - compSaid[team][bs->comp.say] > compSays[bs->comp.say].gap ) {
			compSaid[team][bs->comp.say] = level.time;
			BotVoiceChat( bs, bs->comp.sayTo, compSays[bs->comp.say].voice );
		}
	}

	quad = ( bs->cur_ps.powerups[PW_QUAD] > level.time );
	if ( quad && !bs->comp.hadQuad ) {
		bs->comp.sayItemTime = 0;
		BotComp_SayItem( bs, "getitem_gotit", "Quad Damage" );
	}
	bs->comp.hadQuad = quad;

	if ( g_gametype.integer != GT_CTF ) {
		return;
	}
	gone = ( team == TEAM_RED ? bs->redflagstatus : bs->blueflagstatus );
	if ( gone && !bs->comp.flagGone ) {
		BotComp_Say( bs, SAY_FLAGTAKEN, -1 );
	}
	bs->comp.flagGone = gone;

	score = level.teamScores[team];
	if ( score > bs->comp.scoreSeen && !BotCTFCarryingFlag( bs ) ) {
		BotComp_Say( bs, SAY_PRAISE, -1 );
	}
	bs->comp.scoreSeen = score;

	if ( bs->ltgtype == LTG_DEFENDKEYAREA && bs->comp.seenTime > level.time - 300
		&& Distance( bs->comp.seenSpot, bs->teamgoal.origin ) < 1000 ) {
		BotComp_Say( bs, SAY_BASEATTACK, -1 );
	}
}


/*
=======================================================================

  WHERE THEY ARE

  A bot with somebody in sight lets its team know where, and team mates close by may
  come to help. Only what one of them really sees gets around.

=======================================================================
*/

#define CALL_FRESH		3000		// milliseconds

static struct {
	int		time;			// level.time, 0 for never
	int		reporter;
	int		area;
	vec3_t	origin;
} compCalls[TEAM_NUM_TEAMS][MAX_CLIENTS];

/*
=================
BotComp_CallOut
=================
*/
void BotComp_CallOut( bot_state_t *bs, int enemy, vec3_t origin ) {
	int		team = BotTeam( bs );
	int		area;

	if ( enemy < 0 || enemy >= MAX_CLIENTS || !GT_IsTeam( g_gametype.integer )
		|| ( compCalls[team][enemy].time && level.time - compCalls[team][enemy].time < 300 ) ) {
		return;
	}
	area = trap_BotReachabilityArea( origin, enemy );
	if ( !area ) {
		return;
	}
	compCalls[team][enemy].time = level.time;
	compCalls[team][enemy].reporter = bs->client;
	compCalls[team][enemy].area = area;
	VectorCopy( origin, compCalls[team][enemy].origin );
}

/*
=================
BotComp_CalledOut

Did somebody else in the team just see them?
=================
*/
qboolean BotComp_CalledOut( bot_state_t *bs, int enemy ) {
	int		team = BotTeam( bs );

	return ( compCalls[team][enemy].time && level.time - compCalls[team][enemy].time < CALL_FRESH
		&& compCalls[team][enemy].reporter != bs->client );
}

/*
=================
BotComp_BackupGoal

Goes to help out, if it's near and there's nobody on the way yet.
=================
*/
compGoal_t BotComp_BackupGoal( bot_state_t *bs, int tfl, bot_goal_t *goal ) {
	int		team = BotTeam( bs );
	int		i, j, time, best, bestTime;

	if ( !GT_IsTeam( g_gametype.integer ) || bs->enemy >= 0 || bs->ltgtype ) {
		bs->comp.backup = 0;
		return COMP_GOAL_NONE;
	}

	if ( !bs->comp.backup && level.time > bs->comp.backupNext ) {
		bs->comp.backupNext = level.time + 1000;
		// not in a state to be of any help
		if ( bs->comp.lastStack < getHealthSoftLimit() ) {
			return COMP_GOAL_NONE;
		}
		best = -1;
		bestTime = 600;		// hundredths of a second
		for ( i = 0 ; i < level.maxclients ; i++ ) {
			if ( !BotComp_CalledOut( bs, i ) || g_entities[i].health <= 0 ) {
				continue;
			}
			for ( j = 0 ; j < level.maxclients ; j++ ) {
				if ( j != bs->client && botstates[j] && botstates[j]->inuse && botstates[j]->comp.backup == i + 1
					&& BotSameTeam( bs, j ) ) {
					break;
				}
			}
			if ( j < level.maxclients ) {
				continue;
			}
			time = trap_AAS_AreaTravelTimeToGoalArea( bs->areanum, bs->origin, compCalls[team][i].area, tfl );
			if ( time && time < bestTime ) {
				bestTime = time;
				best = i;
			}
		}
		if ( best < 0 ) {
			return COMP_GOAL_NONE;
		}
		// makes up its mind once, and playing together takes practice
		if ( random() > 0.2f + 0.006f * bot_comp_strength.value ) {
			bs->comp.backupNext = level.time + 5000;
			return COMP_GOAL_NONE;
		}
		bs->comp.backup = best + 1;
		bs->comp.backupUntil = level.time + 6000;
	}

	if ( !bs->comp.backup ) {
		return COMP_GOAL_NONE;
	}
	i = bs->comp.backup - 1;
	if ( level.time > bs->comp.backupUntil || g_entities[i].health <= 0
		|| Distance( compCalls[team][i].origin, bs->origin ) < 150 ) {
		bs->comp.backup = 0;
		return COMP_GOAL_NONE;
	}
	return BotComp_SpotGoal( compCalls[team][i].origin, compCalls[team][i].area, goal );
}


/*
=======================================================================

  WHO DOES WHAT

=======================================================================
*/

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

	BotComp_Chatter( bs );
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
			if ( g_gametype.integer == GT_CTF || g_gametype.integer == GT_1FCTF
				|| g_gametype.integer == GT_OBELISK || g_gametype.integer == GT_HARVESTER ) {
				bs->comp.taskTell = level.time + 3000 + (int)( random() * 15000 );
			}
		}
	}

	// the leader may well be a player
	if ( bs->comp.taskTell && level.time > bs->comp.taskTell ) {
		i = ClientFromName( bs->teamleader );
		if ( i >= 0 ) {
			if ( bs->teamtaskpreference & TEAMTP_ATTACKER ) {
				BotComp_Say( bs, SAY_OFFENSE, i );
			} else {
				BotComp_Say( bs, SAY_DEFENSE, i );
			}
			bs->comp.taskTell = 0;
		}
	}

	// only matters while it's the leader
	i = BotComp_Strategy( bs );
	if ( ( bs->ctfstrategy & CTFS_AGRESSIVE ) != i ) {
		bs->ctfstrategy = ( bs->ctfstrategy & ~CTFS_AGRESSIVE ) | i;
		bs->forceorders = qtrue;
	}
}
