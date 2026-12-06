# Quiet Positions

This directory holds `.epd` files of quiet chess positions meant for static eval tuning and training. Wanna contribute a dataset? Follow the guidelines below and add your entry to the table.

## Contribution Guidelines

Positions have to be tactically quiet, meaning the side to move can't be in check, and the best move (or quiescence search) can't involve captures, promotions, or immediate tactical swings. Skip positions with forced mates, insufficient material, or trivial endgame tablebase wins.

To avoid overfitting, sample from diverse game phases (opening, middlegame, and endgame), with no more than 1–2 positions taken from a single game. Remove all duplicates, name your file `[positions]-[size]-[source].epd`, and make sure it passes `./chess-books validate` before adding it below.

## Datasets

| File | Author |
| :--- | :--- |
| [723114-medium-zurichess.epd](https://github.com/CoderTheSheriff/chess-books/blob/main/books/quiet/723114-medium-zurichess.epd) | [CoderTheSheriff](https://github.com/CoderTheSheriff) |
