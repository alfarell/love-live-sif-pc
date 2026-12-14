# Playing the SIF port

`sif.exe` (built as in [BUILD.md](BUILD.md)) plays "Love Live! School Idol Festival ~after school ACTIVITY~ Wai-Wai!Home Meeting!!" from **your own dump of the PS4 game** (CUSA24620). The port contains no game data. It reads the game's own files from your dump, and it never writes to that folder.

## What you need

- **Your own dump of the game:** a folder named `CUSA24620` with `sce_sys`, `common`, `sound`, `live` and the other game folders inside, made from your own copy. The port does not read `.pkg` files for the base game and does not help obtain or unpack games.
- **Optional, your own add-ons (DLC):** extracted add-on folders or add-on `.pkg` files.
  - By default the port looks in folders named `Extracted` and `DLC` next to `CUSA24620`.
  - Elsewhere: set `dlc_folder` in `settings.ini` (see below).
  - Songs whose music ships as add-ons are found in the dump's `sound/dlc/`.

## First start

Start `sif.exe`, for example by double-clicking it.

1. **The first time,** the port says that no game folder is set. Choose **Choose folder...** and pick your `CUSA24620` folder. Picking the folder that contains it also works. A wrong folder is refused with the reason; choose again or **Quit**.
2. **The folder is remembered** in `settings.ini`, and the game starts with its logos, the autosave notice and the title screen.
3. **A new save** (no `save.txt` yet): after the title, "Save data creation", then:
   - type your player name on the keyboard (up to 10 characters; empty gives "New Player"), Enter, then OK in "Confirm Name" (Back to retype);
   - **Choose a Member**: µ's first, Page Down / Page Up (R1 / L1) for the other group, Enter for her profile, Enter again to start with her. Her group becomes your mode.

The online notice comes after the title on every start; any key goes on.

Next to `sif.exe`, a `data` folder is created:

| File | Content |
|---|---|
| `settings.ini` | Settings (below) |
| `save.txt` | Your progress, a plain-text save of the port's own |
| `sif.log` | What happened; useful when something goes wrong |
| `sif-crash-*.dmp` | Only after a crash |

To keep several setups apart, start with `--data <folder>`.

## Controls

| | Keyboard | Controller (any SDL3 gamepad, e.g. DualShock 4) |
|---|---|---|
| Move in menus | Arrow keys | D-pad |
| Confirm | Enter | Cross or Start |
| Back | Esc | Circle |
| The 9 lanes of an arcade song (AC), left to right | `A S D F Space J K L ;` | L2, L1, Left, Down, Right or Square (centre), Cross, Circle, R1, R2 |
| The 6 lanes of a home song, left to right | `S D F J K L` | L1, Left, Down, Cross, Circle, R1 |
| Leave a song | Esc | Start |
| Next page / tab (Task List, Profile) | PageUp / PageDown | L1 / R1 |
| Type a name (player name, set list) | Letters, Backspace, Enter | (keyboard only) |
| Top menu and Create/Change Costumes: Toggle Mode (µ's / Aqours) / Switch Members | Home / End | L2 / R2 |
| Create/Change Costumes: special colour | PageUp | L1 |
| Another line from the navigator (top menu) | T | Triangle |
| Favourite (Photo Gallery, End the Live Show); photo position (profile card editor) | Q | Square |
| View Live Show: camera mode / take photo / camera info | Page Down / P / Q | R1 / Circle / Square |
| View Live Show: move the camera / distance / height / switch members | Arrows / Page Up / Home / comma, period | Left stick / L1 / L2 / D-pad Left, Right |
| Live Show Medley: previous / next song / info | Page Up / Page Down / Q | L1 / R1 / Square |
| Live Show Medley Set Lists: start / edit / rename | Enter / Space / Q | Start (the game: touchpad) / Cross / Square |
| Set list editing: clear / insert / delete / change stage | Page Down / End / Home / Q | R1 / R2 / L2 / Square |

Options → Control Settings changes the controller's lane buttons, separately for BEGINNER/STANDARD, HYPER/ADVENTURE and the arcade charts (Modify on each row). Its Vibration row (Up from the first row; Left/Right or Enter) turns the pad's vibration on or off: in a live the pad vibrates on a Bad and, a little longer, on a Miss.

## Playing

- **Top menu:** Left/Right turn the wheel, Up/Down pick an entry. Your member stands in her room, blinks, and talks to you with her mouth moving (T: another line).
- **Your member:** R2 (End) opens "Choose a Member.": pick a member (L1/R1 for the other group), read her profile and confirm. L2 (Home) switches between µ's and Aqours (Saint Snow is with Aqours); each keeps its own member. Your member plays the lives, and her skill cards, photos and costumes are the ones used.
- **The song list follows the mode:** µ's mode lists the µ's songs, Aqours mode the Aqours and Saint Snow songs.
- **A song your member does not sing** (a solo, a sub-unit or the other group's song) asks "You cannot play (song) with this member. Would you like to change members temporarily?". OK opens the member box with only the song's singers; the one you pick plays until you go back to the top menu.
- **Playing a song:** Play → **Play Live Show** has the home charts (BEGINNER, STANDARD, HYPER, ADVENTURE, on 6 lanes); **Play Live Show (AC)** has the arcade charts (EASY to CHALLENGE, on 9 lanes). Pick a song, a difficulty, a stage and a costume (Left/Right, then Enter at each step). The costume step shows the played member's member card for each costume. Then **Prepare for the Live Show**: your member stands in the middle (now and then she speaks, and she says a line at LIVE START); Left/Right move along Game Settings, Profile Card Selection, Skill Card Selection and LIVE START (round in a ring). Profile Card Selection is greyed, as offline in the game (it needs a profile card received online), and so is Skill Card Selection while your member has no skill card; Enter on a greyed button plays the error sound; Game Settings opens its pop-up over Prepare (the four Game Settings rows of Options; Enter or Esc closes it); the Material Information panel shows the song's obtainable materials, the costume's effect, and a "Key material probability up!" badge when the costume suits the song (bigger with the costume's type matching the song's, its HR cards and key material skill cards). Enter (or LIVE START) starts the live, after a short screen with your member card, your skill cards and the two NPC profile cards that support the live; there your member says a start line (and her Shoutout call, if that card is set). ADVENTURE opens once you get A or better on that song's HYPER, and on a new save CHALLENGE (AC) once you get A or better on its EXTREME (AC); a locked chart is greyed with its padlock. On the song list, □ (Q) opens **Filter / Sort**: Default or Alphabetical Order, Obtained Songs First, and filters by Songs for Nine, Solo Songs, subunit or member (any one that matches keeps a song); the bar under the cover shows the choice, and it is kept in the save. **Stages:** on a new save, µ's stages 4-19 and Aqours 101 and 105-112 start locked (padlock; OK is refused, also on the medley's Change Stage); each live opens the next locked stage of the played stage's group. Saves made before this version keep every stage open. The first time you enter Play Live Show (AC) a tutorial picture shows (OK closes it). A Good kept by Combo Support or Judge Support+ keeps FULL COMBO. At the end ALL PERFECT or FULL COMBO shows if you earned it, then LIVE CLEAR. The result screen shows your score, with your member in 3D in the live's costume; a key turns to **Items Obtained**, which fills in turn as on the PS4: your member's line, each skill card with its sound, the materials (a Drop Support booster gets its own row, even when you already hold 9), a badge for each Friendship level gained, her second line, then the Friendship gauge with a sound per level (keys wait until it is done; then Left/Right pick a card). The next key shows any unlock pop-up: "This stage has been unlocked!" with the new stage, then the ADVENTURE or CHALLENGE chart's. Another key opens **"What will you do next?"**: Close the Window (a key opens it again), Play Live Show Again (the same song at once, without Prepare, so without a booster, as in the game), Return to Song Selection, Return to Main Menu.
- **Lives** show the stage with its screens playing the song's video, and the members dancing to the song's own camera; their faces change through the song (brows, eyes, mouth) as in the game's own face timeline: a new face comes in at once (or fades in where the timeline says) and fades out at its end, and the blinks, winks and closed eyes are the timeline's own (in the few songs whose timeline allows it, the game's blink timer adds blinks between them). Their eyes look where the timeline says (the camera, another member, a direction around their line of sight), as far as the timeline's strength allows, and rest between those moments. Every member's face moves in every costume. While they sing, each member's mouth follows her own part syllable by syllable, in every song, easing between mouths as the game's mixer does (a repeated vowel closes briefly between the two). The notes come to the same rings as in the game (until M21 they came to the mirrored side).
- **Score:** each note's points as in the game, and a hold's extra points while it is held; the notes of the finale section count three times. The combo count under the members pops on each new count, as in the game. Each Rhythm Icon you hit lights the next letter of LOVELIVE! at the top with a pop, and the nine letters pop in a wave as the ninth one lights. When the finale section starts with all nine lit, your member calls out her finale line.
- **Finale Focus:** it needs your member's **HR member card** for the live's costume (the special colour is a separate thing). A costume's HR cards come from its Task List mission "wear it in 20 Live Shows" (claim the reward), or with a costume from your own add-on. With it, the live's intro shows the HR card, and with all nine icons, as the song ends (at its last notes) a sound plays and the camera turns to her with the song's own Finale Focus shot, while she looks into it. In View Live Show, L1 (Page Up) switches "Launch Finale Focus" on or off for that run. The developer switch `--finale-focus` turns it on without the HR card. After the song a combo bonus is added: 20 % of the song's top score with a full combo, less with a shorter best combo. The result's score and rank include it.
- **Loading and saving:** going to the song select, the medley's Set Lists or Create/Change Costumes shows a "TIPS" screen with a tip and your member's chibi ("○ Skip": Enter or Esc skips its short wait, then "Loading"); after each save a feather shows at the top right for a second.
- **Saves:** best scores, ranks and play counts are kept in `save.txt`. The song select shows each chart's best rank; the result screen marks new bests.
- **Skill cards:**
  - every finished live drops a skill card (a second one at rank S with Getting Skills Charge); a copy you already own raises its level, up to its maximum;
  - tasks give skill cards too;
  - Prepare for the Live Show → Skill Card Selection sets up to three of the played member's cards (Space sets a card, Page Down removes one);
  - Collection → Skill Card shows every member's cards (L1/R1 change the member, Tab the group);
  - in a live, a set card fires on its phase's skill note (the first Rhythm Icon of the phase): its name shows beside the microphone at the top for the skill's time and your member calls out. Judge Support and Judge Plus help the timing, Combo Support keeps the combo on a Good, Long Notes Support finishes holds, Finale Support collects missed icons, Member Focus turns the camera to your member with her own close-up camera (it swings in, then holds on her), Special Effect Shower makes the timed skill it is paired with shower petals, sparkles or the like around her while it lasts, Special Effect Frame frames the screen with hearts, sparkles or the like while it lasts, Shoutout has her call out one of her lines on the screen before the song (it has no skill note); a timed skill's note shows its icon (microphone, face or dress); material and drop skills act after the live.
- **Costumes:**
  - every finished live gives materials (more at higher ranks; a costume made for the song's materials helps);
  - Costumes → Costume Materials lists them;
  - Create/Change Costumes makes costumes and puts them on your member (R2 / L2 change her): she stands on the left trying on the focused costume, facing you with her hands together, L1 (PageUp) shows a costume's special colour where it has one, and Enter asks "Change Costume?" (Back / OK; OK keeps the costume and colour). "Trying It On" shows only on a costume she has not obtained (costumes from your own add-ons count as obtained). The grid shows her own card for each costume (the HR card once you own it), and the right side her HR card large with the R card beside it, or the R card alone; below, the costume's description;
  - costume ribbons, coat tails, skirts, collars, sleeves, animal ears and her own hair swing and hang with her movement, at the game's pace (60 steps a second on any screen). They spring back to their modelled shape, stay off her body (head, shoulders, arms, chest, back, waist, legs) and the floor and keep their layers: a skirt under its coat, ribbons over coat tails. Pieces the game holds still stay still (Umi's back hair under the Maid in Wonderland hood).
- **Missions:** Event → Task List shows the missions of your current member and mode: her group's, her own, her group's songs and the costumes she wears. A series of steps ("play 10 / 30 / 50 times") shows one step at a time. Each plate shows its progress and the reward's picture, "Receive rewards" when it is complete, and NEW until the cursor has rested on it (a tab shows NEW while it has unseen missions); L1 / R1 (Page Up / Page Down) switch the tab and Left / Right move five rows. Enter claims a completed one: the "Achievement Reward" pop-up shows the reward's picture and name, and when you close it with OK your member answers. The list opens on "Display by: Progress": completed missions first, then those in progress by how far along they are, then the claimed ones (a mission you claim moves down among them). □ (Q) switches to "Display by: Basic" (the table's order) and back. Your member stands on the left, on her own background; L2 (Home) switches to the other group's member and R2 (End) opens the member box, and the list follows her. The group missions count each group on its own (lives with a µ's member count for µ's). Lives, View Live Show, photos, the Member camera, the menu's talk and costumes, profile cards and the materials you collect all count; L2 on the top menu switches the list to the other group.
- **Friendship:** every played live gives your member Friendship Points (more on harder charts and higher ranks; the Friendship skill cards add to it). Items Obtained shows them with her level and the bar to the next one; her profile card's heart shows her level.
- **Wai-Wai! Boosters:** the header shows how many you hold (9 at most). The day's first visit to the top menu gives a login bonus, shown in the "Login bonus" pop-up (Enter closes it): a booster or 10 key materials, in a 12-day cycle. In Prepare for the Live Show, □ (Q) uses one: the live then gives 10 more material units. Drop Support skill cards and some Task List rewards give boosters too.
- **Birthday events:** from 7 days before a member's birthday to the end of her birthday (by your computer's date), Event → Ongoing Events shows her event as "Now Open!" and the top menu shows its banner. Lives played with her add birthday points, shown on the result screen in her event plate (with its sound); at 1000 her page offers "Receive rewards": her two birthday skill cards and key materials. Each plate shows the member's event dates.
- **View Live Show and photos:** Play → **View Live Show** plays a song without notes. R1 (Page Down) switches the camera: MV (the song's camera), Member (one member close up; D-pad Left/Right or comma/period switch members) and View (the whole stage). In Member and View the arrows (left stick) move the camera, L1 (Page Up) moves it away (with Up: nearer), L2 (Home) raises it. ○ (P) takes a photo, up to 5 per live; □ (Q) hides the camera info. After the song, **End the Live Show** shows the photos: □ marks favourites; Enter opens "What will you do next?", and the photos are saved (up to 30; the oldest that is not a favourite makes room). The photos are `photos/NN.png` in the data folder.
- **Live Show Medley:** Play → **Live Show Medley** opens the Set Lists: L1/R1 switch between Your lists and the ten Recommended! ones, L2 between µ's and Aqours. Enter starts the chosen list after a confirmation. The songs play one after another on the list's stage, each with its own members in the list's costume; L1/R1 skip to the previous or next song, □ hides the info, and a 5-second title with the song's credits comes between songs over one of the stage's own camera views. The end screen shows your member of the list's group. At the end, OPTIONS (Enter) offers to watch the list again, go back to the Set Lists or the top menu. On Your tab, Cross edits a list: Up/Down pick a line, Cross opens its slot (Up/Down pick Songs, Costumes or OK, and a filled slot opens on OK; the card strip below shows the choices, Left/Right move one card, L1/R1 a page; □ on Songs opens Filter / Sort, L2 on Costumes steps a costume's special colours where it has them; Enter on OK keeps the slot), R1 clears, R2 inserts and L2 deletes a line, □ changes the stage, Enter finishes and saves; □ outside editing renames the list with the keyboard. Medleys played to their end count for their missions.
- **Collection:**
  - **Photo Gallery** shows the photos, newest first: □ (Q) marks a favourite (25 at most), Delete removes one that is not a favourite, Space shows it full screen.
  - **Member Card** shows each member's member cards: the costumes you own face up (L1/R1 change the member, Tab the group).
  - **Profile Card** opens a menu: the current card on the left; **Change Accolade or Name Plate** chooses the accolade, name plate and badge shown in the top menu (Page Down past the Badge tab opens **Player's Name**: type a new name, Enter, OK); **Create a New Profile Card** (once you have a photo) opens the editor.
- **Profile card editor:** Left/Right pick a tab (Card Frame, Photo, Accolade, Name Plate, Badge, Skill Card, Finish Editing), Down enters its list, Enter chooses. Each frame comes portrait and landscape. On the Photo tab □ (Q) adjusts the photo's position. Skill Card sets up to three of the member's cards (Enter again removes one). The Completed Image shows the card; **Finish Editing** saves it (one card in all; its photo is kept as `profile_card.png`).
- **Options:** Sound (volume) and Game Settings (Rhythm Icon Speed: Slow to Fast, as in the game; harder charts move faster at the same level; timing offset; Live Show Background Brightness: Dark to Bright, which darkens the stage and members behind the notes; Rhythm Icon Button Display: on or off, the button marks on the notes and rings; Change Language: Japanese, English, Simplified or Traditional Chinese, which asks to save and starts again at the title in that language). Leaving Game Settings asks "Save settings and return to Main Menu?". Prepare's Game Settings pop-up has the first four rows.

**Timing feels late or early?** Start once with `sif.exe --calibrate` and press Space on each of the 24 clicks. The measured offset is saved and used from then on.

## Settings (`data/settings.ini`)

| Section | Keys |
|---|---|
| `[display]` | `width`, `height`, `fullscreen`, `vsync` |
| `[audio]` | `volume`, `buffer_frames` (`output_device` is not used yet) |
| `[game]` | `folder` (your `CUSA24620` dump), `dlc_folder` (your add-ons; empty = `Extracted` and `DLC` next to the dump), `language` (`en`, `cn`, `tw` or `jp`; Options → Change Language sets it; `--lang` wins) |
| `[play]` | `note_speed` (Rhythm Icon Speed 0-4: Slow, A Bit Slow, Normal, A Bit Fast, Fast; an old `approach_ms` is converted once), `brightness` (0-3: Dark, Medium Dark, Medium Bright, Bright), `button_marks` (1/0), `vibration` (1/0) |
| `[timing]` | `audio_offset_ms` (from calibration), `input_offset_ms` |
| `[controls]` | `pad_lanes` (the controller's 9 arcade lane buttons), `pad_lanes_home_easy` and `pad_lanes_home_hard` (the 6 home lane buttons for BEGINNER/STANDARD and HYPER/ADVENTURE); empty = the game's defaults |

## What the port does not have (yet)

- **Online features:** rankings, the add-on store and its trial movies, network events. There will be no purchasing.
- **Not built yet:**
  - received profile cards (online), the enlarged member card;
  - in the skill effects: spin and homing forces, the model-shaped spawns and the effect curves' key types (no skill effect is known to need them);
  - online events and rankings; the Friendship emblems on other players' cards;
  - in lives, the mouth's exact size and whether part 1 is the whole group (blinks come at a fixed pace);
  - the PS4 keyboard's own window for names (a plain text field); the blur behind pop-ups;
  - in costumes, the hip, tie and ground collision shapes and the legs' exact shape (the legs push as simple capsules), and the extra outward fling of hair while she turns;
  - on Create/Change Costumes, the cut-out pictures of costumes not obtained and the tick on the worn one; the Tips chibi of event outfits.
- **Task List:** the reward pop-up shows no picture for accolades and name plates and no name for frames and name plates (accolade names are in Japanese), and no "cannot hold more" line over the cap (the game's message file has no such text). The online and matching missions do not count yet. Finale Focus launches count from this version on. Missions that count from history (photos taken, phrases heard, costumes shown) start counting with this version; older lives are counted once from the save's records.
- **Menu sounds:** each screen plays the game's own key sounds, and a key that screen does not use is silent; the result plays its sounds as the score, records, FULL COMBO and rank appear, and the top menu a short room sound when day turns to night or back. Items Obtained, the medley's end and your member's arrival after an R2 change have theirs too. Not built: the song list's L1 / R1 sound (no page keys there), and the Sound page's question on leaving. Their level against the voices is set by ear to the PS4's.
- **Not built either:** Audio Output from Controller (sound from the DualShock's speaker, which the PC port cannot reach); the Options page's Like Display Settings (it shows the Likes other players send online, so there is nothing to show offline). View Live Show without photos goes straight back to the song select.
- **Live Show Medley:** others' Set Lists (online); the card strip on Change Stage (Left/Right step through the stages).
- **Simplified:** some screen transitions, animations and small icons; on saves from before the stage locks, every stage and the arcade CHALLENGE charts stay open.

The project's roadmap lists the details.

## Command line (for testing)

```
sif.exe [--game DIR] [--data DIR] [--lang en|cn|tw|jp]
        [--title | --menu | --select | --live ID:VARIANT [--autoplay] [--approach MS] [--stage stNNN] [--costume dNNN] [--member N]
         | --calibrate | --result-demo | --ui SCREEN:LAYOUT[:CLIP] | --show VFS_PATH | --movie VFS_PATH | --play SHEET:CUE|none]
        [--date YYYY-MM-DD] [--frames N] [--crash] [--route FILE [--shots DIR] [--hidden]]
```

| Option | Effect |
|---|---|
| (none) | Same as `--title`: logos, title screen, top menu |
| `--menu`, `--select` | Start at the top menu or the song select |
| `--lang` | UI language (default: settings.ini's `language`, else `en`) |
| `--live 10:4` | Play song 0010 on chart variant 04 directly (00-04 arcade difficulties) |
| `--autoplay` | Press every note on time |
| `--approach MS` | Note travel time in ms instead of the Rhythm Icon Speed (for tests) |
| `--lyrics-debug` | In lives, list each singing member's current syllable (romaji, mouth, part) in the top-left corner and log every change; `[` and `]` shift the singing mouths by one frame, Backslash resets |
| `--stage st001`, `--costume d003`, `--member 1` | Choose the stage, the costume, or a single member |
| `--game DIR` | Use this dump folder (saved like the first-run choice) |
| `--data DIR` | Use another data folder |
| `--date 2026-07-28` | Use this date instead of the computer's (birthday events, the login bonus) |
| `--frames N` | Close after N frames |
| `--route FILE`, `--shots DIR`, `--hidden` | Play a scripted route from `tests/routes/` (exit code 0 pass, 3 fail; `sif.log` says why), save its shots to DIR, without a visible window (shots then come out black) |
| `--result-demo`, `--ui …`, `--show …`, `--movie …`, `--play …`, `--crash` | Developer views: a fixed result screen, any UI layout, one texture, one movie, one sound, a crash-report test |
