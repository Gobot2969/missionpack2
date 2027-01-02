# Quake III Ultimate Arena HUD and Menus

HUDs and menus are both made of `.menu` files. The format is the one from Team Arena
(and *missionpackplus*), with the parts Quake Live added to it, and a few additions of
[our own](#5-what-ultimate-arena-adds).

Those additions are backwards compatible: files made for Team Arena, missionpackplus or
Quake Live work the same as before, without changes.

This guide is about HUDs, but `menuDef`, `itemDef` and the cvar tests work the same in
menus. Menus use `ui_gametype` instead of `cg_gametype`, and can't use `widescreen`.

## 1. Loading a HUD

A HUD is a small text file that lists `.menu` files. The `cg_hudFiles` cvar says which
list to load, and `loadhud` applies it without reloading the map:

```
cg_hudFiles "ui/hud_mpp.txt"
loadhud
```

With `cg_hudFiles ""` you get the vanilla Quake III HUD, which doesn't use these files.
You also get it if the list can't be found.

## 2. A small example

Put both files in `missionpack2/ui/`. `ui/myhud.cfg` lists the HUD and the two scoreboards:

```
{
	loadMenu { "ui/myhud.menu" }
	loadMenu { "ui/score_mpp.menu" }
	loadMenu { "ui/teamscore_mpp.menu" }
}
```

`ui/myhud.menu` shows health and armor in the bottom left corner:

```
#include "ui/menudef.h"

assetGlobalDef {
	font "fonts/impact.ttf" 16
	smallFont "fonts/impact.ttf" 12
	bigFont "fonts/impact.ttf" 20
	fadeClamp 1.0
	fadeCycle 1
	fadeAmount 0.1
}

menuDef {
	name "myStatus"
	fullScreen MENU_FALSE
	visible MENU_TRUE
	rect 10 440 160 30
	widescreen WIDESCREEN_LEFT

	itemDef {
		name "background"
		style WINDOW_STYLE_FILLED
		rect 0 0 160 30
		backcolor 0 0 0 .5
		visible 1
		decoration
	}

	itemDef {
		name "health"
		ownerdraw CG_PLAYER_HEALTH
		rect 10 0 60 30
		textalign ITEM_ALIGN_LEFT
		textaligny 24
		textscale .5
		forecolor 1 1 1 1
		visible 1
		decoration
	}

	itemDef {
		name "armor"
		ownerdraw CG_PLAYER_ARMOR_VALUE
		rect 90 0 60 30
		textalign ITEM_ALIGN_LEFT
		textaligny 24
		textscale .5
		forecolor 1 1 0 1
		visible 1
		decoration
	}
}
```

Load it with `cg_hudFiles "ui/myhud.cfg"` and `loadhud`. Run `loadhud` again after
each change to see it.

Name the list `.cfg`, not `.txt`. Servers with `sv_pure 1`, the default, only let clients
use loose files ending in `.cfg` or `.menu`. Anything else, such as your own images, has
to be in a `.pk3` that the server has too.

## 3. Positions and widescreen

The screen is always 640 by 480 units. A `menuDef`'s `rect` is its place on the screen,
and each `itemDef`'s `rect` is relative to its `menuDef`.

On a wider screen, `widescreen` says where a `menuDef` goes:

| Value | Where |
| --- | --- |
| `WIDESCREEN_LEFT` | Left edge of the screen. |
| `WIDESCREEN_CENTER` | Middle. Also what you get without `widescreen`. |
| `WIDESCREEN_RIGHT` | Right edge of the screen. |

## 4. Showing things only sometimes

### By cvar

`cvarTest` names a cvar, and the line after it says what to do for which values:

| Keyword | What it does |
| --- | --- |
| `showCvar` | Shows the item only for these values. |
| `hideCvar` | Hides it for these values. |
| `enableCvar` | Grays the item out, except for these values. |
| `disableCvar` | Grays it out for these values. |

`cg_gametype` is the current gametype's number, as in the
[gametype list](SERVER.md#2-gametype-definitions). This shows an item only in Capture
the Flag and One Flag CTF:

```
cvarTest "cg_gametype"
showCvar { "5" ; "6" }
```

Ultimate Arena can also check [several cvars](#several-cvar-tests-in-one-item) at once.

### By game state

`ownerdrawflag` covers what a cvar can't, such as `CG_SHOW_HEALTHCRITICAL` or
`CG_SHOW_IF_PLAYER_HAS_FLAG`. If an item has several, one that fits is enough. An item can
have both flags and a cvar test. The full list is in [`menudef.h`](../src/ui/menudef.h),
next to the `ownerdraw` names. The ones marked `TODO` there don't work yet.

## 5. What Ultimate Arena adds

### Several cvar tests in one item

Team Arena and Quake Live only allow one `cvarTest` per item. Here an item can have up to
three, and all of them have to pass. They are matched up in order: the first `cvarTest`
goes with the first `showCvar`, `hideCvar`, `enableCvar` or `disableCvar`, the second with
the second, and so on.

This shows an item only in Capture the Flag and One Flag CTF, and only after
`set my_flagInfo 1`:

```
cvarTest "cg_gametype"
showCvar { "5" ; "6" }
cvarTest "my_flagInfo"
showCvar { "1" }
```

The keywords can be mixed. In Create Server, each team bot slot is hidden in gametypes
without teams, and grayed out unless Fill Mode is List:

```
cvarTest "ui_gametype"
hideCvar { "0" ; "1" ; "2" ; "14" }
cvarTest "bot_minplayers_enforce"
disableCvar { "1" ; "2" }
```

Items with one test work as they always have. In Team Arena, an item with several only
uses the last one, so keep that in mind if your files should work there too.

### Keyboard and gamepad hints

Menus work with the arrow keys and a gamepad as they are: a direction goes to the closest
item on that side. Use these where that isn't the one you want. All of them are optional.

In a `menuDef`:

| Keyword | Meaning |
| --- | --- |
| `navLayout` | `NAV_LAYOUT_ALL` (the default), `NAV_LAYOUT_VERTICAL` or `NAV_LAYOUT_HORIZONTAL`: which directions move. |
| `navFirst "item"` | Where to start when the menu opens, instead of the top left. |
| `onPrevPage { }`, `onNextPage { }` | Scripts for the shoulder buttons, see [Pages](#pages). |

In an `itemDef`:

| Keyword | Meaning |
| --- | --- |
| `navId "id"` | An id for the keywords here. Scripts don't see it, so it never clashes with a `name`. |
| `navUp`, `navDown`, `navLeft`, `navRight "item"` | Where that direction goes. `""` stops there. |
| `navNext "item"`, `navPrev "item"` | Where Tab and Shift+Tab go. `""` stops there. |
| `navSkip` | The arrow keys and Tab pass over the item. |

`"item"` is a `navId`, `name` or `group` in the same menu, tried in that order. If several
items match, the closest one that can be used is taken, so a group means the nearest item in
it. If the match is grayed out, the move goes on from there. If nothing visible matches, it is
as if the hint wasn't there.

A hint also works in a direction that `navLayout` doesn't have. Game Options uses that: its
rows only go up and down, and only the tabs on top go sideways:

```
menuDef {
  name "options_menu"
  navLayout NAV_LAYOUT_VERTICAL
  ...
  itemDef {
    name ctr_sounds
    navLeft "ctr_players"
    navRight "ctr_comms"
    ...
  }
}
```

At the edge of a menu, a direction goes on to the next visible menu on that side, to the
item that was last used there or else the closest one. That is how Setup gets from a page to
its list, and the in-game menu from a page to the bar on top. It works like pointing with the
mouse: the page stays open and still gets Esc, and Enter does what a click would do. Popups
never let go, and `""` on an item also keeps it from leaving.

To go to an item of another menu, write `"menuname/item"`, for example
`navLeft "setup_menu/controls"`. It only counts while that menu is visible.

Tab goes through the items in the order they are in the file, and Shift+Tab goes back. With
`navNext` the order can be different without moving anything in the file. From the item it
goes to, Tab carries on in file order, so a block of items takes one `navNext` to get in and
one on its last item to get out. Shift+Tab follows the same way back by itself: `navPrev` is
only for when it should go somewhere else. An item that is hidden or grayed out keeps its
place in the order, and Tab goes on from there.

Team Arena skips all of these keywords with a message in the console.

### Going into items

Enter, or A on a gamepad, goes *into* an item that has a value or a list. Until Esc or Enter
gets out again, the arrow keys belong to the item: left and right change a choice, a Yes/No
or a slider, and a list scrolls. Every change counts right away, and getting out keeps it. Tab
gets out too, and so do Up and Down, except in a list. Arrows blink around a choice in the
meantime. A list has a border in the menu's `focusColor`, which blinks while you are inside.
Clicks work as they always have.

`onAccept` and `onEscape` in an `itemDef` are scripts for Enter and for Esc while inside the
item, and run after getting out of it. Nothing else runs them, unlike `action`, which runs at every change. Text fields can have
them too. A list without `onAccept` runs its `doubleClick`, and an empty `onAccept { }`
prevents that. Esc has kept the value by the time `onEscape` runs.

This goes back to Create Server with the map that was picked:

```
itemDef {
  name maplist
  type ITEM_TYPE_LISTBOX
  feeder FEEDER_MAPS_NEW
  onAccept { play "sound/misc/menu3.wav" ; close maps ; open createserver }
  ...
}
```

Unlike the `nav` keywords, scripts like these break the item in Team Arena, because of the
`{ }`. If a file should work there too, put them in an `#ifdef` with something that only our `menudef.h` has:

```
#ifdef NAV_LAYOUT_ALL
  onAccept { play "sound/misc/menu3.wav" ; close maps ; open createserver }
#endif
```

### Pages

The shoulder buttons of a gamepad, or Page Up and Page Down, flip through pages. For that, the
buttons that open the pages get a `navPage` with what they open: the `name` or `group` of
items in the same menu, or the name of another menu. That is also how the menu knows which
page is open, because that one is visible. A tab of Game Options:

```
itemDef {
  name ctr_sounds
  navPage "sounds"
  action { hide grpOptions ; show sounds }
  ...
}
```

The pages go in the order of the file, without the ones that are hidden or grayed out. After
the last page of a menu it goes on with the other visible menus. The list in Setup has a
`navPage` for each of its menus, so after the last tab of Controls comes System.

A menu without tabs can have `onPrevPage` and `onNextPage` scripts instead. If it has both, the
scripts run at the first and last page. Inside a list, these buttons scroll by a page.

### In-game pages

Esc on a page of the in-game menu goes back to the bar, and closes the menu from there. That
is only for keys and gamepads. With the mouse, it closes everything right away.

## 6. Limits

| What | Limit |
| --- | --- |
| Size of the list | 4095 characters |
| `menuDef`s, scoreboards included | 64 |
| `itemDef`s in a `menuDef` | 192 (96 in Team Arena) |
| Cvar tests in an `itemDef` | 3 |

Mistakes in a `.menu` file are printed to the console with the file and line.

## 7. Quake Live HUDs

Quake Live's HUD files load without errors, but not everything in them shows up yet.
