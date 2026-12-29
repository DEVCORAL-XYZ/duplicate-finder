# duplicate-finder

Finds files with identical contents and shows how much space the extra copies use. It only reports: nothing is changed or deleted.

Needs a C compiler and `make`, on Linux or another Unix-like system.

```sh
make
./duplicate-finder ~/Pictures
```

```
2481920 bytes each:
  /home/me/Pictures/beach.jpg
  /home/me/Pictures/old/beach-copy.jpg

1204 files scanned, 2.5 MB used by extra copies
```

## How it works

1. Files are sorted by size, since files of different sizes cannot match.
2. Files that share a size are hashed.
3. Files that share a hash are compared byte by byte, so a match is always real.

Empty files and symbolic links are ignored, and hard links to the same file are not counted as copies.

Run the tests with `make test`.
