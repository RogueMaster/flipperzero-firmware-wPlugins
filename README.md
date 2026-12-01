# Hit the Number

HIT THE NUMBER is a simple logic/guessing game. It is best played with 2 people using a pen and paper, taking turns guessing the other person's 4 digits number in 10 tries. My mom taught me this game when I was a little boy and I programmed it countless times in many devices over the years. Due to the limited room on the Flipper Zero, it is adapted to 9 tries to guess which make it slightly more difficult.

In a nutshell, you have 9 tries to guess the "secret" 4-digit number the Flipper Zero selected. You input a 4-digit "guess" and get input back on how well your guess did.

## How to play

- Use the D-pad to select digits and press the center button to enter them. Each digit can appear only once in a guess. A number can start with zero.
- Select **OK** after entering four digits. A **bullseye** is a correct digit in the correct position. A **hit** is a correct digit in a different position.
- Select **GIVE UP** to reveal the number after confirming. Select **NEW** at the end of a round to play again.

EXAMPLE: Let's say the Flipper Zero selected 0597 as the "secret" number

Say you "guess": 5291. The feedback you'll receive is 5291-11

Explanation: The 1st 1 after the "dash" is the number of Bullseyes. A bullseye is a right digit in the right position. Notice your guess contains a 9 in the 3rd position AND the number the Flipper secreted ALSO has a 9 in the 3rd position, therefore you have 1 bullseye! The 2nd 1 after the dash means you have 1 hit. A hit means you guessed a correct digit but NOT in the right place. Notice you have a 5 in your guess in the 1st position. The Flipper secret number ALSO has a 5, but NOT in the first position to so you scored a hit.

If you guessed 8246, the feedback would have been 8246-00 which is VERY powerful feedback letting you know that ALL 4 digits in your guess are NOT in the secret number.

The goal is to score 4 bullseyes!

To report a bug or suggest a change, use [GitHub Issues](https://github.com/ad2120/Hit-the-Number/issues).

## License and credits

Created by A Segal. Released under the [MIT License](LICENSE). Portions of the
UI setup are adapted from Derek Jamison's Basic Scenes tutorial. Development of this app was partially assisted by artificial intelligence (AI). See the
[third-party notice](THIRD_PARTY_NOTICES.md) for attribution and license text.
