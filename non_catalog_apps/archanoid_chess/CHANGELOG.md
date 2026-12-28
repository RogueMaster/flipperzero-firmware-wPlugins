# Changelog

## 1.0
- Hold Back quits at once from any screen, a running game included; the game is saved first, so Continue picks it up.
- A watchdog makes sure the computer's turn can never hang: if no search runs when one should, it starts again, and a reply that keeps not fitting the position falls back to a legal move.
- No firmware flags in the app manifest (catalog requirement).
- Licensed under the GNU GPL v3.0 or later, so the app and the Prevo-Nano engine stay open in everything built from them.
- Premoves: while the computer thinks, pick up a piece and choose where it goes. An arrow shows it, and it is played the moment the computer has moved (if it is still legal). OK on an empty square or Back cancels it.
- Holding an arrow now repeats sooner and faster, one square per glide, so the cursor runs smoothly across the board and through menus. A lost button release can never make it run away.
- Your piece can be picked up while the computer's move is still sliding in, and the cursor is no longer pulled away from you when the computer moves while you are using it.
- The intro has sound: every falling piece lands on a note, the last king with a thump, and an arcade-style chime when the title is complete.
- Online needs less free memory: the radio check counts what it really uses, and big single blocks are no longer required.
- Memory: when something needs room (continuing a game, online, export), the engine's table shrinks to almost nothing first and grows again later, instead of showing "Not enough memory". Checks also look at the largest free block, not only the total.
- Room for more button presses in a row.
- A firm tap on an arrow is always one square; holding repeats after 0.38 s (0.52 s with a piece in hand).
- The computer can no longer get stuck on "Thinking...": a hint dropped by leaving the board, or a game that ends while it thinks (time, resign), now cleans up properly.
- The pause menu no longer pops up the computer's last move.
- "Not enough memory" now says how much is free and needed, with a tip to close qFlipper (its open session holds a lot of RAM).
- New app ID `archanoid_chess`: stats, saves and games from Pocket Grandmaster move over on the first start.

## 0.9
- New name: Archanoid Chess (saves and stats carry over).
- QR export: the first code is now always a link, also for long games. It opens the whole game if it fits, otherwise the final position; the PGN text parts follow.
- New setting "Export to": chess.com (default) or lichess.
- A goodbye animation when leaving the app: a checkerboard wave, a knight leaping off the screen, and an old TV switching off. Press Back again to skip it.
- Safer shutdown: the screen is detached before anything is freed, so leaving can no longer race a frame being drawn.
- Mashing buttons stays smooth: at most a few presses are handled per frame, scrolling texts never draw outside their box, and a long label can no longer touch the QR code.
- About page: the version line no longer gets cut off. Engine page lists the new incremental evaluation.

## 0.8
- Prevo-Nano is about 40% faster than in 0.7, and plays exactly the same moves (checked on all eight opponents):
  - the evaluation is carried along move by move instead of being counted from the whole board at every position,
  - a small exact cache for the pawn structure,
  - checking whether a move leaves the king in check now only looks at pinned pieces.
- Shorter thinking times to match: the Professor answers in about 3 seconds, Grandmaster Flip in about 5.

## 0.7
- Much lighter on memory: about 13 KB less RAM in use. Online, export and opening saved games check the free memory first and show "Not enough memory" instead of crashing.
- The computer answers 2 to 4 times sooner. The evaluation is twice as fast, the king is no longer searched for on every move, and the screen redraws less often while the engine thinks.
- The time limits of all opponents are retuned, and the order of their strength is kept.
- Undo can no longer leave the computer without a move.
- Online: the goodbye message survives packet loss.
- The result card has more space and shorter texts. Settings scroll.
- QR export also from History (Right on a game) and from the game report (hold OK).
- Resetting the stats rumbles and shakes harder as the bar fills, then ends with one heavy buzz.

## 0.6
- Online play between two Flippers, a board editor, a chess clock, the custom bot, opening names, QR export to lichess and the guide.

## 0.5
- Stars, game history, game report, player name, About page with a live engine test.
