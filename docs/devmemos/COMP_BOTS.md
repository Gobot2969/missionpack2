# Competitive bots (skill 6)

Skill 1 to 5 are id's bots, untouched. Skill 6 switches a bot over to our own code
in `src/code/game/ai_comp.c`. How good they are is one cvar, `bot_comp_strength`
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

Done: weapon choice, aim, turning, when to shoot, item timing, roles. Next: the
grapple.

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

## Reading other people's bots

Several projects are worth learning from, but not all can be copied into this GPLv3
repo. Devotion and zzqAI are GPLv2 without "or later" in their new files; Trinity and
BrainWorks state no licence; CPMA is closed. OpenArena and ratmod's `ai_*.c` say "or
later". Nothing here is copied from any of them.

The hook needs grapple routes in a map's `.aas` to travel by, and the stock maps
checked (q3dm6, q3dm17, q3ctf1, q3tourney2) have none.
