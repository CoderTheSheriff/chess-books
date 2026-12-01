# Contributing to the chess books repository

Thanks for your interest in contributing to the chess-books repository! Before getting started, you just need Git, a GCC compiler supporting C++20 or newer, and perhaps an IDE, that's it.

The steps are given below based on what kind of contibution you are doing:

## Publishing an opening book or training data

If you plan to publish your own opening book or training data, make sure the file is in `.epd` format and follows our layout for listing positions:

```
<FEN> <w|b> <castling> <ep> c9 "<WDL>";
```

For example:

```
rnbqkbnr/ppppp2p/5p2/6pQ/4P3/2N5/PPPP1PPP/R1B1KBNR b KQkq - c9 "1-0";
```

You can convert SANs and PGNs into `.epd` files using the included converter tools. If your file is over **400 MB**, please compress it into a `.7z` archive using the LZMA2 algorithm. Finally, every position obviously needs to be legal, you can verify yours using our validation tool:

```bash
./chess-books validate <your-book.epd>
```

## Contributing code

Whether you're adding a new helper tool or just submitting a small patch, please make sure your code aligns with our main goals which are adding useful helper commands, ensuring robust error handling, and optimizing conversion speeds.

To get started, fork the repository, clone it to your machine, and make a new branch for your changes:

```bash
git checkout -b feat/your-feature-name
```

Once you've written your code, compile it with C++20 and make sure you didn't break any existing commands. If you touched anything related to move generation or parsing, run our benchmark to make sure speed hasn't taken a hit:

```bash
./chess-books perft
```

And compare nodes per second (Mnps) with the previous version to confirm.

When everything looks good, commit your changes with a message and push the branch up to your fork:

```bash
git add .
git commit -m "Add your clear commit message"
git push origin feat/your-feature-name
```

From there, just head over to GitHub and open a Pull Request against our `main` branch and we'll review it soon.

# License

This project is licensed under [**CC0 1.0 Universal**](https://github.com/CoderTheSheriff/chess-books/blob/main/LICENSE). By submitting a Pull Request, you agree that your contributions will be released under the same license, and if you're uploading an opening book or dataset, please make sure you have the rights to share it publicly.
