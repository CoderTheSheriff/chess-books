# Chess books

This repository is a collection of chess books in `.epd` format. All files follow a strict naming convention of `[positions]-[size]-[source].epd` (or `.epd.7z` if compressed), such as `1000000-large-selfgen.epd`.

The position count must be written as a plain integer with no commas or abbreviations, and every book needs at least 1,000 unique positions. For the source tag, use a short identifier like `selfgen`, `lichess`, `ccrl`, `twic`, etc. or default to `unk` if the origin is unknown.

The size category is determined by the exact number of positions in the file:

- **Small:** 1000–75000
- **Medium:** 75001–750000
- **Large:** 750001–7500000
- **Huge:** 7500001+

## Format & Compression

Every line in an `.epd` file must be deduplicated and strictly follow this format (using the first four FEN fields followed by the `c9` WDL opcode):

```text
<FEN> <w|b> <castling> <ep> c9 "<WDL>";
```

For example:

```fen
rnbqkbnr/1p4pp/p3pP2/3p4/3P4/8/PP3PPP/RNBQKBNR w KQkq - c9 "1-0";
```

Files over **400 MB** must be compressed into `.7z` archives (e.g., `10000000-huge-selfgen.epd.7z`).

A tip to get the exact positions, since every file has one FEN, you can just get the number of lines in the `.epd`.

For Powershell:

```powershell
$text = Get-Content -Raw -Path "[filename]"
if ([string]::IsNullOrEmpty($text) -or $text -match '^[\r\n]+$') { 0 } else { ($text.TrimEnd("`r", "`n") -split '\r?\n').Count }
```

For Linux/macOS terminal:

```bash
awk '/./ {last=NR} END {print last+0}' [filename]
```

## Contributing & License

If you are submitting a new book via pull request, please verify that your position count matches the filename and adheres to the required `.epd` format before opening the PR.

This collection is dedicated to the public domain under the [**CC0 1.0 Universal**](https://github.com/CoderTheSheriff/chess-books/blob/main/LICENSE) license.
