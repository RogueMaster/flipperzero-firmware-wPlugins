# Changelog

## 1.1 — 2026-12-26

### 🐛 Bug Fixes

- *(view)* Center the Down arrow on its button (`ca35f01`)
- *(view)* Mark the options with sliders (`792d0a7`)
- *(options)* Center each row inside the cursor (`0ec1a42`)
- *(view)* Even out the look of unassigned halves (`5d5a76b`)
- *(options)* Line up every value in one column (`d005fc4`)

### 🚜 Refactor

- *(layout)* Test a layout's lifetime on the host (`84987a0`)
- Set every field in alloc (`0f4910e`)
- *(view)* Draw the ring and split plates in one place (`06f3363`)
- *(keymap)* Handle the main screen on its own (`23d4cad`)
- *(layout)* Read a block's cell on its own (`e13f5a9`)
- *(view)* Draw a plate's half on its own (`e8ba334`)
- Tidy small names and the tests' repeats (`acc8652`)

### 📚 Documentation

- *(screenshot)* Retake the screens after the look fixes (`ec02888`)
- Name the sliders on Back's plate (`ad7a6b6`)

## 1.0 — 2026-12-21

### 🚀 Features

- *(view)* Name the sent action in the status row (`a16107a`)
- *(layout)* Read a button layout from the card (`8ffd07c`)
- *(view)* Name the layout in the status row (`92afd46`)
- *(view)* Cut a long label to its place (`d34b345`)
- *(layout)* Name a rejected layout at launch (`93fcec4`)
- *(layout)* Send PgUp, PgDn and six more keys (`995f79e`)
- *(layout)* Explain a rejected layout at launch (`48c8d8b`)
- *(view)* Show dots in an unassigned half (`d04025b`)
- *(layout)* Explain a broken block at launch (`a8b240e`)
- *(layout)* Switch layouts by a button (`db7bd9f`)
- *(layout)* Say there is no next layout (`fc6adf2`)
- *(layout)* Check every layout file at launch (`8516e6f`)
- *(layout)* Name the built-in layout Built-in (`d5188d1`)
- *(layout)* Keep the layout across launches (`1923ba2`)
- *(options)* Choose the layout from the options (`70ff801`)
- *(options)* Choose how an unassigned half looks (`539bdf0`)
- *(view)* Fit a hold's plate to its label (`5930665`)
- *(view)* Shrink an unassigned hold to its least (`62b17d5`)
- *(view)* Center lone marks and line up texts (`fecd748`)
- *(view)* Share a plate between its tap and hold (`56c45de`)
- *(layout)* Mark the page keys (`524a3b2`)
- *(release)* Accept a major release name (`09b4886`)
- *(skill)* Compose button layouts (`67096dd`)

### 🐛 Bug Fixes

- *(docs)* Move OpenSpec's chords off ctrl+o (`f775559`)
- *(screenshot)* Show the options on a layout file (`58bfdff`)
- *(view)* Show a text narrower than an ellipsis (`b30a7f3`)
- *(build)* Take the sources from src alone (`b883bb9`)

### 🚜 Refactor

- *(view)* Draw a frame from one state (`fed95bd`)
- Rename the idle screen to main (`56e5892`)
- *(keymap)* Read the actions from a layout (`af39e2c`)
- *(actions)* Send the keys the layout gives (`3817f9c`)
- *(transport)* Name every Ctrl letter (`c7306ea`)
- *(view)* Draw the labels the layout gives (`3a7e7f6`)
- *(view)* Flash the half the cell stands in (`ef30be1`)
- *(feedback)* Time the flash and earn the deed by the cell (`f8f13f4`)
- *(action)* Fold the sent actions into one (`9b17a03`)
- *(keymap)* End voice on its hold's release (`adc9eda`)
- *(view)* Name voice's button by its arrow (`ea809ed`)
- *(actions)* Send any number of keys (`5bb9529`)
- *(layout)* Read a layout file in the core (`2ad25ac`)
- *(options)* Read the options from a list (`6bd6e69`)
- *(options)* Scroll a list longer than the screen (`b941600`)
- *(view)* Turn coordinate groups into shapes (`025c222`)
- *(view)* Name every drawn coordinate (`ba436f1`)
- *(view)* Group each element's constants (`f392bd0`)
- Order every source file by one skeleton (`11074df`)
- Group every struct's fields by meaning (`f5ec9b2`)
- *(view)* Put the coordinate types in order (`ac731e8`)
- *(view)* Write a mark's advance once (`91f6568`)
- *(keymap)* Open the options and the notice over the mode (`fc61f45`)
- *(view)* Split four parts off the main board (`7080787`)
- *(view)* Give each board a file of its own (`a940f4a`)
- *(layout)* Move the words to a vocabulary (`16604d5`)
- *(keymap)* Split off the options' choice (`ac203d3`)
- *(options)* Define an option's values once (`9aadaaa`)
- One battery and timer callback, enum loops from 0 (`a5249bb`)
- *(keymap)* Write the other link once (`2e5b26a`)
- *(view)* Hold a layout's name to one width (`3b68b59`)
- *(view)* Give the ring's plate a file (`6617953`)
- *(keymap)* Leave the notice to the app (`401edd2`)
- *(view)* Write a label's width once (`c7f845d`)
- *(plate-fit)* Write the widest and a label's room once (`df3e7bf`)
- *(view)* Write the voice key's hint once (`4d0ab03`)
- Write the light and the key room once (`2a2c699`)

### 📚 Documentation

- *(openspec)* Rename the idle screen to main (`4eb4b85`)
- *(openspec)* Split the status requirement (`94d61f2`)
- Install from the Flipper Apps Catalog (`522fa6d`)
- *(host-tests)* Name one sent action, not nine (`45d1355`)
- *(guide)* Add the button layouts page (`cecfab5`)
- *(guide)* Drop explore and archive from OpenSpec (`663e819`)
- *(ui)* State constraints in place of board names (`27ee5e2`)
- *(layouts)* Label the read layout's pages PgUp and PgDn (`8f878fb`)
- *(specs)* State behavior, not code placement (`3f8fccf`)
- *(specs)* State layout file checks as observed (`93b8fed`)
- *(specs)* State the layout choice as observed (`ceb8743`)
- *(specs)* State the options as observed (`18be2f6`)
- *(screenshot)* Retake the screens with layouts (`3845c29`)
- *(readme)* Describe layouts and the options (`e166bc6`)
- *(catalog)* Describe layouts and the options (`4b7da41`)
- *(home)* Describe layouts and the options (`d4295f4`)
- *(specs)* Organize the specs by user behavior (`7cac088`)
- Correct the pages against the specs (`d7832c3`)
- *(site)* Keep small words off line ends (`f695206`)
- Fit the shell snippets to a phone (`b57bfd1`)
- Name the daily xp cap (`2d33d9e`)
- Replace the slogan (`2a2fc71`)
- *(catalog)* Rewrite the description (`788c34b`)
- Correct stale statements before 1.0 (`d781b5a`)

### 🧪 Testing

- *(layout-reader)* Move the example chord off ctrl+o (`d64427e`)
- *(option-list)* Write the suites' lists once (`7ccdac7`)

### 🏗️ Build & CI

- *(release)* List app changes alone in the catalog (`242d525`)

### ⚙️ Miscellaneous Tasks

- *(mise)* Bump act to 0.2.98 (`36daa39`)
- Adopt the copier-f0 template (`f24ae16`)
- *(mise)* Bump tools to the latest versions (`3411cdd`)
- Update from copier-f0 (`82fd728`)
- *(ide)* Connect claude code to clion's mcp server (`47504eb`)
- Update from copier-f0 (`21b99c1`)
- Update from copier-f0 (`942145e`)
- Update from the copier-f0 template (`db6dcf0`)
- Update from the copier-f0 template (`522c0a6`)
- Update from the copier-f0 template (`2a7ff8a`)
- Update from the copier-f0 template (`b92cf98`)
- Update from the copier-f0 template (`a5fc6f5`)
- Update from the copier-f0 template (`187b9c2`)
- Update from the copier-f0 template (`e8c5645`)
- Update from the copier-f0 template (`e955688`)
- *(skills)* Add shell-snippet-fmt (`33b6dde`)
- Update from the copier-f0 template v2026.12.6 (`2d4cccc`)

### 🎨 Styling

- Split every body into paragraphs (`ecb626e`)

## 0.4 — 2026-11-15

### 🚀 Features

- *(keymap)* Send left and right arrows on a tap, Esc on a hold (`2dafe77`)
- *(view)* Trace the recess from the case (`e475a8f`)
- *(options)* Add an options screen with a vibration switch (`cf1818e`)
- *(options)* Keep the options across launches (`b6a2c2d`)
- *(options)* Add a backlight option (`0f7dc4a`)
- *(view)* Show the battery after the first press (`fbf98ca`)

### 🚜 Refactor

- *(options)* Hold the options in a table (`07cb212`)

### 📚 Documentation

- Show every screen in the readme and site (`d38bd05`)

### 🏗️ Build & CI

- *(release)* Add six more screenshots to the catalog manifest (`3f65835`)
- *(release)* Show the battery on main.png, list options-bt.png (`8b7fd00`)

### ⚙️ Miscellaneous Tasks

- *(mise)* Bump prek, openspec, node and git-flow-next (`b783d4b`)

## 0.3 — 2026-11-13

### 🚜 Refactor

- *(bluetooth)* Give the nvm wait a type (`932c756`)
- *(link)* Hold the link in the keymap (`916b426`)
- Name every action in switches over Action (`63c8fa3`)
- *(keymap)* Answer a link report in a switch over Mode (`4bd210b`)
- *(keymap)* Hold the wait's restart rule (`45611df`)
- *(view)* Keep what a link shows in a table (`43b23ec`)
- *(display)* Hold the backlight's rule (`32a40c2`)
- *(transport)* Follow the keymap's link (`4201fc7`)

### 📚 Documentation

- *(security)* Name the usb link (`429f647`)
- *(bluetooth-link)* Hold advertising to the offer (`da428b5`)
- Adopt the template's develop-first workflow (`1cd45b4`)
- *(pairing)* Hold the radio only on bluetooth (`cb3059f`)
- *(openspec)* Fill out two spec purposes (`5a92901`)

### 🧪 Testing

- *(deed)* Pin the deed of every action (`ba89d3b`)

### 🏗️ Build & CI

- *(release)* Keep a fork branch with an open pull request (`4feb253`)
- *(release)* Prepend each release to the catalog changelog (`9abb2ef`)
- *(docs)* Publish the site from main (`edaeaff`)
- Check the sources with clang-tidy (`2418317`)
- *(clang-tidy)* Query the compiler the build ran (`2cd3b17`)

## 0.2 — 2026-11-11

### 🚀 Features

- *(deed)* Earn the dolphin xp for dictations and /clear (`c0d89e6`)
- *(reconnect)* Stop advertising after a minute with no link (`6be8b40`)
- *(keymap)* Switch the link by holding right (`3e283c5`)
- *(view)* Draw the usb boards and switch plate (`ac960a3`)
- *(usb)* Act as a usb keyboard over the cable (`d421d5b`)
- *(view)* Show the hold legend on no link (`a0cca23`)

### 🐛 Bug Fixes

- *(keymap)* Act on the screen a gesture began on (`34985ac`)

### 🚜 Refactor

- *(transport)* Split out the key router (`e1afed9`)
- *(asset)* Move the pictures under asset/ (`002c973`)

## 0.1 — 2026-11-07

### 🚀 Features

- *(app)* Show the remote's one screen (`08c2e9d`)
- *(keymap)* Map button events to actions (`c1444e5`)
- *(feedback)* Say how an action confirms itself (`6f6b64a`)
- *(keymap)* Translate firmware button events (`4c2bbec`)
- *(view)* Draw the voice screen and the flash (`a151bdc`)
- *(screen)* Keep what the display shows (`1fdca48`)
- *(app)* Act on the remote's buttons (`1119c46`)
- *(feedback)* Give each flash its duration (`d37aeec`)
- *(view)* Draw the redesigned screen (`8bd5d9a`)
- *(bluetooth)* Bring up the link and show its state (`aa7fb72`)
- *(effort)* Set the effort level from the device (`8603a38`)
- *(actions)* Send every button's keys (`a40dcc4`)
- *(keymap)* Release the voice key on a lost link (`e0f4c67`)
- *(screen)* Keep the backlight on (`a764474`)
- *(view)* Draw the recess around the buttons (`982cdb3`)

### 🐛 Bug Fixes

- *(view)* Center the voice screen (`1e72ec2`)
- *(release)* Look up the tag's commit by its full ref (`76ab21a`)

### 🚜 Refactor

- *(app)* Move the entry point to main.c (`f527dc1`)
- *(src)* Split sources by layer (`e4e6396`)

### 📚 Documentation

- *(test)* State the host test setup (`475bf59`)
- *(readme)* Lead with what the app does (`e7819c4`)
- Add the security policy (`f1eb753`)
- Move the development guide to CONTRIBUTING (`5a6c2ff`)
- *(claude)* End every session on a clean tree (`2f9cf15`)
- Adopt the template's planning and wip rules (`ce1d384`)
- Add the site with home, quick start and the guide (`a11f165`)
- Move usage from the readme to the site (`f3bf827`)
- Move contributing to the site (`7dafe9b`)
- Move development to the site (`4129eb7`)
- List development and contributing pages (`d084c0e`)
- Add the internals pages (`00bcbab`)
- List the internals pages (`cfd5fb1`)
- Show the app icon as the site logo (`3445f96`)
- Shorten the readme (`5c30f38`)
- Put each flash argument on its own line (`263d5b6`)
- Keep Dark Reader off the site (`7573923`)
- Keep the theme overrides inside docs (`a159663`)
- Retake the screenshot in qFlipper (`839a0f4`)

### 🏗️ Build & CI

- Replace the template workflow with ci.yml (`ed6aaa8`)
- Lint shell scripts with shellcheck (`44281fd`)
- *(release)* Cut and publish a release with one command (`9b46165`)
- *(release)* Prepare the Flipper Apps Catalog branch in the fork (`85f0735`)
- *(docs)* Build and publish the site (`0fb83fb`)
- *(release)* Draft the release and publish it last (`84443f4`)

### ⚙️ Miscellaneous Tasks

- Scaffold openspec project (`e13184c`)
- *(editorconfig)* Adopt flipper c style (`ab83c1e`)
- *(toolchain)* Bootstrap the flipper toolchain (`08359f0`)
- *(debug)* Add device debugging and ide tasks (`a38f566`)
- *(ide)* Track the idea files clion needs (`02a8714`)
- *(ide)* Add the test run configuration (`9893e8d`)
- *(icon)* Take the slash icon from the wireframe (`1b0162a`)
- *(app)* Fill in the manifest (`249c0c1`)
- License under GPL-3.0 (`ea29219`)
- *(changelog)* Generate the changelog with git-cliff (`20728d3`)
- *(prek)* Skip compile_commands.json in check-symlinks (`3d5f831`)
- *(mise)* Pin shellcheck 0.11.0 (`ac98c3a`)
- *(mise)* Pin zensical 0.1.0 (`f95d5d4`)
