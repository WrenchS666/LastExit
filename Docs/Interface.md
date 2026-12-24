# Interface: menus, lobby, HUD

Everything is Slate in C++ (`Source/LastExit/UI`), no UMG assets. English only.

One idea: a recording from a dead town. The picture comes through wet, dirty camera glass and breaks up when it switches to
another camera; panels are soiled sheet metal; lettering is stencilled and flakes. One thing still has power, the exit sign:
its worn green light, stuttering every few seconds, marks what moves you forward (lit menu entry, main button, extraction).
Amber is power (generators, warnings), red is danger or "this cannot be undone". Everything else stays the colour of old bone.
Type: Big Shoulders Stencil (signs and orders), Barlow Condensed (reading), Share Tech Mono (camera and figures).
Textures: `Tools/make_ui_textures.py` (made in code) -> `SourceArt/Generated/UI` -> `Tools/import_ui_textures.py` ->
`/Game/LastExit/UI/Textures`. They are white and tinted in code. Flaking is only for headings, never for text one has to read.

| File | |
|---|---|
| `LEUIStyle` | colours, fonts, textures, `FPainter` (slab, sheet, halo, worn text, static, icons, the sign) |
| `LEWidgets` | button, value row, text row, panel, loading screen |
| `LERoot` | pages: main menu, host, join, settings, lobby, pause, chat line, dialogs; focus; console command `le.UI` |
| `LEHudView` | in play: objective, squad, health, weapon, abilities, markers, messages, scores, result |
| `Core/LEMenuGameMode` | the menu's world and `ALEMenuCamera` |
| `Core/LESessionSubsystem` | host, find, join, leave, what went wrong |
| `Core/LEUserSettings` | callsign, sensitivity, camera motion, HUD size ... in `GameUserSettings.ini` |

## Rules
* One thing is lit at a time. The mouse moves the same highlight as arrow keys and gamepad; every screen works with all three.
* At most one step from the menu column to anything; Esc / B always goes one step back.
* A question before anything that ends the match for others.
* What went wrong is said in words, with what to do about it.

## Flow
The project starts on `L_Grayhollow` with `ALEMenuGameMode`: the town is the background, no match runs.
`ULEGameInstance::OverrideGameModeClass` decides by the URL:

| URL option | |
|---|---|
| none, `?Menu` | main menu |
| `?Match` | solo match, 4 s countdown |
| `?listen?Lobby?Squads=1-4?Mates=0/1?Zombies=0-2?Server=NAME` | lobby on a listen server |
| `-SkipMenu` on the command line; Play In Editor as listen server | match at once (the automated tests) |

**Lobby**: the match waits in `WaitingForPlayers` with nobody spawned (`PlayerCanRestart`). Squads, ready lamp, chat to
everyone. Only the host's machine starts, stops the countdown or removes players; the server checks that. When the countdown
ends everybody is spawned at once. Late guests spawn directly. After the result the map restarts into the lobby.

**Connection**: `OnlineSubsystemNull`: a list of matches on the local network, or a plain address over the internet (UDP 7777
forwarded, or a VPN). Internet matchmaking needs Steam or EOS (application id); the subsystem uses the generic session calls,
so that is a change of `DefaultEngine.ini` plus the plugin.

## Keys
Esc / P / Start: menu. Tab / View: scores. Enter: squad chat. In the editor Esc ends the session: use P.

## Console
`le.UI page main|host|join|settings [0-2]|pause|scores|chat|close`, `solo`, `host [squads]`, `find`, `join <address|index>`,
`ready`, `team <0-3>`, `start`, `kick`, `say ...`, `leave`, `state`, `shot <file.png>`,
`key <Down|Enter|...>`, `run <file>` (lines `<seconds> <command>`).
`le.HUD.Debug 1`: movement readout. `le.HUD.Show 0`: nothing on the picture.
Test: `Tools/run_menu_test.py`.

## Playing with friends elsewhere (Steam)

With the Steam client running, HOST MATCH opens a Steam lobby and the traffic goes through Steam's network (`SteamSocketsNetDriver`):
no open port, no VPN. Friends see it under JOIN MATCH, or type the STEAM CODE from the lobby. Without Steam, or with "ADDRESS ONLY",
everything is as before (`IpNetDriver`, port 7777). App id 480 is Valve's public test application; a release needs its own
(`steam_appid.txt`, `DefaultEngine.ini`). `-nosteam` on the command line turns it off. Two games with one Steam account cannot see each
other's lobby: test with two accounts.

## Revive (key 5)

0 HP = down: crawling, ignored by zombies. **5** (d-pad down on a gamepad while somebody is down) gets people up again:

- **You are down:** your AI teammate sprints to you, kneels and gets you up (4 s, 50 HP, 2.5 s without damage).
- **The AI teammate is down:** stand next to it, press 5 and stay within 2.3 m for 4 s.
- **Another player of the squad is down:** your AI teammate goes to the nearest one.

Leaving, being knocked over or a wall in between stops it. Server-side: `ALECharacter::StartReviveBy / UpdateRevive`, order
`ELECompanionOrder::Revive`. Test: `le.Test.Down me|mate|all`, then `le.Companion.Order 5`.

The host's lobby has **INVITE STEAM FRIEND** (Steam overlay, friend list) next to the Steam code.
