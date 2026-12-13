# 3DS Link

[![Release](https://img.shields.io/github/v/release/gionko/3DS-Link)](https://github.com/gionko/3DS-Link/releases/latest)
[![License: GPL-2.0-or-later](https://img.shields.io/badge/license-GPL--2.0--or--later-blue)](LICENSE)
[![policy check](https://github.com/gionko/3DS-Link/actions/workflows/policy-check.yml/badge.svg)](https://github.com/gionko/3DS-Link/actions/workflows/policy-check.yml)

**Connect, share, play together.** 3DS Link is an application for the Nintendo 3DS family that carries local wireless games over the internet, and moves software between consoles without a PC.

Current version: **1.1.5**. Download it from the [Releases](../../releases/latest) page.

A player on a PC with Azahar, a player on a tablet with Azahar and a player on a real Nintendo 3DS can all be in the same match of the same game, over the internet.

## Contents

* [Overview](#overview) · [The three modes](#the-three-modes)
* [Requirements](#requirements) · [Installation](#installation)
* [Playing local wireless games online](#playing-local-wireless-games-online) · [The chat and the in-game menu](#the-chat-and-the-in-game-menu) · [The Download Play page](#the-download-play-page) · [Playing with Azahar](#playing-with-azahar) · [Setting up Azahar for Download Play](#setting-up-azahar-for-download-play)
* [Tested games](#tested-games) · [Known limits](#known-limits)
* [How it works](#how-it-works) · [Repository layout](#repository-layout)
* [Building from source](#building-from-source) · [Tests](#tests)
* [Reports and testing](#reports-and-testing) · [Contributing](#contributing)
* [License, credits and notices](#license-credits-and-notices)

## Overview

Almost every Nintendo 3DS multiplayer game offers local wireless play, few offer online play. 3DS Link has two aims:

* to let local wireless games be played with anyone, anywhere, through an [Azahar](https://github.com/azahar-emu/azahar) multiplayer room, with real consoles and Azahar players (PC or Android) in the same match;
* to let consoles do among themselves what normally takes a PC or an SD card swap: send installed titles to other consoles, and install 3DS Link itself on a console that does not have it, with nothing but another 3DS.

3DS Link has nothing to do with Pretendo or Nintendo's online services: no official servers, no accounts, only the game's own local wireless carried over the internet.

It is made of three parts that ship as **one package** (`3DSLink.cia`, or `3DSLink.3dsx` for the Homebrew Launcher):

| Part | What it is |
|---|---|
| **AzaharLink plugin** (`AzaharLink.3gx`) | A [Luma3DS](https://github.com/LumaTeam/Luma3DS) Plugin Loader plugin, built on [CTRPluginFramework](https://github.com/PabloMK7/CTRPluginFramework-BlankTemplate). It sits inside the game, answers the game's wireless calls itself (`nwm::UDS`, `ndm:u`, ...) and sends the frames to the room through the console's Wi-Fi. Apart from short lists of games by title id (Download Play, the game's own network connection, a launch fix), it treats every game the same. |
| **3DS Link app** | A citro2d application to switch the plugin on per game, choose the room, check the installation and run the two deliveries. The plugin is **inside** the app, which writes it to the SD card by itself. |
| **Deliveries** | *Titles Delivery* and *3DS Link Delivery*, below. |

## The three modes

* **Azahar Emulator Room: local wireless over the internet.** The game believes it sees nearby consoles, while the other players may be on the other side of the world, on a real console or on Azahar. You choose, game by game, which titles go through the room; the others keep using the real wireless. Since 1.1.2 the app lists the public Azahar rooms with ping, players and games (*Public lobbies*), and the room has a **chat inside the games**.
* **Titles Delivery: move titles between your consoles.** Sends installed titles (games, updates, DLC, homebrew) to the consoles nearby, with no PC, no internet and no SD card swapping. One transmission serves up to seven receiving consoles at once: a 680 MB title takes about 7 minutes to one console and about 7 minutes to seven, against almost 50 minutes one after another, provided the receivers are alike (see [Known limits](#known-limits) for an Old 3DS). The sender writes no file: it builds the CIA while it transmits, and the receivers install while they download.
* **3DS Link Delivery: install 3DS Link on another console with Download Play.** A console that has 3DS Link offers it through the system's Download Play; the other console installs it, updates it or goes back to an older version. No internet, no SD card, no installer to find. The receiving console needs only Luma3DS.

## Requirements

* **A console with Luma3DS.** 3DS Link installs from Luma3DS 10 up; Titles Delivery and 3DS Link Delivery work there.
* **For the Azahar room, Luma3DS 13.3 or newer** with the **Plugin Loader enabled** (Rosalina menu: `L + Down + Select` → *Plugin Loader*; 3DS Link tells you, and enables it for you). Tested on 13.3.3, 13.4.0 and 13.5.0; 13.0 to 13.2 should work but are untested. Before 13.0 there is no Plugin Loader: 3DS Link shuts the rows of the room and says "Needs Luma3DS 13.0 or newer".
* **For the Azahar room, a Wi-Fi connection with internet and an Azahar room.** Anyone can open one from Azahar (*Multiplayer → Create Room*) or with Azahar's room server. If the room runs at home and the other players connect from outside, forward UDP port 24872 on the router.
* **To update from the app, internet and the right date on the console.** Without them 3DS Link works as usual and you update by hand.
* **A good, genuine SD card.** Titles Delivery installs while it downloads: a slow, worn-out or counterfeit card slows everything down or corrupts files. Test a new card first (H2testw on Windows, F3 on Linux).
* **`boot9.bin` from your own console, for sending and for Download Play children.** Titles Delivery needs it to send, 3DS Link Delivery to offer 3DS Link, the Download Play page to prepare a game's child from your own copy. Receiving needs nothing. Do not download it and do not share it: dump it once from your own console with GodMode9; the app has a step-by-step guide (*Settings → Installation check*, the `boot9.bin` row, `Y`).
* 3DS Link contains no game, no firmware image and no per-console key. It reads the `boot9.bin` of your own console to send titles, to read the names and icons of your titles and to prepare Download Play children (for a few games it also reads a key from your console's `boot.firm`, in RAM, read-only); it never uploads `boot9.bin` or that key. It is meant for titles you own and consoles you own.

## Installation

Download `3DSLink.cia` (or `3DSLink.3dsx`) from the [Releases](../../releases/latest) page, or build it yourself (see [Building from source](#building-from-source)).

1. Install `3DSLink.cia` with FBI or any CIA installer (or put `3DSLink.3dsx` in `/3ds/`). A console without 3DS Link can also get it from one that has it (*3DS Link Delivery*).
2. Open **3DS Link** from the HOME Menu. The first start reads the installed titles and checks the installation; it writes `AzaharLink.3gx` to `sdmc:/3ds/3DSLink/` by itself. Anything missing gets its own row, and in most cases `A` fixes it.
3. **Updates come from the app, from 1.0.14 on.** At every start it asks GitHub in the background and offers to download and install a new version, then restarts and brings the plugin up to date in your games. Wait for its message before closing it. *Settings → Check for updates* asks at any time; *Check at start* turns the question off. An older version is updated by hand, one last time. After the update from 1.1.4, the Download Play children it prepared show as *to update* in *Download Play → Enable games*: update them.

The SHA-256 hashes of the files of each version are in its release notes.

## Playing local wireless games online

1. Open 3DS Link. In *Azahar Emulator Room*, add the room (name, address, port, and password if it has one): the app tests it at once. Or open **Public lobbies**: the public Azahar rooms, each asked without joining it, with ping, players and what they play, a lock for a password and a mark for a full room; rooms with a free seat and the lowest ping come first. **Quick join** takes the room with a free seat where somebody plays one of your games, with the lowest ping. `A` uses a room (it asks the password and keeps it), `X` keeps it among your **favourite rooms** and takes it away again, `Y` searches, `L` and `R` filter by kind and region, `SELECT` asks again. The list comes from GitHub and is refreshed twice a day.
2. In *Enable Titles for Azahar Emulator Net*, switch on the games you want to play online. On the games left off, 3DS Link does nothing. Switch on only games with local wireless play.
3. Exit with `START` and start the game. A notification tells you how it went: `Joined room "..." (n players)` means you are in; `Room: Wrong password` and `Room: Could not connect to the room` say what to look at.
4. In the game, choose local wireless play as you would with people nearby: one player creates the match, the others join it. Azahar players join the same room (*Multiplayer* menu) and start the same game.

With the main switch *3DS Link* off, or for a game that is not switched on, the game uses the real local wireless.

### The chat and the in-game menu

* **The chat** (since 1.1.2; off by default: *Settings → In-game chat*). The messages of the room show over the game, in the corner you choose (*Settings → Chat position*, bottom left by default). Hold **`L + Left + Select`** to open a keyboard on the bottom screen (*Settings → Chat keys* changes the keys; Settings warns, and still saves, when they and Rosalina's combo would open both menus together): touch, the D-pad, `A`, `L` for one capital, `R` for symbols, `START` or **Send** sends. The keyboard stays open after Send; **Close** (or `SELECT`) shuts it and keeps what you were writing; HOME, the power button and the lid close it too. A message has up to 128 plain ASCII characters; the last five are kept. A line says when somebody comes into the room or leaves it. It is the room's own chat, the one in Azahar's room window.
* **The in-game menu** (off by default: *Settings → In-game menu*). Hold **`L + Right + Select`** in a game (`B` closes): the room you are in, another room (yours or a public lobby, with its ping), leave or join, the chat's switch and corner, the debug log. The game is paused while the menu is open.

### The Download Play page

Some games find their group through Download Play (see [Playing with Azahar](#playing-with-azahar)). For those that use the real Download Play, the app's **Download Play** page (only in the installed app: the `3DSLink.3dsx` from the Homebrew Launcher has no Download Play row) has two rows:

* **Enable games** lists your games that have Download Play. Enable one and 3DS Link prepares its *child* (the program that Download Play sends to a joining console) from **your own copy**: it needs `boot9.bin` and takes a few minutes, with HOME off. *Disable* removes it; `X` removes the child of a *to update* or *not read* row.
* **Join lobby** lists the Download Play lobbies of your room, hosted by a console or by Azahar. Join one with a game whose child is ready: when the host starts, the game starts on your console by itself.

Since 1.1.5 the child is a normal title: HOME lists it as **`[Child] <game>`**, with the game's icon, an orange CHILD band and 3DS Link's banner, and closing it leaves nothing in memory. **Start it from *Join lobby*, not from HOME**: from HOME it has no host, and after a few seconds the game pauses on "This is the Download Play child of `<game>`" with the steps to start it the right way (`A` or `B` closes it). The children prepared by 1.1.4 were hidden from HOME and stayed in memory after closing: they show as *to update*, and *Update* makes them again in the new form.

A console never receives a game through the room: it always uses the child made from its own copy.

## Playing with Azahar

* **Keep the emulation at 100%** (between 99 and 101%, the speed Azahar shows at the bottom of its window). If it runs slower or faster than the console, the match suffers. Graphics enhancements are fine as long as the speed stays at 100%.
* **It is still emulation**, with its own bugs, and the network side of the games is not completely emulated. In *Tekken 3D Prime Edition* a console can join a match created in Azahar, but Azahar cannot join one created by a console (it answers the game's request for the host's application data with zero bytes): let the Azahar player create the match. In *Heroes of Ruin* Azahar can neither create a local wireless match nor see one, not even with another Azahar; between two consoles it works well.
* **Games that use the real Download Play**, the same as Azahar's, so consoles and Azahar players find each other, whoever hosts: *Luigi's Mansion* (2018, since 1.1.3), *Mario Kart 7* (up to eight players), *Kirby: Planet Robobot* and *Mario Party: Island Tour* (a console can host it) (all three since 1.1.4). **A console with an older version does not see one with a newer version in these games: update every console.**
* ***Kirby: Triple Deluxe* and *Mario Tennis Open*** find their group through a lobby that 3DS Link makes between consoles inside the room, not through the real Download Play. With *Triple Deluxe* an Azahar player and a console did not find each other (seen once, whoever hosted); *Mario Tennis Open* was not tried with Azahar.
* **A console hosting a Download Play game, with Azahar joining from its Download Play app** (the system's app, not the game's): when the game's child is not in Azahar's NAND, Azahar asks the host for it. Up to 1.1.4 a console did not send it, so Azahar could not enter. Since 1.1.5 the console hosting one of the four games above sends the child through the room, to one Azahar player at a time while the others wait in the lobby, and it takes minutes (about 2 for *Luigi's Mansion* to about 8 for *Island Tour*, with the debug log on). The host's screen says when a send starts, ends, stops or cannot start. Azahar installs the child only with its system files, and needs a MAC address and a console ID that nobody else in the room has: see [Setting up Azahar for Download Play](#setting-up-azahar-for-download-play). With *Luigi's Mansion* and *Mario Kart 7* the Azahar player can also start the game itself and look for the match from inside it: then nothing is sent. *Island Tour* has only the host's side in the game, so its Azahar player always joins from the Download Play app.
* **Mario Party: Island Tour with Azahar:** the dice lags when Azahar is in a match of three or four, and the match can end in a lost room link. In a match of two (a console hosting, Azahar joining) it is much smoother, and so are matches between consoles. See [Known limits](#known-limits).

### Setting up Azahar for Download Play

Needed only to receive a console's child. The steps and the table below come from the project owner's tests with **Azahar 2127.1 (Flatpak from Flathub, on Linux)**, its setup run against a New 2DS XL; other versions of Azahar, and Windows, macOS and Android, were not tried for this. *Read in Azahar's code* means: read in the source of Azahar 2127.1, not tried.

1. **Give Azahar the system files of your own console.**
   * On your console run Azahar's *Artic Setup Tool* ([azahar-emu/ArticSetupTool](https://github.com/azahar-emu/ArticSetupTool)). In Azahar choose *File → Set Up System Files...*, type the tool's address, pick **Old 3DS setup** (the mode that was run; Azahar says it is needed for *New 3DS setup* to work, which was not tried) and press OK. If the tool says the country does not match the region of the console, choose a valid country in *Emulation → Configure... → System*.
   * Azahar copies `otp.bin`, `SecureInfo_A`, `LocalFriendCodeSeed_B`, `movable.sed`, the console ID and the MAC address, then starts *System Settings*, which runs a system update (about 4 minutes; if the first start stops at once with `Failed to load ROM (Error 10)`, start it again).
   * **`otp.bin` is the file that matters for 3DS Link**: Azahar needs it to write the child. Without the setup the whole child downloaded (7 to 8 minutes) and the install failed with `Could not install CIA. Error code d8a08004`; the host's game showed a network communication error. After the setup the same game installed and started.
   * The setup puts console-unique data into Azahar: do not share your *user* or *nand* folders, and do not go online with Azahar and your console at the same time. **Never press Unlink** (*Emulation → Configure... → System*, *Real Console Unique Data*): it deletes `otp.bin`, `SecureInfo_A` and `LocalFriendCodeSeed_B` (read in Azahar's code), and without `otp.bin` the child cannot be installed.
2. **Check that the system Download Play is installed.**
   * Azahar's setup expects it (it is in Azahar's table of system titles), but **in the test run the update failed on it** (`Signature by Root-CA00000003-XS0000000c is not valid`, then `Installed ticket 0000000000000000 of 0004001000022100 does not verify`), probably because of a ticket left by a Download Play CIA installed earlier; not proven. Whether the setup installs it by itself on a clean Azahar is not known.
   * Open the *System Titles* group of Azahar's game list: *Download Play* should be there. Its ids: `0004001000020100` Japan, `0004001000021100` USA, `0004001000022100` Europe and Australia, `0004001000026100` China, `0004001000027100` Korea, `0004001000028100` Taiwan.
   * If it is missing, install a Download Play CIA with *File → Install CIA...* or, with Azahar closed, `azahar -i file.cia` (Flatpak: `flatpak run org.azahar_emu.Azahar -i file.cia`); the command line is what was used in the tests. The CIA must not be encrypted. 3DS Link contains no such CIA and does not make one; the one used was made from the system Download Play of the project owner's own console. Running the setup again removes the Download Play first: check this step again.
3. **Make Azahar a different "console" from the others in the room.**
   * The setup puts into Azahar the **MAC address and the console ID of the console it ran against**. If that console is in the same room as Azahar, for example because it hosts, regenerate **both** in Azahar.
   * Stop the emulation first (*Emulation → Stop*). In *Emulation → Configure... → System*, *System Settings*: press **Regenerate** next to *Console ID:* and confirm; press **Regenerate** next to *MAC:* and confirm; then press **OK** (the new MAC is saved only with OK). Azahar warns that a new console ID "might have unexpected effects in applications"; none was seen. In the tests the MAC was changed by editing `sysdata/mac.txt` with Azahar closed, so the MAC button itself was not used.
   * Why: the room refuses a second player with the same MAC (*MAC address is already in use. Please choose another.*) and, between two Azahar players, with the same console ID (*Your Console ID conflicted with someone else's in the room.*); read in the room's code, **not seen in the tests**. *Regenerate* changes only 16 of the 64 bits of the console ID; that was enough for *Luigi's Mansion* (below).
   * An Azahar that never did the setup has a MAC and a console ID of its own and needs none of this, but it cannot install the child.
4. **Connect Azahar to the room.** *Multiplayer → Direct Connect to Room*: address, port (24872 unless the owner chose another) and password. Your name in the room is the **Username** in *Emulation → Configure... → System*: 4 to 20 letters, digits, spaces, `.`, `_` or `-`, different from every other player. The host console needs 3DS Link 1.1.5 with its game switched on in *Enable Titles for Azahar Emulator Net*. Order that worked: the host is in the room with its game's lobby open, then Download Play is opened in Azahar; if the host is not listed, search again.
5. **Join and wait.** Open **Download Play** from the *System Titles* group, choose the host's game and confirm: Azahar downloads the child, installs it and starts it, and the game goes on with Azahar as a guest.
   * The host's screen says `3DS Link: sending the game to <your name> (it takes minutes, the others wait)` and, at the end, that the game reached you (the host cannot know whether the install worked). Times with the debug log on: 1 min 52 s *Luigi's Mansion*, 4 min 15 s *Kirby: Planet Robobot*, 5 min 15 s *Mario Kart 7*, 5 to 8 minutes *Island Tour*; with the log off (the default) not tried.
   * The host sends to **one Azahar player at a time**; a console waiting in the lobby showed "Starting..." for about 7 minutes without saying that the host was busy. Not tried: two Azahar players at once, and a host that starts the game from a game card.
   * The child stays in Azahar's NAND, so next time nothing is downloaded: the folder is named after the last eight digits of the host's title id, under `nand/00000000000000000000000000000000/title/00040001/` (*File → Open Azahar Folder → NAND Folder*): `000f8200` *Island Tour*, `001d1a00` *Luigi's Mansion*, `00030700` *Mario Kart 7*, `00183600` *Kirby: Planet Robobot*; another copy has another folder. Azahar only checks that the folder exists, so a damaged child is not downloaded again: close Azahar and move the folder away.
   * **Do not close Azahar during a send**: when it was killed in the middle, the host's game showed a communication error and went back to its title screen. If a piece is lost the send stops, the host says so and the player must leave and search again (checked on a PC; no piece was lost on consoles).

**Games that need care** (always with the MAC already changed)

| Game | Child | What was seen | Care |
|---|---|---|---|
| *Luigi's Mansion* (2018) | 28 MB, 1 min 52 s | With the host being the console the setup ran against: **console ID copied**: the child started, joined the host's network and gave up after 5.2 s (twice); **regenerated**: a co-op match of 2 min 31 s | **Regenerate the console ID and the MAC if that console is the host** |
| *Mario Party: Island Tour* | 32 MB, 5 to 8 min | Console ID copied: four sessions reached the game; regenerated: it started too | None seen for the ID; the dice lag, see above |
| *Mario Kart 7* | 28 MB, 5 min 15 s | A race of three, only with the console ID regenerated | Regenerate first: a copied ID was never tried |
| *Kirby: Planet Robobot* | 32 MB, 4 min 15 s | A match of four, only with the console ID regenerated | Regenerate first: a copied ID was never tried |

For every game, the MAC address of each player in the room must be different, and so must the console ID between two Azahar players.

## Tested games

The first two tables were tested by the project owner on the owner's consoles, with consoles and Azahar instances of friends; the third lists what users reported or what was found not to work. **This is not a compatibility guarantee**: a game that is not in the tables has not been tried.

* **Score (1 to 10):** the owner's subjective rating of how well the game plays through the room. It is not a benchmark, and the steps of the scale are not defined.
* **3DS Link:** the version that was running; what changed since then for a game is in the [CHANGELOG](CHANGELOG.md).
* **Debug log:** the first table was tested with it **off** unless a row says it was on (a log changes how the games behave: see [Known limits](#known-limits)); the second one mostly with it on.

### Tested on 1.0.10 or later

| Game | Players tested | Score | 3DS Link |
|---|---|---|---|
| Final Fantasy Explorers | 3 players: 2 consoles and Azahar (Android) | **10/10** | 1.0.10 |
| Tetris (Hudson Soft, 2011) | 4 players: 2 consoles, Azahar (Android) and Azahar (PC) | **10/10** | 1.0.10 |
| Tetris (Hudson Soft, 2011), eight players | 5 consoles and 3 Azahar in one room of 16 seats; debug log on | works, no defect seen; no score yet | 1.1.4 |
| Super Street Fighter IV 3D Edition | 3 consoles in the room, 2 playing at a time; also 2 New 2DS XL, a match and HOME around it; and a match between a New 2DS XL and a New 3DS XL with the debug log on | **10/10** | 1.0.10, 1.1.0, 1.1.2 |
| Monster Hunter 3 Ultimate | 2 consoles | **10/10** | 1.0.10 |
| Monster Hunter XX (Japanese copy, English patch v5) | 2 consoles over the internet (New 3DS XL and New 2DS XL). On an Old 3DS a user reports a whole mission on 1.0.15, a bit of lag, with a Spanish patch ([issue 3](https://github.com/gionko/3DS-Link/issues/3)): a report, not a test of ours | **10/10** | 1.0.14 |
| Kirby: Planet Robobot | 2 consoles; with the real Download Play since 1.1.4: an Old 3DS XL hosting, Azahar and two New 2DS XL playing, a match of 4 min 34 s without lag (debug log on) | **9/10** | 1.0.10, 1.1.4 |
| Kirby: Triple Deluxe | 2 consoles; found a little slow | **9/10** | 1.0.10 |
| Tekken 3D Prime Edition | 2 consoles | **9/10** | 1.1.4 |
| Mario Kart 7 | 1 console + Azahar on PC, both as host and as guest; also a race of three with the child sent by the console | **10/10** | 1.1.4 |
| Mario Tennis Open (Europe copy) | 2 New 2DS XL, several modes and matches, no problems | **9/10** | 1.0.12 |
| SEGA 3D Classics Collection | 2 consoles, with *Altered Beast* | **10/10** | 1.0.12 |
| Luigi's Mansion 2 (Dark Moon), tower mode (ScareScraper) | 2 consoles over the internet (New 3DS XL and New 2DS XL); the game's download mode still says the wireless is off | **9/10** | 1.0.14 |
| New Super Mario Bros. 2 (Special Edition) | 2 consoles over the internet (New 3DS XL and New 2DS XL) | **7/10** | 1.0.14 |
| Metroid Prime: Federation Force | 2 consoles over the internet (New 3DS and New 2DS) | **10/10** | 1.0.14 |
| Terraria (Europe copy, update 1.0.5) | 2 consoles over the internet (New 3DS XL and New 2DS XL) | **10/10** | 1.0.15 |
| Super Smash Bros. for Nintendo 3DS (Europe copy) | 2 consoles over the internet (New 3DS XL and New 2DS XL) | **10/10** | 1.0.15 |
| Luigi's Mansion (2018, Europe copy), multiplayer | 2 consoles over the internet, and a console with Azahar (PC), each hosting once; debug log on; about 20 fps, see below | **8/10** | 1.1.3 |
| Fantasy Life (Europe copy), local multiplayer | 2 consoles over the internet, and a console hosting Azahar (PC); debug log on | **9/10** | 1.1.3 |
| LEGO Batman 2: DC Super Heroes | 2 New 3DS consoles through an Azahar room, debug log on | works; no score yet | 1.0.11 |
| Ridge Racer 3D (Europe copy) | 2 consoles, a race; debug log on | starts and plays; no score yet | 1.1.4 |
| Pac-Man & Galaga Dimensions (Europe copy) | 2 consoles, it starts; debug log on | starts; not played in a room | 1.1.4 |
| Mario Party: Island Tour | see [Known limits](#known-limits) | partly | 1.1.4, 1.1.5 |

**Luigi's Mansion (2018): about 20 fps in multiplayer, and that is the game.** On a console and on Azahar alike, drawing the second player costs it about 10 fps. It is how this port of the GameCube game is made, not the room, the latency or 3DS Link. It is the only game we know whose frame rate drops by design in multiplayer.

### Last tested on an older version

Not re-tested on 1.0.10 or later: the result is the one of that version, in the words used then; no score yet.

| Game | Players tested | Result then | 3DS Link |
|---|---|---|---|
| Heroes of Ruin | 2 consoles over the internet; console and Azahar | Perfect between consoles; does not work with Azahar | 1.0.3 |
| The Legend of Zelda: Tri Force Heroes | 3 consoles | Great | 1.0.3 |
| Dragon Ball Z: Extreme Butōden | 2 consoles | Great; with the debug log on it freezes for 5 to 10 s | 1.0.0 |
| Dead or Alive Dimensions | 2 players | Works, with some stutter | 1.0.0 |
| Mario Party: The Top 100 | 3 players: 2 consoles and Azahar | Works; not tested thoroughly | 1.0.3 |
| Mario Party: Star Rush | 3 consoles; 3 consoles and 1 Azahar | Consoles only: good, not excellent (about 28 frames per second, the bottleneck being the consoles themselves). With Azahar: not playable, matches fail to start with the game's communication error (more often when Azahar hosts the lobby: let a console create the match) | 1.0.3 |
| Monster Hunter 4 Ultimate | single player | The C-stick works (issue 1) | 1.0.4 |
| Kirby Battle Royale | 2 consoles; a console and Azahar | Works: the lobby and a whole match; when an Azahar player was closed abruptly the console waited about 30 s | 1.0.6 |

### Reported or known not to work

| Game | What happens | Notes |
|---|---|---|
| Mario Tennis Open (USA copy, Old 3DS) | After the online option the game says the Wi-Fi switch is off (issue 2) | Not confirmed fixed; the Europe copy plays between two New 2DS XL; it may be the game's internet mode, which 3DS Link does not carry |
| Balloon Fight (Virtual Console) | Closes at startup: the framework the plugin is built on aborts in Virtual Console games | Known limit |
| Mario Party: Island Tour | Partly: see [Known limits](#known-limits) | Since 1.1.5 the child is a "[Child]" title visible in HOME |
| The Legend of Zelda: Ocarina of Time 3D | Closed at launch on a test console with the plugin on (`0xE0A01839`); with the game left off it runs | The fix of 1.1.4 for *Ridge Racer 3D* and *Pac-Man & Galaga Dimensions* also covers it, **not tried** |

## Known limits

| Limit | What happens | Status |
|---|---|---|
| **Mario Party: Island Tour** | A console can host it with the real Download Play and consoles join (the child is made by the app); since 1.1.5 the console sends the child to an Azahar player. Between consoles, and in a match of two with Azahar, it plays well. **With Azahar in a match of three or four the dice lags** and the match can end in a lost room link | Partly working; not fixed |
| **Download Play games** | The plugin carries the game's own local wireless (`nwm::UDS`). These games use Download Play to find their group: *Kirby: Triple Deluxe* and *Mario Tennis Open* through a lobby that 3DS Link makes between consoles; *Kirby Battle Royale* because the plugin answers its wireless check; *Luigi's Mansion* (2018), *Mario Kart 7*, *Kirby: Planet Robobot* and *Island Tour* with the real Download Play. A game not named has no entry in the plugin's list and keeps the console's own Download Play: it answers that the wireless is off (seen with *Luigi's Mansion 2* in its download mode). Single-copy Download Play to a console, and Virtual Console games, do not work | Tried for the games named |
| **The lobby of the Kirby and Mario Tennis games** | At most four players; tried with two consoles; *Triple Deluxe* found a little slow | Partly tried |
| **Azahar players in a console's Download Play game** | They ask the host for the child; since 1.1.5 it is sent, to one at a time, in minutes. If the send cannot start (no memory for the 23 KB it needs, for example) the console says so and turns the player away. Not tried: two Azahar players at once | New in 1.1.5; setup in [Setting up Azahar for Download Play](#setting-up-azahar-for-download-play) |
| **A Download Play child started from HOME** | It has no host: after 12 empty searches (about 4 seconds, never less than 2.5) the game pauses on "This is the Download Play child". It can also show by mistake, if the host puts the game on the air more than about 4 seconds after the child starts searching (a console host waiting for a slow console): `A` or `B` closes it and the child joins | By design: start it from *Join lobby* |
| **A Download Play child made by 1.1.4** | It was hidden from HOME and a closed child held about 64 MB until 3DS Link started: another game or `ftpd` started first could fail to map its memory | Fixed in 1.1.5 for the children it makes: update the old ones in *Enable games*; until then open 3DS Link first, or restart the console |
| **Old 3DS and Old 2DS** | On these consoles Luma frees the plugin's memory when the game goes to HOME, and most problems come from that: HOME or the power button could close the game or stop the console, and coming back could end in `0xD8E007F7`. There was no such console in the test set up to 1.1.4; an Old 3DS XL (Luma3DS 13.5.0) is in it now (no Old 2DS, no small Old 3DS) | HOME fixed in 1.0.12 and the power button in 1.0.15, confirmed by users. The fixes of 1.1.0 to 1.1.5 ([CHANGELOG](CHANGELOG.md)) were tried only in sessions on the Old 3DS XL (guest and host, several HOME presses, HOME at the start of a game): no crash. `0xD8C3FBF3` seen once at the tenth HOME on 1.1.0: not fixed, not known if the plugin is involved. In some closes the plugin's log ends without its last lines, cause unknown. *Monster Hunter XX* plays by a user's report; *LEGO Batman 2* starts there, not tried in a match |
| **Titles Delivery with an Old 3DS** | An Old 3DS receives more slowly (an Old 3DS XL: 0.8 to 1.15 MiB/s with the debug log on, against about 2 MiB/s on a New 2DS XL), and a New console receiving at the same time finishes later, because the sender serves the Old 3DS first | Improved in 1.1.5: two causes on our side (the receiver wrote to the SD card the titles it was not installing yet, and its receive loop could fail to end) are fixed for an Old 3DS only. The speed is not fixed |
| **Sending titles from an Old 3DS** | Before 1.1.5 the app could not make the CIA of the titles it tried: it read `certs.db` as a plain run of bytes, and it is a database with two copies of each block | Fixed in 1.1.5; tried with one Old 3DS XL (a 150 MiB title to a New 2DS XL in about 140 s; three titles to two New 2DS XL at once). Not tried: more than two receivers, the Old 2DS and the small Old 3DS |
| **Enable games on an Old 3DS** | Games that an older build could not read stay *not read* in *Download Play → Enable games* | Not fixed: press `A` on their row |
| **Some 2011 titles** | *Pac-Man & Galaga Dimensions*, *Ridge Racer 3D* and *Ocarina of Time 3D* ended within five seconds with `0xE0A01839` (the result of the game's own `svcCreateThread`) on a New 3DS XL: the kernel refuses the game's audio thread on the second core when a thread of the plugin framework is already there | Since 1.1.4 the framework's thread goes to the first core for these titles: the first two start; *Ocarina of Time 3D* has the same entry, **not tried**. A game without local wireless can stay off. Analysis and a diagnostic build: [`AzaharLink/diag/README.md`](AzaharLink/diag/README.md) |
| **The debug log** | Writes a lot to the SD card. Up to 1.1.3 with it on the Kirby games, *Dragon Ball Z* and *Tekken* were not playable (the game did not load or froze, and the other consoles dropped out); since 1.1.4 it writes one slice at a time and steps aside while the game uses the card. Some games with short network timeouts can still lose the room with it on | *Tekken* and *Kirby: Planet Robobot* were played with it on in the tests of 1.1.5. Keep it off (the default) unless you make a report |
| **"Couldn't set memblock size"** (`0xD8A077F9`, New 3DS) | Seen with test builds of 1.1.2 on one New 3DS XL, after a game was closed from HOME: Luma had not learned that the game ended, and the next game got that message | Since 1.1.2 an exit guard (New 3DS family only) puts that state right; in 29 closes it never had to act. If the message shows up, send `AzaharLink.luma.log` and `AzaharLink.sleep.log` |
| **Games that use the console's internet themselves** | The console's network service keeps one context per game and the first to open it wins: *Fantasy Life* opens it before the plugin, which then had no network. The other way round, a game's own online mode (*Tekken*'s, for example) can fail when the plugin opened the service first | *Fantasy Life*: fixed in 1.1.3 with an entry in a short list; other games one by one, when reported |
| **One plugin per game** | A game switched on in 3DS Link cannot also have another Luma plugin (cheats, CTGP-7, ...): 3DS Link leaves that folder alone | By design |
| **Fast fighting games** | They tolerate little delay and can stutter on a slow connection | It is the connection, not the room |
| **The chat's keyboard** | The C-stick, ZL and ZR still reach the game while you type (the *Monster Hunter* games read them); plain ASCII only, anything else shows as `?` | By design for now |
| **The in-game menu** | Pauses the game: a game with a short network timeout can lose its match while it is open | By design |
| **Luma3DS 13.0 to 13.2** | Untested | |

## How it works

**The room.** A Luma plugin takes the place of the game's `nwm::UDS` service. Beacons, data frames and nodes become ENet packets to the Azahar room, in the same format Azahar uses (the logic is a port of Azahar's `nwm_uds` code). The app puts the plugin in the folder of every game you switch on.

**The hooks.** The plugin sees the game's calls to the system through one word written at each call site before the game starts: a jump to a small gate, in a page of the game's process that HOME does not take away, which makes the real call. When the plugin's memory is gone (on an Old 3DS at HOME), the gate makes the game's calls without it. The game's code is never touched again, so a thread asleep in a call always wakes up on the instructions it went in through.

**Titles Delivery.** The sender reads the installed contents from the SD card, removes the SD encryption and builds a real CIA piece by piece while it transmits (header, certificates, ticket, TMD, contents), which AM accepts like the ones from FBI and GodMode9. Each packet goes out as a UDS broadcast and every console that lacks it picks it up; a lost packet is repeated once for all the consoles that lost it. The data goes straight to the receiver's AM service, so no CIA is left to delete. The receiver takes frames only from the sender, and holds back the first piece of each title (about 12 KB) until the CIA's own ticket and TMD show that it is the title that was announced; if not, nothing of it is installed. This is a check, not an authentication: the protocol is not signed. `boot9.bin` is needed because the SD card key has two halves: one in `movable.sed`, which the app reads, the other in the ARM9 bootrom, which applications cannot read.

**3DS Link Delivery.** Download Play sends a small program, the *child*, which the other console installs and runs. The child of 3DS Link is an installer: it carries the 3DS Link CIA, the plugin and a manifest with the size and SHA-256 of every file, checks them, and installs 3DS Link through AM. Since the child contains the app, 3DS Link carries only a template of the child (about 250 KB) and a compositor that builds it on the console the first time the feature is opened.

**The child of a game** (*Download Play → Enable games*). The app makes the game's child from your own copy on the SD card (with `boot9.bin`) and installs it through AM, as an ordinary application title with one ID: HOME lists and closes it like any game. A child already installed in this form is updated by removing it first, because AM does not install a title over one that is there; a child made by 1.1.4 is known to AM under another ID, so *Update* installs the new one first and removes the old one after it.

**SD card only.** 3DS Link writes only to the SD card and only reads the NAND (the seed database, the certificates, `movable.sed`, and `boot.firm` when it is not on the SD card). Titles are installed by the console's AM service, as FBI does, so everything it installs can be managed or deleted with FBI and GodMode9. The exceptions: the Download Play child of 3DS Link Delivery, which by Download Play's design goes into its own NAND area, and what the system itself keeps in the NAND for a title of the SD card, as with FBI (the ticket AM writes, and the seed a receiving console adds after a title that needs one).

## Repository layout

```
AzaharLink/           the plugin and the app
  Sources, Includes   the plugin (UDS engine, room client, hooks) and the code shared with the app
  ConfigApp/          the 3DS Link app (source/, guide/, banner/, the Download Play host dlph/, the composer dlpc/, the vendored delivery module titleshare/)
  Tests/              unit tests, replays of real captures, policy check and mutants
  diag/               a diagnostic build of the plugin for games that close at launch
  README.md, NOTE_*.md, PROVE_HARDWARE.md, CHECKLIST_DA_VERIFICARE.md   the project notes and hardware test plans (Italian)
DlpLink/              Download Play: the installer child, the build chain of the CIA, checks, research notes
tools_ctr/            how to get makerom and ctrtool (binaries are not in the repository)
```

The documentation under `AzaharLink/` and `DlpLink/docs/` is mostly in Italian and is a working log of the project rather than a manual. Comments in the code sometimes cite notes and measurements kept under `analysis/`: those folders are the author's working notes and are **not** in this repository.

## Building from source

You need **Docker** (no devkitPro on the host) and a shell. Since 1.1.5 the project is built and tested on **Linux x86_64 with native Docker**: the scripts use `python3`, `build_all.sh` runs its containers as the calling user (for the test commands below add `--user "$(id -u):$(id -g)" -e HOME=/tmp`, or the files they write are root's), and where AddressSanitizer is used address randomization is off (`--security-opt seccomp=unconfined` and `setarch <arch> -R`: gcc 12's AddressSanitizer can loop forever on kernels with `vm.mmap_rnd_bits=32`). Up to 1.1.4 the scripts were tested with Git Bash on Windows + Docker Desktop and were not run again there. macOS is untested.

```bash
# 1. makerom and ctrtool (Linux binaries, compiled once, kept out of the repository: see tools_ctr/README.md)
bash tools_ctr/build_tools.sh

# 2. everything: plugin, installer, the Download Play child model, the app, the CIA, and the checks
bash DlpLink/tools/build_all.sh
#    products: AzaharLink/AzaharLink.3gx, AzaharLink/ConfigApp/3DSLink.3dsx, DlpLink/out/3dslink.cia
#    add --dist to copy 3DSLink.cia / 3DSLink.3dsx to AzaharLink/dist and refresh the numbers in the documents
```

`build_all.sh` uses two Docker images: `devkitpro/devkitarm` (app, installer, tools) and `pablomk7/libctrpf:0.8.0` (the plugin). The PC tests use a third, `azl-hle-build` (`docker build -t azl-hle-build -f AzaharLink/Tests/docker/hle-build.Dockerfile .`). `bannertool` is not in the repository: `DlpLink/tools/bannertool/build.sh` fetches it (a fixed commit of a fork of Steveice10's MIT-licensed tool) the first time, so that step needs `git` and network access.

**Nothing of Nintendo's is needed to build.** The Download Play child carries the access descriptor that `makerom` makes itself (`-desc dlpchild:1`, signed with its own key), with the programId turned into the wildcard `00040001FFFFFFFF` (`finalize_child.py --ad wild`, the default: `DLP_AD=wild`); a console without 3DS Link downloaded the child with Download Play and installed it. (Before 1.0.3 the child carried the descriptor that Nintendo signed; `DLP_AD=file` still takes such a 1024-byte file from `DlpLink/data/dlpchild_ad.bin`, which git ignores.) The two other values the app needs are the ones Azahar ships as `generatorConstant` and `dlpChecksumModIv` (`src/core/hw/default_keys.h`), kept here as a small text obfuscated with AES and a key of zeros (`AzaharLink/ConfigApp/titleshare_host/builtin_keys_blob.h`, read by `builtin_keys.c`). The obfuscation is no protection and is not meant as one.

## Tests

On a PC, in Docker, from the repository root:

* `MSYS_NO_PATHCONV=1 docker run --rm -v "$(pwd -W 2>/dev/null || pwd):/src" -w /src/AzaharLink azl-hle-build bash Tests/run.sh`: unit tests of the engine, the settings and the app logic, and replays of real captured frames. On Linux: `docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp --security-opt seccomp=unconfined -v "$(pwd):/src" -w /src/AzaharLink azl-hle-build setarch "$(uname -m)" -R bash Tests/run.sh`;
* `bash AzaharLink/Tests/policy_check.sh`: a plain-text check that the settings and rules that decide what the plugin does have not been changed by accident (on a tree that was never built it skips the checks of the build products and says so);
* `bash DlpLink/tests/run_checks.sh`: checks of the CIAs; they need a build, python3 and openssl, which the `devkitpro/devkitarm` container has: `docker run --rm -v "$(pwd -W 2>/dev/null || pwd):/src" -w /src devkitpro/devkitarm bash DlpLink/tests/run_checks.sh` (on Linux add `--security-opt seccomp=unconfined` and run `setarch x86_64 -R bash DlpLink/tests/run_checks.sh`). Since 1.1.5 ctrtool's verdict on the CIAs makes these checks fail;
* `cd AzaharLink && bash Tests/update_http_test.sh`: the requests of the update, with the same libcurl as the console, against a server of its own and against GitHub (`--no-github` leaves GitHub out);
* `python3 AzaharLink/Tests/policy_mutants.py` (`python` on Windows): changes the sources one rule at a time and demands that the policy check notices (about 6,700 cases, slow).

Names of other players and addresses of consoles and rooms in the notes and test data were replaced by labels (`Friend-A`, `Console-A`, documentation IP ranges). The Download Play tests use a **placeholder console MAC** (`02:00:00:00:00:01`, marked `PLACEHOLDER MAC` in `DlpLink/host/tests/dlph_test.c`, `DlpLink/host/tests/3ds.h` and `DlpLink/tests/dlpc_glue_dlph.c`): to compare the library with a capture of a real console, set that console's real MAC there (a Download Play host's checksum seed depends on it).

## Reports and testing

If a game does not work, open an [issue](https://github.com/gionko/3DS-Link/issues) with:

* your console model and Luma3DS version (*Settings → Installation check* shows it);
* the game, who you were playing with (console or Azahar, on PC or Android) and what happened;
* a photo of the error, if there is one, and the Luma dump if the game closed with an error (`sd:/luma/dumps/arm11/`);
* the logs in `sd:/3ds/3DSLink`: `AzaharLink.log` and, with *Settings → Debug log* on, `AzaharLink.debug.log` and `AzaharLink.sleep.log`; `AzaharLink.luma.log` when there is one; `3DSLink-heap.log` and `3DSLink-census.log` if 3DS Link itself fails to start or warns that a game is still in memory; for Titles Delivery `3DSLink-TitleDelivery.log`; for the Download Play children `3DSLink-dlp-guests.log`; for *Join lobby* `3DSLink-dlp-join.log`. They contain the MAC address of the console, the names of the players in the room and, with the debug log on, the console's friend code seed: read them before posting.

**Testers are welcome on every model**, especially the small Old 3DS and the original 2DS, which the project cannot test on. The logs of matches that go well are as useful as the ones of matches that fail. With the debug log on, expect everything to be slow (loading screens that take seconds can take minutes): the log records every network call the game makes, and it is the only way to see what happens on a console the developer does not have. Turn it off when you are done.

## Contributing

Issues and pull requests are welcome: see [`CONTRIBUTING.md`](CONTRIBUTING.md). The changes of each release are in [`CHANGELOG.md`](CHANGELOG.md).

## License, credits and notices

3DS Link is free software, **GPL-2.0-or-later** (the UDS logic of the plugin is a port of code from Azahar, itself from Citra: "GPLv2 or any later version"); see [`LICENSE`](LICENSE). ENet (`AzaharLink/third_party/enet`) keeps its MIT license. The app also links libcurl, Mbed TLS and zlib (devkitPro's portlibs) and carries Mozilla's list of root certificates (`AzaharLink/ConfigApp/certs/cacert.pem`, MPL-2.0). The full list of what 3DS Link uses or copied, with authors, licenses and links, is [`AzaharLink/CREDITS.md`](AzaharLink/CREDITS.md) (also the *Credits and thanks* page of the app): Azahar and Citra, FBI, 3dbrew, devkitPro, libctru, citro2d/citro3d, Luma3DS, CTRPluginFramework, ENet, GodMode9, makerom/ctrtool, bannertool, Pillow and the Spleen font of the in-game chat (BSD-2). Thanks to everyone who tested the consoles and the emulator.

**Where the public values come from.** A few constants in the code are public, not secret. The key generator constant and the Download Play checksum IV are the defaults Azahar ships (see [Building from source](#building-from-source)). The Download Play passphrase (`dlph.c`) is the one in Azahar's own source (`src/core/hle/service/dlp/dlp_base.h`). The SHA-256 digests that recognise a `boot9.bin` (`AzaharLink/ConfigApp/source/paths.cpp`) identify the file, they are not its content. The ticket skeleton (`titleshare/common/ticket_template.h`) follows the public ticket layout (3dbrew, *Ticket*), with a fake signature, no title key and no console ID. The network bytes in `AzaharLink/Tests/*.inc` are frames captured from play sessions, kept as test vectors.

**Third-party code.** The linker script, `types.h`, `Unicode.h` and the plugin info file come from the CTRPluginFramework BlankTemplate by Nanquitas and PabloMK7; its repository carries no license file, so they are used and credited as its authors describe (see `CREDITS.md`) and will be replaced if its authors ask. The files ported from Azahar and Citra are under their GPL-2.0-or-later; ENet has its own license next to its source in `AzaharLink/third_party/enet/LICENSE`.

3DS Link is an independent project, not affiliated with or endorsed by Nintendo. "Nintendo 3DS" is a trademark of Nintendo.

Created by **Gionko**.
