# Unbalanced Human Openings (UHO)

This directory holds `.epd` files of unbalanced human opening positions, designed to cut down draw rates in engine testing. Wanna contribute a dataset? Follow the guidelines below and add your entry to the table.

## Contribution Guidelines

Positions have to come from real human games (Lichess, Chess.com, master databases, stuff like that) and exit between 8 and 16 plies. Evals should land in a clear advantage window, typically between +70 cp and +150 cp (or the flip side, -150 cp to -70 cp), verified at 12 ply depth minimum, with no checks or unresolved capture sequences.

Remove all duplicates and transpositions, name your file `[positions]-[size]-[source].epd`, and make sure it passes `./chess-books validate` before adding it below.

## Datasets

| File | Author |
| :--- | :--- |
| [2632036-large-lichess.epd](https://github.com/CoderTheSheriff/chess-books/blob/main/books/uho/2632036-large-lichess.epd) | [CoderTheSheriff](https://github.com/CoderTheSheriff) |
