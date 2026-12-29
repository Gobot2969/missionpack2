# Competitive bots (skill 6)

Skill 1 to 5 are id's bots, untouched. Skill 6 switches a bot over to our own code
in `src/code/game/ai_comp*.c`. How good they are is one cvar, `bot_comp_strength`
(0 to 100), not more skill numbers. Cvars only they read start with `bot_comp_`.

## How it hangs together

- `BotIsComp( bs )` is the only test. It looks at the bot's own skill, so both kinds
  can play in the same match.
- Vanilla functions ask first, in one line:
  `if (BotIsComp(bs) && BotComp_ChooseWeapon(bs)) return; // ~Dimmskii`.
  Answering `qfalse` hands the decision back, so anything not written yet, or not
  worth writing (obelisks, enemies out of sight), stays vanilla.
- `bs->comp` holds their state and is cleared with the rest of `bot_state_t`.
- Character files stop at skill 5, so they load that. Only names, looks, chat and
  what is still vanilla come from there.
- Go by the rules in play, not the gametype. `BotComp_WeaponInfo` reads the damage,
  splash, reload and velocity cvars, so a factory needs no special case. It has to
  match `g_weapon.c` and `g_missile.c`.

Done: weapon choice, aim, turning, when to shoot, item timing, roles, jumping about,
rocket jumps where they are free, varied routes, the grappling hook, team play.

## Strength

`bot_comp_strength` is meant to change the feel, not only the results. Towards 0 a bot
goes by what people on public servers like to have out (`BotComp_WeaponTaste`):
rockets, rail and shotgun at any distance, its role's favorite above all. Towards 100
it goes by what works there (`BotComp_WeaponScore`), mostly lightning and plasma up
close and rail far off, and roles show less in the choice. Reactions, aim, turning,
item timing and grenade throws tighten along with it.

## Items

`BotComp_Think` runs every think, fighting or not, and keeps each bot's own idea of
when every item is back. It plays by the players' rules: exact times only for what
`CheckItemPositions` shows everybody a timer for (`g_itemVisibility` and
`g_itemTimers`), otherwise what the bot heard being taken nearby or found missing,
with an error that shrinks with strength.

`BotComp_ItemGoal` replaces id's long term item goal, also while retreating. It
weighs what the item would do for the bot now against the trip and the wait. Only
armor, mega and powerups are worth waiting for. Team mates leave each other's items
alone.

Competitive against competitive at strength 50, with this code on for one side only,
32 matches on eight maps:

| | with | without |
| --- | --- | --- |
| Red armor | 67 | 25 |
| Yellow armor | 69 | 38 |
| Mega | 29 | 6 |
| Quad | 17 | 3 |
| Kills | 415 (59%) | 289 |

## Roles

`ai_comp_roles.c` deals every competitive bot a role when it joins, different ones
within a team as far as they go round. A role changes habits, not strength, and
nobody is told about it. Everything a role does is a number in the `compRoles` table,
ready to become a `bot_comp_roles_` cvar.

- **Straight**: no habits.
- **Panicker**: when hurt below 60% of what it spawned with, runs for the nearest
  place the enemy can't see, for 3.5 seconds.
- **Nade spammer**: likes the grenade launcher, and keeps lobbing at where somebody
  just disappeared. It works out the bounces first.
- **Sniper**: rails and chill. Holds a place with a long view, moves on when hit or
  bored, and keeps its distance.
- **Rocket heavy**: rockets for everything, corners included.
- **Shafter**: lightning, from just inside its range.
- **Wingman**: stays with a team mate, a player rather than a bot. Team gametypes only.
- **Hoarder**: armor, mega and powerups before anything else. Only dealt where there
  are items.

Spawn points double as places to hide or hold, so this works in Clan Arena and Arena
too, where there are no items to run to.

Share of the kills for a whole team of one role against the same bots without, give
or take 5 to 7 points:

| | TDM | Clan Arena weapons |
| --- | --- | --- |
| Panicker | 51% | 47% |
| Nade spammer | 49% | 44% |
| Sniper | 57% | 51% |
| Rocket heavy | 44% | 51% |
| Shafter | 50% | 49% |
| Wingman | 51% | 52% |
| Hoarder | 47% | - |
| Mixed, as dealt | 46% | 47% |

What evens them out is `practice`: a role aims steadier with its favorite, which makes
up for that not always being the best choice. Without it a team of snipers got 28% in
Clan Arena. The other way to even things out, letting a role drop its favorite when it
doesn't suit, also takes the character out of it.

## Movement

The engine still finds the way, but only ever runs it. `ai_comp_move.c` takes over the
controls where the way ahead is plain running: circle jump, then strafe jumps, each one
off again on the frame it lands so friction never gets a say.

- `BotComp_PlanMove` runs every think, after `trap_BotMoveToGoal`. It follows the
  predicted route up to the first thing that needs the engine's own footwork (jump
  pads, teleporters, lifts, ladders, water) and picks the furthest point it can go
  straight for. In the air it does so from where the jump will land, so the next one
  is planned before the ground is there.
- `BotComp_MoveCommand` runs every frame on the finished command and pushes at the
  angle that gains the most. Movement doesn't depend on where a bot looks, so aim is
  left alone.
- Every jump is flown through first: it needs a landing, no lava, slime or void, and
  then room to stop or to jump again. The same check lets them jump gaps where there is
  floor on the other side.
- `BotComp_WayClear` has to walk the way along the floor. A straight trace to somewhere
  higher passes over a lip that the feet run into: on mp2team1_b2 (Frozen Colors) bots
  were stuck beside both flag platforms 11% of the time, id's 0.5%, now 0.1%. And
  whoever doesn't get 60 units away within a second leaves it to the engine for two.
- They also run through items instead of slowing down for them as the engine does.
- No jumping up to strength 10, all of it from 50 (`BotComp_HopSkill`).
- Lifts, moving platforms and flights off a jump pad belong to the engine.

**Rocket jumps** are a way of getting around wherever they are free
(`BotComp_FreeRockets`): `g_noSelfDamage`, or an arena gametype, where `G_Damage` never
hurts the attacker. With rockets to spare and nobody to shoot at, travelling bots carry
the launcher and at every chance try a few directions and angles, shooting backwards at
the floor. `BotComp_RocketKick` works out the push the way `G_RadiusDamage` does, the
flight is flown through, and the best one is taken unless hopping would be more than 0.3 s
quicker. Asking for a gain of 0.15 s gave far fewer jumps for the same kills (217 to 223),
allowing a loss of 0.6 s cost fights (189 to 234). They land within about 100 units of that. The engine's own rocket jumps
(stop on an exact spot, look straight down) are still there where id's rules allow them.
From strength 20, at every chance from 60. Not in the round countdown, nothing
fires then.

**Edges.** `BotComp_MindTheGap` looks at every finished command, also what id's fighting
moves came up with, and takes out steps, jumps and air pushes that end in the void, lava
or a `trigger_hurt`. Logging every fatal fall on q3dm17 and q3dm14 showed that nearly all
of them were id's strafing and jumping in a fight. With the guard on one side only: 18
suicides to 45 there, no speed or kills lost.

**The grappling hook** (`ai_comp_hook.c`) is used wherever a factory hands it out
(`g_startingWeapons` 512), whatever `bot_grapple` says: that one only lets id's bots
follow hook routes in the aas file, and none of the retail maps have any. A few random
directions are looked at each time. For a wall in reach it flies through being pulled
there and let go at three points along the line, and takes the best if that beats
hopping by 0.3 s. When the hook holds it is worked out again from where the bot really
is. Letting go keeps the 800 ups, and it hops on from there. Like rockets not with
somebody in sight, and from strength 20.

A bot that is falling with nowhere to land looks for anything that leads back to a
floor, fight or no fight.

- `Hook_Fire` runs before `Pmove`, so it goes by the view of the frame before. Aim one
  frame, shoot in the next. Rockets are fired after `Pmove`, there one frame will do.
- On a listen server `BotUpdateInput` runs every frame drawn, the game only `sv_fps`
  times a second. Anything that takes steps from frame to frame has to go by
  `level.time`, not by calls: the hook was let go again before the game ever saw the
  button (1 of 254 held at 125 fps). `BotComp_MoveCommand` works things out once per
  game frame and repeats that. Test on a listen server as well as a dedicated one.
- `fire_grapple` starts the hook 50 ms late to make up for a player's lag. A bot has
  none, and its hook set off backwards into the wall behind it. Fixed for bots there.

With the hook on one side only, strength 50: average speed 379 to 336 in TDM, 423 to
around 390 in Clan Arena, kills about even everywhere (473 to 493). On q3dm17, q3dm14
and q3dm19 the void got 1 of those with a hook and 26 of those without.

**Routes.** The engine only knows the shortest way. `BotComp_Detour` sends some trips by
way of a spawn point elsewhere if that's at most 1.3 times as long, 1.6 without items.
Never for the major items, those are about being on time. Where there is nothing to pick
up, `BotComp_HuntGoal` picks somebody to go after, rather whoever is near, and changes
its mind now and then. `BotArenaPickEnemyToKill` always takes the lowest client number,
for everybody. On ospra3map1 the five most visited places went from 28% of the time to
14%; on item maps a quarter of the trips take a detour, but the items still decide where
bots spend their time. No difference in kills either way.

Average speed while moving without an enemy, with and without, strength 50: 332 to 291
in TDM on the eight maps, 412 to 295 in Clan Arena on ospra3map1, and above 400 for 21%
and 46% of the time instead of never. With rocket jumps it's around 420 on ospra3map1,
and 267 kills to 230 against the same bots without them on six maps.

Pushing sideways to turn faster in the air was slower overall (312 to 336).

## With the team

`ai_comp_team.c`. id's leader keeps giving the orders and players still can; this fits
the roles in with that.

- **Preferences.** A role has a `task`, which goes in as id's `teamtaskpreference`, so the
  leader sorts them that way: nade spammers and snipers defend, rocketeers, shafters and
  wingmen attack. They tell the leader too, who may be a player.
- **Strategy.** From strength 40 the leader uses id's aggressive orders: 42% of the time
  attacking to 30%, 124 flag grabs to 104, kills even. In the last quarter of the time
  limit the score decides.
- **Defending.** Everybody takes a post near the flag (`BotComp_PickPost`), one each,
  snipers further back and for longer. Hurt bots see to that first. Holding posts for
  long lost fights, being on the move is safer.
- **Calling out.** Whoever a bot sees is known to its team for three seconds
  (`BotComp_CallOut`). One healthy team mate within six seconds may come to help, and
  bots that hunt rather go for those. Kills even.
- **Talking.** `BotComp_Say` for the voices, `BotComp_SayItem` for phrases, both ones id's
  bots have already. A moment's delay, one bot at a time, more of it the higher the
  strength; showing off goes the other way. `bot_nochat` turns all of it off, though not
  id's own voices.

All character, weight and chat files are still loaded for skill 6, at skill 5.

## Tried and dropped

All competitive against competitive at strength 50, new code on one side, sides
swapped, margin about 3 to 4 points either way.

- **When to fight or back off.** Weighing both sides' stack, weapon and numbers came
  to 47% against id's rule, simpler rules to 46%. "Always fight" and "never fight"
  looked clearly worse in earlier runs. id's rule does well because backing off means
  shooting on the way to an item. Beware of damage per second by state: it makes
  fighting look best at any health, but only because bots fight when things already
  go well.
- **Fighting distance by weapon** instead of id's fixed 140 units: 49%.
- **Dodging the other way more often**: 47%. Both together: 52%.

This is bots against bots, whose aim doesn't mind a dodge the way a player's does.
Dodging may still be worth having against people; that takes people to find out.

## Measuring

`timescale` stretches server frames along with everything else. At 2 a server needs
twice the `sv_fps` for bots to steer as finely as they do in a real match.

Teams of three with the same characters in TDM on eight maps, competitive against
Nightmare:

| `bot_comp_strength` | 0 | 25 | 50 | 75 | 100 |
| --- | --- | --- | --- | --- | --- |
| Share of the kills | 35% | 55% | 60% | 73% | 77% |

230 to 370 kills each, so give or take 5 to 6 points. Before item timing, 50 also got 62%
with Clan Arena weapons.

- **Swap sides.** Identical bots on both teams gave red only 44%. Every comparison
  needs each side playing red half the time, and a control run now and then.
- **Get enough kills.** 100 kills are good to about 10 points, 1000 to 3.
- **No faster than `timescale 2`.** Above that bots think every 200 ms instead of 100,
  which cripples these bots far more than id's.

`BotComp_WeaponScore` is fitted to the damage per second logged for each weapon by
distance. Measure again after changing the aim.

Between bots, the team that was added first used to win 60% to 65% of the kills in Clan
Arena, 71% with id's bots, whichever color it was. `BotAIStartFrame` told the botlib
where everybody is once per think time, in the frame in which the lowest client numbers
think. The others think up to 83 ms later and aimed at where people had been. It does so
now whenever a bot is about to think: 51% and 48% either way round, 56% with id's bots.
Not it: the order of respawning, moving, or looking for enemies. An odd and even frames
test pointed at the order of moving, but only because it lined up with the think time.

## Reading other people's bots

Several projects are worth learning from, but not all can be copied into this GPLv3
repo. Devotion and zzqAI are GPLv2 without "or later" in their new files; Trinity and
BrainWorks state no licence; CPMA is closed. OpenArena and ratmod's `ai_*.c` say "or
later". Nothing here is copied from any of them.

The hook needs grapple routes in a map's `.aas` to travel by, and the stock maps
checked (q3dm6, q3dm17, q3ctf1, q3tourney2) have none.
