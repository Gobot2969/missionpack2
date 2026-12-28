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

Done: weapon choice, aim, turning, when to shoot, item timing. Next: when to fight or
back off, per-match roles, then the grapple.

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

Competitive against competitive at strength 50 on eight maps, with this code on for
one side only:

| | timers shown (8 matches) | `g_itemTimers 0` (16 matches) |
| --- | --- | --- |
| Red armor | 23 to 3 | 29 to 13 |
| Yellow armor | 18 to 7 | 29 to 23 |
| Mega | 5 to 3 | 9 to 5 |
| Quad | 3 to 1 | 4 to 6 |
| Kills | 96 to 88 | 184 to 174 |

So they own the armor but don't make much of it yet. Whether to fight or back off is
still id's code, which doesn't know about being better stacked; that is the thing to
write next.

## Measuring

Two teams of three with the same characters, competitive against Nightmare, share
of the kills, before item timing:

| `bot_comp_strength` | 0 | 25 | 50 | 75 | 100 |
| --- | --- | --- | --- | --- | --- |
| TDM, four maps | 31% | 55% | 54% | 61% | 72% |
| Clan Arena weapons, four maps | 22% | - | 62% | - | 72% |
| Instagib, q3dm17 | 16% | - | - | - | 74% |

With item timing, TDM came to 39%, 70% and 76% at strength 0, 50 and 100.

Around a hundred kills or fewer per cell, so read a few percent as noise.

Don't run these faster than `timescale 2`. Bots then think every 200 ms instead of
100, which cripples these bots far more than id's.

`BotComp_WeaponScore` is fitted to the damage per second logged for each weapon by
distance. Measure again after changing the aim.

## Reading other people's bots

Several projects are worth learning from, but not all can be copied into this GPLv3
repo. Devotion and zzqAI are GPLv2 without "or later" in their new files; Trinity and
BrainWorks state no licence; CPMA is closed. OpenArena and ratmod's `ai_*.c` say "or
later". Nothing here is copied from any of them.

The hook needs grapple routes in a map's `.aas` to travel by, and the stock maps
checked (q3dm6, q3dm17, q3ctf1, q3tourney2) have none.
