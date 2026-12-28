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

Done: weapon choice, aim, turning, when to shoot. Next: item timing, then per-match
roles, then the grapple.

## Measuring

Two teams of three with the same characters, competitive against Nightmare, share
of the kills:

| `bot_comp_strength` | 0 | 25 | 50 | 75 | 100 |
| --- | --- | --- | --- | --- | --- |
| TDM, four maps | 31% | 55% | 54% | 61% | 72% |
| Clan Arena weapons, four maps | 22% | - | 62% | - | 72% |
| Instagib, q3dm17 | 16% | - | - | - | 74% |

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
