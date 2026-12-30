# Atlas

A silver-and-black hub for your Geometry Dash demon progress. Open it with the Atlas button on the main menu or on the Creator page.

## The tabs

- **Profile** - your icon, name, stars leaderboard rank, a skill chart, your top 3 hardest demons and an About Me. Pointercrate top 100 players get a rank-coloured background.
- **List** - the Pointercrate demon list (Main, Extended, Legacy) with the ones you have beaten, plus a **Player List** of the Pointercrate top 100 players.
- **Players** - search any Geometry Dash player by name and open their GD profile or their Atlas page. Your last 10 are kept under Recent.
- **Advisor** - a skill web built from your beaten demons, level suggestions for your strong and weak skills, and your best and weakest skillsets. Each skill shows the hardest demon you have beaten that has it in its top 3 GDDL skills. Needs one beaten demon that has a GDDL tier.
- **Goals** - pick a target level and set one goal per year, checked automatically from your save.
- **Completions** - every demon you have beaten, with its attempts and the skills it counts towards, and a search by name or ID. Turn one off (a hacked completion, for example) and Atlas stops counting it in your skill web, top 3, suggestions and goals. Your GD save is not changed, and a goal already achieved stays achieved.
- **Settings** - accent colour, light mode, background music and visuals, and your online account. "Swap all BGs with reactive" uses the reactive background in GD's menus too (not shops, vaults or the chest room).

Atlas also adds a button to Geometry Dash's profile popup, and a **POSSIBLE HARDEST** tag on demons that would become your new hardest if you beat them.

## Your online profile

**Nothing from your profile is uploaded until you agree.** Atlas asks the first time you open it while logged in to GD. "Publish now" or turning Auto-publish on in Settings > Account also counts as agreeing.

A published profile holds:

- your GD name and account ID
- your About Me
- your skill chart values
- your top 3 hardest levels
- your visibility setting
- with **Private** visibility, also the account IDs of your GD friends

After you agree, and while Auto-publish is on, Atlas updates it when something changed: when your Profile tab opens, after you edit your About Me, when you change visibility and after you turn demons off or on in Completions.

Demons you turn off in Completions are not counted in your profile. Which ones you turned off stays on your PC, together with your settings.

**Visibility**

- **Public** (the default) - everyone can see your Atlas profile.
- **Private** - only your GD friends see all of it; others see your name and that it is private.
- **Closed** - nobody sees it. Only the fact that it is closed is uploaded.

**Deleting it:** Settings > Account > "Delete my online profile". This also turns Auto-publish off.

## Services Atlas contacts

- **Atlas server** (hosted on Cloudflare) - stores published profiles and is asked for other players' profiles by account ID. To publish, delete, "Verify now" or open a private profile, your account is verified with it first.
- **Argon** by the Globed team (argon.globed.dev) - that account verification. To prove the account is yours it may write a short code into your GD account settings, or post a comment and delete it. Your password is never sent to the Atlas server.
- **Geometry Dash's servers** - player stats and name searches, the names of beaten demons your save no longer has a name for (only their level IDs are sent), and your friends list when you publish with Private visibility.
- **Pointercrate** (pointercrate.com) - the demon list and player ranking; your GD name is searched for your rank.
- **GDDL** (gdladder.com) - demon tiers, skill tags and level search.
- **GitHub** (api.github.com) - asked at most every 6 hours whether a newer Atlas is out. Nothing about you is sent; like any website, GitHub sees your IP address. You can turn this off in Settings ("Check for updates").
- **Level Thumbnails** (levelthumbs.prevter.me) and the thumbnail links of the Pointercrate list (usually YouTube) - level images. You can turn images off in Settings > Appearance.

Thanks to the people behind all of these.

Atlas uses the Montserrat font (SIL Open Font License, included as OFL.txt).

## Requirements

Windows, Geometry Dash 2.2091, and the **Node IDs**, **Argon** and **ImagePlus** mods.
