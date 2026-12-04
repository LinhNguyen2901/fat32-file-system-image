# FAT32 File System Utility

**COP4610 Project 3**

A shell-like utility written in C for reading and changing a FAT32 file system
image. It supports directory navigation, creating files and directories,
reading and writing files, moving entries, and removing entries.

## Table of Contents

1. [Group Members](#group-members)
2. [Division of Labor](#division-of-labor)
3. [File Listing](#file-listing)
4. [How to Compile and Run](#how-to-compile-and-run)
5. [Features Implemented](#features-implemented)
6. [Development Log](#development-log)

## Group Members

| Name | GitHub ID | Email |
| --- | --- | --- |
| Jenny Jiang | specificShark | jjj24d@fsu.edu |
| Linh Nguyen | LinhNguyen2901 | LTN23@fsu.edu |
| Sid Nguyen | hoangdung-nguyen | hn24c@fsu.edu |

## Division of Labor

This was our original division of labor. Each member implemented their assigned
parts. We also made later fixes across parts, listed in the development log.

| Part | Commands and work | Member |
| --- | --- | --- |
| Part 1: Mounting the image | Image setup, prompt, `info`, `exit` | Sid Nguyen |
| Part 2: Navigation | `cd`, `ls` | Linh Nguyen |
| Part 3: Create | `mkdir`, `creat` | Linh Nguyen |
| Part 4: Read | `open`, `close`, `lsof`, `lseek`, `read` | Sid Nguyen |
| Part 5: Update | `write`, `mv` | Jenny Jiang |
| Part 6: Delete | `rm`, `rmdir` | Jenny Jiang |
| README and documentation | File listing, build instructions, and work summary | Linh Nguyen |

## File Listing

```text
fat32-file-system-image/
|-- Makefile             Build rules
|-- README.md            Project documentation
|-- .gitignore           Ignores build output and local test files
|-- include/
|   |-- fat_utils.h      FAT and directory helper declarations
|   |-- filesys.h        Shared types and command declarations
|   `-- lexer.h          Input parser declarations
`-- src/
    |-- create.c         mkdir, creat
    |-- delete.c         rm, rmdir
    |-- fat_utils.c      FAT and directory helpers
    |-- filesys.c        Main loop and command dispatch
    |-- info.c           info
    |-- lexer.c          Input parsing
    |-- navigation.c     cd, ls, and navigation state
    |-- read.c           open, close, lsof, lseek, read
    `-- update.c         write, mv
```

The Makefile creates object files in `obj/` and the executable at
`bin/filesys`. These build outputs are ignored by Git.

## How to Compile and Run

Requirements: `gcc` (C99) and `make`. The program uses only the standard C
library.

### Compile

```sh
make
```

This creates `bin/filesys`.

### Run

```sh
./bin/filesys path/to/fat32.img
```

Pass the image path as the only argument. The image must be readable and
writable. The prompt shows the image name and current directory. Type `exit`
to close the image and quit. Use `make clean` to remove build outputs.

## Features Implemented

| Command | What it does |
| --- | --- |
| `info` | Shows FAT32 boot-sector and image details. |
| `ls` | Lists the current directory, including `.` and `..`. |
| `cd DIRNAME` | Changes the current directory. |
| `mkdir DIRNAME` | Creates a directory. |
| `creat FILENAME` | Creates an empty file. |
| `open FILENAME FLAG` | Opens a file with `-r`, `-w`, `-rw`, or `-wr`. |
| `close FILENAME` | Closes an open file. |
| `lsof` | Lists open files, modes, offsets, and paths. |
| `lseek FILENAME OFFSET` | Sets the offset of an open file. |
| `read FILENAME SIZE` | Reads from an open file at its current offset. |
| `write FILENAME "STRING"` | Writes quoted text at the offset of a file opened for writing. |
| `mv NAME DEST` | Renames an entry or moves it into an existing directory. |
| `rm FILENAME` | Removes a closed file and frees its data. |
| `rmdir DIRNAME` | Removes an empty directory. |
| `exit` | Closes the image and quits. |

Example commands after starting the program:

```text
creat NOTES
open NOTES -rw
write NOTES "hello"
lseek NOTES 0
read NOTES 5
close NOTES
exit
```

## Development Log

### Jenny Jiang

| Date | Work done |
| --- | --- |
| 2026-11-29 | Added shared FAT and cluster-chain helpers; implemented `rm`, `rmdir`, `write`, and `mv`. |
| 2026-12-04 | Stress tested all commands on the course fat32.img with AddressSanitizer; no memory errors or image corruption found. |

### Linh Nguyen

| Date | Work done |
| --- | --- |
| 2026-11-25 | Added navigation state, `ls`, and `cd`. |
| 2026-11-26 | Added `creat` and `mkdir`, including support needed for writes. |
| 2026-12-01 | Improved extra-argument and FAT read error reporting. |
| 2026-12-03 | Added boot-sector checks, numeric argument checks, and clean exit on EOF; fixed `mkdir` space handling, quoted backslashes, and moves involving open files. |
| 2026-12-03 | Wrote the README with the division of labor, files, and build steps. |

### Sid Nguyen

| Date | Work done |
| --- | --- |
| 2026-11-24 to 2026-11-25 | Set up the repository and implemented the shell, `info`, and `exit`. |
| 2026-11-27 | Added the open-file table and the Part 4 read commands. |
| 2026-11-30 to 2026-12-01 | Consolidated shared helpers and improved numeric and FAT error handling. |
