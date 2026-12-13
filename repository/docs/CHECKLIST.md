# Release checklist (M9)

A person's check of every screen, done once on the Release build (`work\build\release\sif.exe`). Tick a box when the screen looks and behaves right; write a short note under a box that does not.

The routes (`tools/routes.py`, see [BUILD.md](BUILD.md)) already check that each flow works and what it logs. This list is about what the routes cannot see: how things look, sound and feel. Where a route saved a picture, it is named after **Shot**. With `--shots`, the pictures are in `work\routes\<data folder>\shots\<route>\`, and `work\routes\shots_sheet.png` collects them on one page.

**Checked by the user:** 2026-11-10, everything except three items; those three (the top-menu wheel, the end of the song, Game Settings) after fixes F1-F4, 2026-11-14. Every box is ticked.

Your own play is the reference. [PLAY.md](PLAY.md) lists the keys and what is not built yet; the items here do not ask for those.

## Build and first start

- [x] **Build:** [BUILD.md](BUILD.md)'s steps build `sif.exe` without errors.
- [x] **First start** with an empty data folder (`sif.exe --data work\try`): a box explains that no game folder is set, with **Choose folder...** and **Quit**.
- [x] **Wrong folder:** choosing a folder that is not the dump (for example one with only a `.pkg`) shows the reason and lets you choose again.
- [x] **Right folder:** choosing `CUSA24620`, or the folder above it, starts the game. The next start skips the box.
- [x] **Double-clicking** `sif.exe` opens the title screen. No developer view.

## Boot (route `boot`; Shot: `boot_logo`, `boot_menu`)

- [x] The CRI and Square Enix logos, then the notice, then the title screen; any key moves on.
- [x] The title screen looks like the game's: logo, background, "press any key".

## Top menu (routes `boot`, `talk`; Shot: `boot_menu`)

- [x] **The wheel:** Left/Right turns it, every icon shows, the submenu fans beside the current icon (2 to 5 entries), Up/Down picks an entry and the focused banner turns coloured.
- [x] **The header:** name plate, accolade and badge.
- [x] **Voice:** Honoka greets you by the time of day; T plays another line. (Since M13 the greeting is your chosen member's.)
- [x] **Esc** leaves the game.

## Song select (routes `career_1_play`, `select_back`)

- [x] **Song list:** covers, titles, and each chart's best rank after you have played it.
- [x] **The four steps:** song, difficulty, stage, costume. Each is clear on screen, and Enter moves on.
- [x] **Esc** goes back one step; at the song list it returns to the top menu.
- [x] **Add-ons:** the songs and costumes of your own add-ons appear and can be played.

## Live (routes `live_mus`, `live_aqours`, `live_saintsnow`, `play_keys`; Shot: `live_mus`, `live_aqours`, `live_saintsnow`)

- [x] **Stage and members:** the stage, the members dancing in time, the song's camera.
- [x] **Stage screens:** they play the song's video, moving with the music.
- [x] **Indicators and notes:** nine indicators with their button icons. Notes come out from under the microphone and are the indicator's size when they arrive.
- [x] **Holds:** a white band with a solid white end cap; both turn pink while held.
- [x] **Simultaneous notes:** brackets that alternate orange and blue. A pair of holds has brackets at both ends, in opposite colours.
- [x] **A hold ending on a press:** when a hold ends just as another note is to be pressed (0010 HYPER at 13.3 s: the ↓ hold ends on an R1 press), the hold's end cap and the other note both wear brackets, in the same colour.
- [x] **Judgement text** at each lane (PERFECT, GREAT …), and the **hit sounds**, one per judgement.
- [x] **Combo** low in the centre, see-through.
- [x] **Top bar:** score, the rank gauge, LOVELIVE! letters lighting up with the rhythm icons.
- [x] **Finale:** after all nine icons, the finale section with yellow notes and the higher score.
- [x] **End of the song:** ALL PERFECT or FULL COMBO when earned, then LIVE CLEAR once the music is over; the members keep dancing, the screen fades to white, then the result (about 10 s in all).
- [x] **Timing:** presses on the beat give PERFECT; if not, `sif.exe --calibrate` fixes it.
- [x] **Smoothness:** no stutter, and the music never drifts from the notes.

## Result (route `career_1_play`; Shot: `career_result`)

- [x] Score, max combo, the five counts and the rank match the play.
- [x] NEW marks a new best only.
- [x] Any key returns to the song select. (Since M11 the first key turns to Items Obtained; see below.)

## Costumes (routes `costumes`, `materials`; Shot: `costumes`, `costumes_made`, `materials`)

- [x] **Costume Materials:** the materials you own, for µ's and Aqours.
- [x] **Create/Change Costumes:** each costume's state (Obtained, Ready to Create, Insufficient Materials, download only).
- [x] **Making a costume** uses the materials, and the costume becomes Obtained.
- [x] **Putting a costume on** a member (PageUp/PageDown changes the member): the member wears it in the next live. (Since M13 the screen shows your current member; R2 changes her, and L1 is the special colour.)

## Task List (route `career_3_missions`; Shot: `missions`)

- [x] Tabs, progress and pages.
- [x] A completed mission's reward can be claimed once (GET! → COMPLETED).

## View Live Show, photos and profile cards (M12; routes `live_view`, `photo_gallery`, `member_card_collection`, `profile`, `profile_menu`, `profile_create`, `live_intro`; Shot: `view_live`, `view_member`, `view_end`, `photo_gallery`, `member_card`, `profile_menu_card`, `profile_edit`, `live_intro`)

- [x] **View Live Show:** Play → View Live Show has no difficulty step; its Prepare shows the camera help; the live has no notes and the camera bar at the top.
- [x] **Cameras:** R1 switches MV / Member / View; the Member camera shows a member's face from the front and follows her (D-pad switches members); arrows, L1 and L2 move the camera.
- [x] **Photos:** ○ takes a photo (the picture has no camera info), up to 5; the thumbnails show at the bottom left.
- [x] **End the Live Show:** the song, stage and member card, the photos large and small; □ marks favourites; after Enter the photos are in `data/photos`.
- [x] **Photo Gallery:** newest first, favourites marked and counted (25 at most), Delete refuses a favourite, Space shows a photo full screen.
- [x] **Member Card:** member tabs; owned costumes' cards face up, the others as card backs.
- [x] **Profile Card menu:** no photo: Create is not selectable; with a photo: Create opens the editor; the saved card shows on the left.
- [x] **Edit Profile Card:** the tabs and lists; a landscape frame turns the card; the photo position moves the photo; up to three skill cards; Finish Editing saves, and the card is still there after a restart.
- [x] **Live intro:** before a played live, the member card, the skill cards and "Profile Card Support" with two NPC cards of the song's group (each a whole card picture, e.g. "Umi's fan").

## The live itself (M19; routes `live_skill`, `member_focus`, `career_1_play`; Shot: `skill_banner`, `member_focus`)

- [x] **Combo bonus:** after a song, the result's score is the live's score plus the combo bonus (a full combo adds about a fifth); the rank follows that total.
- [x] **Finale:** with every Rhythm Icon collected, the notes after the finale starts score three times as much (the score climbs faster); hold ticks do not.
- [x] **Skill note and banner:** with a skill card set in slot 1, the first Rhythm Icon of phase 1 fires it: one plate with the skill's name beside the microphone at the top, for the skill's seconds.
- [x] **Skill voice:** when it fires, your member calls out (her `vo_ac_NNN_058` line), over the music.
- [x] **Member Focus:** with a Member Focus card set, the camera turns to your member's face for the skill's seconds, then back to the song's camera.
- [x] **Faces:** in a live, the members' brows, eyes and mouths change through the song (for example a happy smile, raised brows), not one fixed open mouth.
- [x] **Icons:** each phase still shows its three Rhythm Icons (the finale needs all nine).

## Live camera and effects (M23; routes `member_focus`, `live_finale_focus`, `live_view_finale`, `live_skill_effect`, `live_shoutout`)

Set the cards from Prepare for the Live Show → Skill Card Selection. A skill card works only for its own member, so play as the member whose card it is (the card id's first digits are the member: 13008 Honoka, 23005 Eli, 63008 Maki, 163008 Hanamaru). The routes use Honoka's cards: Member Focus 13008, Special Effect Shower 13020 with Judge Support 11000, and Shoutout 13005.

Finale Focus needs your member's HR member card for the costume (M24 below). Without it, start the port with the developer switch, from `work/build/release`: `sif.exe --finale-focus`.

- [x] **Member Focus:** it fires at its skill note (the first Rhythm Icon of its slot's phase, about 34 s into song 0010), not at the song's end. When it fires, the camera swings in to a close-up of your member and holds on her for the skill's seconds, then the song's camera returns. It does not snap to a fixed View Live Show camera.
- [x] **Finale Focus:** with all nine icons and `--finale-focus` (any costume), near the song's end the activation sound plays. The camera then holds a fixed shot on your member, and she looks into it. The other members keep dancing.
- [x] **Launch Finale Focus in View Live Show:** with `--finale-focus`, the MV camera shows the "L1 Launch Finale Focus" box at the top centre (not in Member or View). L1 (Page Up) switches it ON, and the same shot comes at the song's end without the icons.
- [x] **Special Effect Shower:** with Judge Support and Special Effect Shower set, the Judge Support plate appears, and blossoms (or the effect the game picks) drift around the members while it lasts. They fade out as it ends.
- [x] **Start line and Shoutout:** on the screen before the song your member first says a start line (always, with or without cards). With her Shoutout card set, one of her calls follows. The live starts after both. Shoutout has no skill note and does nothing during the song, as in the game.
- [x] **Skill notes:** a timed skill's note has its icon at the top left: a microphone for live skills, a face for camera and effect skills, a dress for material skills.
- [x] **Combo:** each new count starts larger (1.5×) and settles in about 0.2 s. "COMBO" stays in place while the digits grow leftward (compare 99 and 100).

## Faces from the game's code (M22; routes `live_finale_focus`, `live_mus`, `live_saintsnow`, `live_view`)

Compare with the PS4 if you can (View Live Show, the same song and stage).

- [x] **Lip sync speed:** in song 0340 (Susume→Tomorrow), the mouths keep pace with the singing; in "souda susume" Honoka's mouth narrows between the two "su".
- [x] **Blinks:** members blink at the song's own moments (for example Honoka about 9.5 s into 0340's singing), and no glitching. Most songs have no other blinks; a few (0010, parts of 0020 and 0170) also blink now and then between their own moments, as the game's timer does there.
- [x] **Opening:** a live that starts with the members' eyes closed (0340) shows them closed from the first frame, not open then closing.
- [x] **Closed eyes and winks:** Kotori and Umi close their eyes fully in 0340; a wink or closed-eye smile starts as on the PS4, and the eyes open again with a short transition, not a snap.
- [x] **Every face moves (M22 T8):** in song 0010 (Bokura no LIVE Kimi to no LIFE) Rin sings and her mouth closes between lines; the same for Rin in her other costumes and for Eli and Hanayo in costume 10 (blazers).
- [x] **Eyes straight (M22 T8):** in song 0070 (Bokura wa Ima no Naka de) Umi, Honoka, Kotori, Hanayo and Rin look ahead as on the PS4, not to the side, and nobody looks cross-eyed in close-ups.
- [x] **Gaze:** in song 0320 (Wonder Zone) the members look at the camera, at each other or straight ahead at the same moments as on the PS4 (Rin at the camera, Hanayo and Kotori ahead in the user's pictures); irises stay inside the eyes.

## Voice and faces (M21; routes `live_finale_focus`, `live_skill`, `play_keys`)

- [x] **Notes on the right rings:** in song 0340 (Susume→Tomorrow) EASY(AC) the first notes come to ○, then ←, then × (as on the PS4). Before M21 they came to the opposite side.
- [x] **Singing mouth:** in a live (with a costume), each member mouths her own lines and the parts the group sings together, in time with the song; other members keep their mouths shut while one sings a solo line. Try a µ's, an Aqours and a Saint Snow song (every song now has it). (The mouths may open a bit wider than on the PS4.)
- [x] **Finale line:** when the finale section starts (all nine LOVELIVE! letters lit), your member calls out one short line, a single voice.
- [x] **Skill voice:** with a skill card set, the card's member calls out once when the skill fires: one voice (the take may differ from live to live).

## Live fidelity (M20; routes `live_finale_focus`, `live_mus`)

- [x] **Hold points:** a long hold adds points while you hold it, and the rest when you release it at Perfect or Great; an all-Perfect song 0340 NORMAL ends near 49,865 before the combo bonus.
- [x] **Faces in lives:** during a live (not the top menu), the members' faces change with the song (smiles, closed eyes, winks, open mouths), and a new face fades in over a few frames instead of jumping.
- [x] **Blinks:** the members blink now and then during a live, not all at the same moment.
- [x] **Letter pop:** each Rhythm Icon you hit makes its LOVELIVE! letter at the top pop in.
- [x] **Wave:** the moment the ninth letter (!) lights, the nine letters pop one after another from L to ! (a quick sweep, under a second; it is not part of Finale Focus).
- [x] **Finale Focus** (started with `--finale-focus`): with all nine icons collected, a sound plays a little after the finale starts and the camera stays on your member to the end. Without the switch, nothing happens.
- [x] **Combo pop:** each new combo count appears a little larger and shrinks back at once.

## Members come alive (M18; routes `navigator_blink`, `navigator_talk`, `member_choice`, `first_start_1`, `try_on`, `live_costume`, `live_special`; Shot: `navigator_blink`, `navigator_open`, `navigator_talk_1`, `navigator_talk_2`, `member_splash`, `member_umi`, `member_aqours`, `first_tutorial`, `first_menu`, `try_on_ask`)

- [x] **Blinks:** on the top menu (and in Trying It On) your member's mouth rests closed, and she blinks about 5 s after she appears, then every 1-5 s.
- [x] **Lip sync:** while she talks (the greeting, T) her mouth moves with the words and closes at the end; the line fits the time of day (for example Honoka in the morning: `vo_ps_001_007`, not the same seven lines as before).
- [x] **Loading splash:** after choosing a member with R2 (also in Create/Change Costumes, and among a song's singers), her loading picture shows for half a second; none after L2.
- [x] **Nameplate per mode:** after a first start with an Aqours member the header shows 助けて、ラブライブ！ / Aqours大好き; L2 switches to µ's 新入生 and back; each mode keeps its own choice in Change Accolade or Name Plate.
- [x] **Tutorial picture:** the first top menu after a new save shows the tutorial picture of your group once (OK), then the login bonus.
- [x] **Check Costume:** the box shows the member's R card for that costume.
- [x] **Live costume:** with your member in another costume (Create/Change Costumes), a live's chosen costume dresses every member, her too; the intro shows her card in that costume.

## Flow gaps (M17; routes `first_start_1`, `first_start_2`, `profile_name`, `what_next`, `member_mode`, `login_1`-`login_3`, `try_on`; Shot: `first_name_typed`, `first_name_confirm`, `first_member`, `first_member_aqours`, `first_member_profile`, `first_menu`, `profile_name_typed`, `what_next`, `view_what_next`, `member_591`, `member_591_singers`, `member_591_difficulty`, `login_booster`, `login_material`, `try_on_ask`)

To see the first start, start with an empty data folder (`sif.exe --data <new folder>`).

- [x] **Notices:** the white autosave notice before the title and the online notice after it, on every start; any key goes on.
- [x] **New save:** "Save data creation", then the name entry (type up to 10 characters, Backspace; empty gives "New Player"), "Confirm Name" with Back / OK.
- [x] **Choose a Member:** full screen, µ's first on Honoka, the member in 3D on the left follows the cursor, her description below; Page Down / Page Up change the group; her profile, then OK; the top menu starts in her group with her and the name in the nameplate.
- [x] **Player's Name:** Collection → Profile Card → Change Accolade or Name Plate, Page Down past Badge: the name entry; Esc keeps the old name, OK the new one (also after a restart).
- [x] **What will you do next?** after Items Obtained (and after End the Live Show in View Live Show): Close the Window, then a key opens it again; Play Live Show Again starts the same song at once; Return to Song Selection; Return to Main Menu.
- [x] **Song list per mode:** µ's mode shows the µ's songs only; after L2, Aqours mode shows the Aqours and Saint Snow songs.
- [x] **591:** a song your member does not sing asks "You cannot play (song) with this member ..." (Cancel / OK); OK shows the member box with only the singers choosable; the chosen member plays the live (Prepare shows her skill cards) and is gone after the top menu.
- [x] **Login bonus:** the day's first top menu shows "Login bonus" with the booster or key material icon and amount; Enter closes it; not again the same day.
- [x] **Change Costume?:** Enter on an owned costume in Create/Change Costumes asks "Check Costume / Change Costume?" (Back focused); Back keeps the old costume, OK puts the new one on with the twirl.

## Live Show Medley (M16; routes `medley_live`, `medley_edit`; Shot: `medley_start`, `medley_live`, `medley_live_noinfo`, `medley_title`, `medley_second`, `medley_end`, `medley_end_menu`, `edit_cannot_start`, `edit_list`, `edit_slot`, `edit_stage`, `edit_saved`, `edit_discard`)

- [x] **Set List Selection:** the Your and Recommended! tabs (L1/R1), ten lists per group (L2 switches µ's / Aqours), the list's 20 lines "NN.Song / Singers" with the costume, its stage picture and name, and the group logo. The Recommended! tab shows "You cannot edit the recommended set list."
- [x] **Starting:** Enter asks "Confirmation of medley start" ("name" Let's start..., Back / OK). An empty list says it cannot start.
- [x] **The medley:** the songs play one after another on the list's stage, each with its own members in the list's costume. The HUD shows L1/R1 Previous/Next song, Info ON/OFF (□ hides it) and the song name.
- [x] **Between songs:** about 5 s of the beach beside the stage (on Sunshine Arena) with the blue or red band showing the next song's title and credits; then the song starts. A song left with L1/R1 stops at once.
- [x] **End the Live Show:** the list's name and its songs; OPTIONS (Enter) opens "What will you do next?" (Watch the Same Medley List, Return to Medley Selection, Return to Main Menu); Cross (Space) returns to the Set List screen.
- [x] **Editing your list:** Cross Edit List; the line cursor; R1 Clear, R2 Insert, L2 Delete; □ Change Stage; Cross opens Edit Slot NN (Left/Right change the song or costume); Enter (touchpad) Finish Editing keeps the list after a restart; Esc asks "Discard edits and return to list?".
- [x] **Rename:** □ on your list, type up to 16 characters on the keyboard, Enter keeps it.
- [x] **Missions:** after a medley played to its end, its group's medley minutes, "Watch a Live Show Medley that includes …" and "… with the … set" move on the Task List.

## Missions complete (M15; routes `career_3_missions`, `career_1_play`, `live_view`, `talk`; Shot: `missions`, `missions_aqours`, `missions_aqours_member`)

- [x] **Member tab:** only your current member's missions, with her name in them ("Go Chika!", "Chatting with Chika").
- [x] **Group tab:** the current mode's missions; the µ's and Aqours lists keep their own progress (play a µ's live, then check that Aqours' "Play a Live Show!" did not move).
- [x] **A series** shows one step: after claiming "play 1 time", the next step appears in its place.
- [x] **Songs and Costumes tabs:** only the current group's songs and the costumes its members wear.
- [x] **Reward pictures** with "x N": skill cards, items, boosters, accolade plates, name plates, and the member's card in a costume reward.
- [x] **Counting:** a finished View Live Show, photos, the Member camera's minutes on a member, the top menu's phrases and costumes, a made profile card and collected materials move their missions.
- [x] **Rewards N** on the tabs matches the plates showing GET!.

## Friendship, Wai-Wai! Boosters and birthday events (M14; routes `career_1_play`, `profile_menu`, `boosters`, `events`; Shot: `career_items`, `profile_menu_card`, `boosters_menu`, `boosters_prepare`, `boosters_items`, `events_menu`, `events_list`, `events_page`, `events_received`)

- [x] **Friendship:** after a played live, Items Obtained shows "Friendship Points Obtained", "Lv." and "To Next Level" with the bar; more lives raise the level; the profile card's heart shows her level.
- [x] **Login bonus:** the day's first visit to the top menu adds a booster (or 10 key materials on even days); the header shows "Wai-Wai! Booster N".
- [x] **Using a booster:** Prepare shows "Wai-Wai! Booster / You Have N"; □ (Q) shows "Used" and N − 1; the live gives about 10 more material units; the header shows the new count.
- [x] **Ongoing Events:** Event → Ongoing Events lists the current mode's members with their event dates (e.g. Chika "Jul 25th 0:00 to Aug 1st 23:59") and banners; Enter opens a member's page with her points and two reward cards.
- [x] **A running event** (start with `--date` inside a member's window, e.g. `--date 2026-07-28` for Chika in Aqours mode): "Now Open!" on her plate and her banner on the top menu; lives with her add birthday points; at 1000, "Receive rewards" gives her two skill cards.
- [x] **Task List:** the login, booster and Friendship missions count, and a booster reward raises the header count.

## 3D navigator, member choice and Trying It On (M13; routes `navigator`, `navigator_special`, `member_choice`, `live_member`, `try_on`, `live_special`; Shot: `navigator_honoka`, `navigator_chika`, `member_list`, `member_profile`, `member_umi`, `member_aqours`, `member_list_aqours`, `try_on_worn`, `try_on_next`, `try_on_special`, `try_on_menu`)

- [x] **Top menu:** your member stands in 3D on the right, in her own room and her costume; she stands, now and then plays a small idle move, and moves while she talks (greeting, T).
- [x] **R2 (End): Switch Members:** "Choose a Member." with the faces and names; L1/R1 change between µ's and Aqours (with Saint Snow); Cross opens her profile (school year, birthday, blood type, favourite and hated food, sub-unit) and "Continue with this member?"; OK puts her in the room.
- [x] **L2 (Home): Toggle Mode:** µ's ↔ Aqours at once, with that mode's member; the header's logo and plate follow her group.
- [x] **Kept:** after a restart the same mode and member are back.
- [x] **She plays the lives:** the live intro shows her member card; her skill cards and photos are hers.
- [x] **Create/Change Costumes:** she stands on the left in 3D; moving the focus dresses her in that costume ("Trying It On"), also one not made yet; Esc and back: she wears her own costume again.
- [x] **Special colours:** L1 on a costume that has one ("Change to special color") shows the other colours, the hint turns to "Default"; Enter keeps it, and the top menu shows her in it; a live in that same costume shows her in that colour (M18: a live in another costume dresses every member in the live's costume).

## Profile Card (route `profile`; Shot: `profile`)

- [x] The Accolade, Name Plate and Badge tabs. (Since M12 Collection → Profile Card opens a menu first; Change Accolade or Name Plate is its first button.)
- [x] Choosing an item updates the preview and the top-menu header, and it is still chosen after a restart.

## Home charts: Play Live Show (M10; routes `home_select`, `home_unlocked`, `live_home`, `controls_home`; Shot: `home_difficulty`, `home_unlocked`, `home_live`, `live_home`, `controls_home`)

- [x] **Menu:** Play → Play Live Show opens the song select with the pink "Play Live Show:" header; Play Live Show (AC) keeps the arcade select with the green "Play Live Show(AC):" header.
- [x] **Difficulty step:** four cards, BEGINNER, STANDARD, HYPER, ADVENTURE, with the song's levels; STANDARD is chosen first.
- [x] **ADVENTURE lock:** it shows a padlock and "Unlock by getting A or higher in HYPER", and opens after an A (or better) on that song's HYPER.
- [x] **The live:** six rings: blue L1 and R1 in the top corners, Left and Circle at the sides, Down and Cross low. L1/R1 notes are blue. BEGINNER and STANDARD use only L1, Down, Cross and R1.
- [x] **Keys:** `S D F J K L` on the keyboard; L1, Left, Down, Cross, Circle, R1 on the controller.
- [x] **Control Settings:** the list has BEGINNER/STANDARD, HYPER/ADVENTURE and the AC row; Modify on a home row opens the 6-lane Button Controls, and a change there is used in that row's lives.
- [x] **Records:** each home difficulty keeps its own best rank and score.

## Skill and member cards (M11; routes `skill_collection`, `skill_select`, `live_skill`, `career_1_play`, `member_cards`; Shot: `skill_collection`, `skill_select`, `prepare_set`, `skill_banner`, `career_items`, `costume_step`)

- [x] **Prepare for the Live Show:** after the costume step; Skill Card in Use shows the played member's three cards (or "Skill not set."); Enter starts the live.
- [x] **Skill Card Selection:** only the played member's owned cards; Space on a slot then on a card sets it (a star marks cards in use); Page Down removes; OK keeps the choice after a restart.
- [x] **Collection → Skill Card:** member tabs (L1/R1, Tab for the group), owned cards face up, the others as card backs, Skill Info with the level.
- [x] **A skill in a live:** with Judge Support set, its banner appears when the first Rhythm Icon of phase 1 is hit, and slightly late presses are judged better for the card's seconds.
- [x] **Items Obtained:** after the results, a key shows the skill card the live dropped (picture, member, skill, level; "Lv. 1 → Lv. 2" for a copy) and the materials with ×gain and (total).
- [x] **Drops:** materials grow with the rank (about 5-8 units at D, 36-40 at SSS); a costume made for the song gives more.
- [x] **Select Costume:** the costume's picture, effect and description, and the played member's member card large on the right and on each costume plate.

## Options (routes `options_1_change`, `options_2_kept`, `controls`; Shot: `options_sound`, `control_settings`, `controls`)

- [x] **Sound:** the volume changes at once.
- [x] **Game Settings:** Rhythm Icon Speed (Slow to Fast) and timing offset take effect in the next live.
- [x] **Control Settings:** the controller's lane buttons can be changed, and T restores the defaults.
- [x] **Settings are kept** after a restart.

## Calibration (route `calibrate`)

- [x] `sif.exe --calibrate`: 24 clicks; pressing Space on them stores an offset, and judgement feels right afterwards.

## Languages (routes `lang_cn`, `lang_tw`, `lang_jp`; Shot: `lang_cn`, `lang_tw`, `lang_jp`)

- [x] `--lang cn`, `tw` and `jp` show the menus in that language.

## Controller

- [x] **Menus:** a DualShock 4 or another SDL gamepad works: D-pad, Cross to confirm, Circle to go back, Start.
- [x] **Lives:** the default lanes L2, L1, Left, Down, Right/Square, Cross, Circle, R1, R2.

## Docs

- [x] [PLAY.md](PLAY.md) matches what you saw, and its "not built yet" list is fair.

## Live skill leftovers (M24; routes `live_hr_card`, `live_special`, `live_skill_frame`, `live_skill_effect`)

Start the port without `--finale-focus`. You need a costume's HR member cards: claim the Task List's Costume mission "Play wearing [costume] 20 times" (its reward is that costume), or use a costume from your own add-on.

- [x] **HR card on the intro:** play as your member in that costume. The screen before the song shows her HR member card (the special picture), not the normal one. In a costume without HR cards it shows the normal card.
- [x] **Finale Focus in normal play:** in that costume, with all nine icons, Finale Focus launches near the song's end (its sound, then the fixed shot on her), with no switch. In a costume without HR cards it does not.
- [x] **View Live Show:** in that costume, the MV camera shows the "L1 Launch Finale Focus" box without the switch.
- [x] **Missions:** "Get [N] types of HR Member Cards" counts the costumes whose HR cards you hold, per group, and "Watch a Finale Focus of [member] [N] times" counts her launches.
- [x] **Special Effect Frame:** with Judge Support and Special Effect Frame set, when Judge Support fires a frame of hearts, sparkles, a music staff or the like plays around the screen's edges (not around a member) while it lasts. Note its size, place, and whether it is over or under the score and gauge.
- [x] **Effect look (Shower and Frame):** sparkles and hearts glow (added light), petals and flowers cover. Petals and snow spread out from the middle and drift sideways as they fall. Compare the size of the petals and sparkles with the game.

## Screen leftovers (M25; routes `prepare_settings`, `boosters`, `missions_screen`, `career_3_missions`)

- [x] **Prepare's buttons:** Left/Right move along Game Settings, Profile Card Selection, Skill Card Selection and LIVE START, and go round (Right on LIVE START reaches Game Settings). Nothing is skipped.
- [x] **Game Settings pop-up:** on Prepare, Game Settings opens a "Game Settings" pop-up over Prepare. Rhythm Icon Speed and Timing offset change with Left/Right, and the pop-up closes back to Prepare with the focus still on Game Settings. The live uses the new speed, and Options → Game Settings shows it too.
- [x] **Material Information:** the panel at the bottom right shows the song's Obtainable Materials, the costume's effect line ("Key Materials drop more easily when worn during songs that yield both …"), and a "Key material probability … up!" badge when the costume suits the song. Compare the badge's letter (S, M, …) with the game for the same song and costume.
- [x] **Booster badge:** after □ uses a Wai-Wai! Booster, the panel also shows the booster's badge.
- [x] **Profile Card in Use:** no stray letters ("ZYXWV…") over the panel.
- [x] **Play Live Show Again:** the same song starts at once, without Prepare, and without a booster even if one was used before.
- [x] **Task List NEW:** on a save that has not opened the Task List, every mission and tab shows NEW except the focused mission; a mission's NEW goes once the cursor has been on it, and stays gone after leaving and coming back.
- [x] **Display by:** the list opens on "Display by: Progress": completed missions first, then those in progress by their percentage, then the claimed ones. Claiming a reward moves that mission down among the claimed ones. □ changes it to "Display by: Basic" and back.
- [x] **Task List member:** your member stands on the left on her own background, and the header shows her group (µ's or Aqours / Saint Snow). L2 switches to the other group's member and R2 opens the member box; the list, header and background follow her, and the top menu shows her afterwards.
- [x] **Plates:** a completed mission shows "Receive rewards" at the right; each tab shows "Rewards" with the number ready to claim.

## Prepare and settings (M26; routes `prepare_settings`, `boosters`, `home_select`, `options_1_change`, `options_3_live`, `controls`, `missions_screen`)

- [x] **Prepare's member:** your member stands in the middle of Prepare for the Live Show, in the costume she wears on the top menu, about as big and placed as in the game. Standing, she opens her arms in welcome; after 30 s she says a line with a talk motion, and LIVE START makes her say a start line.
- [x] **Greyed buttons:** Profile Card Selection is always greyed, and Skill Card Selection is greyed while the member owns no skill card. Enter on a greyed button does nothing and plays the game's error sound.
- [x] **Background Brightness:** Options → Game Settings and Prepare's pop-up have "Live Show Background Brightness" (Dark, Medium Dark, Medium Bright, Bright; Bright by default). In a live, each step darker dims the stage and members as much as on the PS4, while the notes and the HUD stay bright.
- [x] **Rhythm Icon Button Display:** the same pages have it as ON / OFF (ON by default), with the two note pictures beside it. OFF takes the button marks off the notes and the lane rings, as on the PS4.
- [x] **Vibration:** Options → Control Settings has a Vibration row (ON by default). Switching it on gives one short buzz. In a live the pad buzzes on a Bad and a little longer on a Miss, and never on good hits; with Vibration off it stays still. Compare the feel with the PS4.
- [x] **Task List:** your member greets you with a line on entry and keeps her welcoming pose; each plate reads "Progress have/need", and a completed mission shows ✕ "Receive rewards". L2 shows the member loading screen before the other group's member, as R2 does.
- [x] **Selected panel:** on the right, "選択中" shows only on the row of the step being chosen (song, difficulty, stage, costume) and on none on Prepare. The stage's picture appears from the costume step on, and the costume's card and name on Prepare.

## Menu sounds (M27; routes `missions_screen`, `member_choice`, `prepare_settings`, `medley_edit`, `options_4_language`)

- [x] **Key sounds:** in the menus, moving the cursor or the page (arrows, L1/R1, L2/R2), Enter, Back and □ each play a sound, as on the PS4. Compare which sound and how loud against the members' voices and the song previews.
- [x] **Screen sounds:** a pop-up plays a sound as it opens and another on Back or No; the title plays one when you press a key on it (once, not when you come back to the top menu), and the top menu one on L2 / R2; the member box as it opens and closes; on Prepare a greyed button gives the error sound, LIVE START its own and □ the booster's; claiming a Task List reward its own, and a mission that cannot be claimed the error sound. Note any screen where the PS4 plays a different sound or none.
- [x] **Typing:** typing a name (first start, Profile → Player's Name, Rename in Live Show Medley) makes no menu sounds.
- [x] **Claim reply:** claiming a Task List reward makes your member answer with a line and a gesture: a skill card or costume, an accolade, frame or name plate, a key item, or another item or a booster each have their lines, as on the PS4. With 9 boosters held, claiming another booster gives a different line.
- [x] **Change Language:** Options → Game Settings has Change Language at the bottom (Japanese, English, Simplified and Traditional Chinese). Changing it and leaving asks "Save the settings and return to the title screen. Proceed?"; Yes starts again at the title, and the game is in that language from then on, also after a restart. No stays on the page.

## Sound leftovers (M28; routes `options_1_change`, `member_choice`, `missions_screen`, `career_1_play`, `career_3_missions`)

- [x] **Silent keys:** on each screen, a key that does nothing there makes no sound (for example □ or L1 on the top menu, Up/Down on the song select).
- [x] **Top menu:** Left/Right (the wheel), Up/Down (the list) and choosing an entry each have their own sound; L2 "Toggle Mode" plays a sound and R2 only the member box's. Entering the top menu at night after a daytime visit (or the other way round) plays a short room sound once.
- [x] **Screen key sounds:** the Task List's tabs (L1/R1), pages of 5 (Left/Right), □ "Change Order" and L2; the collections' L1/R1 and L2; Live Show Medley's slot editing (R1 Clear, R2 Insert, L2 Delete); Options → Sound plays the volume as you change it, Game Settings' values click. Compare each with the PS4.
- [x] **Result:** after a live, the score window, a NEW record, FULL COMBO / ALL PERFECT and the rank each play their sound in turn, at about the PS4's timing; leaving the score page and the Items Obtained page with rewards have their own.
- [x] **Reward pop-up:** claiming a Task List reward shows "Achievement Reward" with the reward's picture and name; OK closes it and then your member answers.
- [x] **Save settings:** leaving Options → Game Settings asks "Save settings and return to Main Menu?"; Yes leaves, No stays on the page.

## Rewards, medley, faces and loading (M29; routes `career_1_play`, `medley_edit`, `medley_live`, `member_choice`, `try_on`, `select_back`, `first_start_1`)

- [x] **Items Obtained:** after a live the page fills in turn: your member's line, each skill card with its sound (new, level up or max level), the standard materials under a running sound, each key material with its own, her second line, then the Friendship gauge filling with a sound per level and a line at the first. Keys wait until it is done. Compare the pace with the PS4.
- [x] **Result sounds:** a sound as the score page appears; on a live that raises the member's emblem rank, a sound at the end of the score page; after an R2 member change on the top menu, a short sound as she arrives; the medley's end screen has its sound.
- [x] **FULL COMBO with a skill:** a Good under Combo Support (or Judge Support+) keeps FULL COMBO in the live, the result and the records.
- [x] **Medley interval:** between songs the camera shows one of the stage's own views (on Sunshine Arena: the rig and balloons, behind the screens, the sea and hills, the beach) and drifts a little; the views change from song to song.
- [x] **Medley end screen:** your member of the list's group stands on the right in 3D.
- [x] **Edit Slot:** the card strip shows under the panel for Songs and Costumes, with the counter; Left/Right move one card, L1/R1 a page. On a costume with a special colour, □ switches it ("Change to special color" / "Default").
- [x] **Loading splash:** after a member change the splash shows "Loading..." at the bottom right; the first start's member choice shows it too.
- [x] **Costume curtain:** on Create/Change Costumes, each time you move to another costume the yellow curtain slides closed over her, she changes behind it, and it opens on the new costume.
- [x] **Faces:** on the top menu her face changes during idles and some talks (smiles, closed eyes) as on the PS4.
- [x] **Tutorial 1:** a new save's first Play Live Show (AC) shows the "high degree of difficulty" picture; OK closes it, and it does not come back.

## The result screen (M30; routes `career_1_play`, `boosters`, `stage_unlock`, `what_next`)

The stage items need a new save: start `sif.exe --data <an empty folder>` (your own save is not touched).

- [x] **Badges:** a live that raises the member's Friendship level by one or more gives a badge per level; Items Obtained shows a BADGE icon per badge with its sound, and focusing it shows the badge plate, its name and "Archive Badge".
- [x] **Drop Support booster:** a live with a Drop Support card that gives a Wai-Wai! Booster shows its row (booster icon, "Wai-Wai! Booster" and its text), even when you already hold 9.
- [x] **Birthday plate:** during a member's birthday week (or `--date 2026-07-28` for Honoka), a live with her slides her event plate in at the end of the score page with a sound: her points from this live, her total and progress, her chibi.
- [x] **Locked stages:** on a new save, Play Live Show's Stage Selection starts on an open stage; the locked ones (µ's 4-19, Aqours 101 and 105-112) show a padlock, and OK on one is refused with the error sound. The medley's Change Stage shows the padlock and refuses it too.
- [x] **Stage unlocked:** after a live on a new save, the key after Items Obtained shows "This stage has been unlocked!" with the next stage's picture and name (Pedestrian Mall after Live Show Stage); OK closes it, and that stage is open from then on.
- [x] **ADVENTURE unlocked:** an A or better on a song's HYPER (Play Live Show) shows "The difficulty level ADVENTURE has been unlocked!" with the CD cover and title, after any stage pop-up and before "What will you do next?".
- [x] **Reveal pace and sounds:** each item and key material pops in with its short animation before the next; the standard materials come quickly under their running sound, and the Friendship gauge's sound runs smoothly without restarting. Compare the pace with the PS4, and listen whether the score window's sound keeps going on the PS4.

## Leftovers of M29 and M30 (M31; routes `career_1_play`, `live_view`, `medley_live`, `song_sort`, `medley_edit`, `loading_tips`, `try_on`, `challenge_lock`, `stage_unlock`)

The arcade CHALLENGE items need a new save: start `sif.exe --data <an empty folder>` (your own save is not touched).

- [x] **The result's member:** after a played live, the score page shows the played member in 3D on the right, in the live's costume (not on Items Obtained). View Live Show's "End the Live Show" and the medley's end screen show her the same way.
- [x] **Filter / Sort:** □ on the song list opens it: Default / Alphabetical Order, Obtained Songs First, and the filters (Songs for Nine, Solo Songs, the subunits, each member; the Aqours mode has its own and Saint Snow's). OK keeps the choice, Release All clears the filters. The list follows it, the bar under the cover reads it ("Display by …", the filter, a logo, an icon or "Other…"), and it is kept after leaving.
- [x] **Edit Slot:** a filled slot opens on its OK row ("Confirm these choices."); Up / Down go OK → Songs → Costumes; Enter acts on OK only. □ on the Songs row opens Filter / Sort; L2 on the Costumes row steps the special colour (only for a costume that has one).
- [x] **Tips loading:** going to the song select, the medley's Set List screen or Create/Change Costumes shows a "TIPS N" screen with its picture and its line (✕ / ○ skip it). Compare the look, the line's place (the PS4 centres it) and how long it stays.
- [x] **Autosave feather:** after something that saves (leaving the costume screen, a live), the feather shows at the top right for about a second.
- [x] **Costume curtain:** it closes and opens a little quicker than before, and her shoes no longer show below its hem.
- [x] **Faces:** in the menus, her expression changes blend instead of switching at once.
- [x] **Unlock pop-ups:** "This stage has been unlocked!" and the ADVENTURE / CHALLENGE ones are titled "Notice".
- [x] **Arcade CHALLENGE:** on a new save, Play Live Show (AC)'s CHALLENGE card is greyed with a padlock and "Unlock by getting A or higher in EXTREME(AC)", and OK is refused; an A or better on that song's EXTREME (AC) shows "… CHALLENGE has been unlocked!" and opens it. Locked ADVENTURE cards are greyed too.
- [x] **Many items (if you reach it):** with more than seven items, Items Obtained shows seven icons and arrows, and Left / Right scroll through the rest.

## Costumes and small glitches (M32; routes `try_on`, `costumes`, `song_sort`, `medley_edit`, `loading_tips`)

Compare each line with the PS4. Every add-on costume counts as obtained in the port, so with your add-ons installed no costume shows "Trying It On".

- [x] **Costumes draw whole:** try several costumes of a few members (Umi's Blazer's Hat and China, Honoka's Blazer's Hat, a frilled one) on Create/Change Costumes, the top menu and a live. No arms stuck straight out, no sleeve or strap pieces flying off.
- [x] **Hanging pieces:** Umi in China: the sleeve ribbons hang down. Blazer's Hat: the jacket's back ribbon hangs behind her. *Known (checked 2026-12-12):* the physics moves but feels off, and some costume or hair parts show through others: the collision shapes and the skirts' side links are not ported (next milestone).
- [x] **Costume screen pose and camera:** focusing a costume, she stands facing the camera with her hands together (no dress-check turn, no idles), framed as close as on the PS4.
- [x] **Trying It On:** the plate shows only for a costume she has not obtained.
- [x] **The grid:** each costume shows her own card: the HR card when you own it, else the R card; the group picture only where she has no card. *Known:* costumes not obtained show her R card, not the PS4's cut-out, and there is no tick on the worn costume.
- [x] **The right side:** her HR card large, with the R card small and tilted beside it when both are owned; the R card alone in the large place otherwise; the store icon when she has none.
- [x] **The description:** "[Costume Description]" as the heading, the text starting under it (long text grows down, not up).
- [x] **Filter / Sort hint:** on the song list and in Edit Slot, the □ hint reads "Filter / Sort" (or the UI language's words), not Japanese.
- [x] **Edit Slot 01:** no small "12345" behind the title.
- [x] **Tips screen:** each line of the tip is centred; her chibi shows at the bottom right with "○ Skip", then "Loading" while the next screen loads. *Guess:* the chibi is the current member; event-outfit chibis are not done.


## Costume physics collision (M33; routes `try_on`, `costumes`, `live_costume`, `live_view`; T7c re-check 2026-12-13)

Compare with the PS4, ideally on the costumes where you saw parts through each other before. Watch both a menu (her standing, Create/Change Costumes) and a live (View Live Show, the Member camera).

- [ ] **Speed:** hair, ribbons, coat tails and skirts swing and settle at the PS4's pace, not quicker. The port now steps them 60 times a second, whatever the screen's refresh rate.
- [ ] **Hair off the body:** long hair (Riko, Umi, Dia, Kanan …) lies on the back and shoulders and does not sink into the back, the shoulders, the head or the face.
- [ ] **Skirts and coat tails off the legs:** they stay outside the hips and legs while she dances.
- [ ] **Layers:** a skirt stays under its coat (You's sailor coat in Kimetayo Hand in Hand), and ribbons stay over coat tails (Umi's Blazer's Hat). Nothing pokes through.
- [ ] **Skirts hold together:** a skirt's pieces don't split open or bunch up as she turns.
- [ ] **Nothing breaks:** no piece flies off, jitters or snaps, in the menus or in lives.
- [ ] **Front and side hair, collars, sleeves (T7a):** they now move too. Kimetayo (`d101`): the collars and boot ribbons swing.
- [ ] **Her own hair (T7b, T7c):** every member's own hair moves (front, side and back hair, twin tails, ponytails). It keeps its modelled shape when she stands or dances slowly: no strands sticking out in spikes, no fringe lifting off the forehead. In a spin, long hair and tails swing out and settle back within about a second (Riko's and Ruby's in Kimetayo, about 37-39 s into the song).
- [ ] **Maid in Wonderland (`d029`):** the animal ears on the hood move, and the sleeves and collars swing. Umi's back hair stays still under the hood; the game does this too (its 0xFF entry, `202612131336-analysis.md`).
- [ ] **Stiff pieces:** pieces the game holds stiff stay stiff and follow the body, for example the second joint of some front hair strands. Nothing that is still on the PS4 sways in the port.
- [ ] **Still known:**
  - the hip, tie and ground shapes are not ported;
  - the legs push skirts as two capsules per leg, not the game's own leg shape;
  - while she turns, the game flings hair outward a little more (its "pull" term, not ported);
  - Umi's Blazer's Hat back strip hangs beside her left leg, not between her legs.

  Note which of these you notice most, and name the costumes where something still looks off.

---

Checked by: ____________  Date: ____________  Build: `git log --oneline -1` = ____________
