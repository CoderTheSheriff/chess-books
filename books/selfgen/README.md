# Self-Generated Books

This directory holds `.epd` files for self-generated chess data and opening books. If you want to contribute a dataset, follow the guidelines below and add your entry to the table.

## Contribution Guidelines

Positions must exit between 8 and 16 plies and stay within ±100 cp (±150 cp for gambit/unbalanced books), verified at a minimum depth of 12 ply. Positions also cannot contain unresolved tactics, meaning no checks or mid-capture sequences.

Use multi-PV or randomized early moves so no single line exceeds 2% of the total dataset. Remove all duplicates, name your file `[positions]-[size]-selfgen.epd` by either `./chess-books rename [file path]` or manually, and verify it passes `./chess-books validate [file path]` before adding it below.

## Datasets

| File | Author |
| :--- | :--- |
| [995571-large-selfgen.epd](https://github.com/CoderTheSheriff/chess-books/blob/main/books/selfgen/995571-large-selfgen.epd) | [CoderTheSheriff](https://github.com/CoderTheSheriff) |
