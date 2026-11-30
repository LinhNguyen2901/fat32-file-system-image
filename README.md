# FAT32 File System Utility

[Description]

## Group Members
- **Jenny Jiang**: jjj24d@fsu.edu
- **Sid Nguyen**: hn24c@fsu.edu
- **Linh Nguyen**: LTN23@fsu.edu
## Division of Labor

### Part 1: Mounting the Image
- **Responsibilities**: [Description]
- **Assigned to**: Sid Nguyen

### Part 2: Navigation
- **Responsibilities**: [Description]
- **Assigned to**: Linh Nguyen

### Part 3: Create
- **Responsibilities**: [Description]
- **Assigned to**: Linh Nguyen

### Part 4: Read
- **Responsibilities**: [Description]
- **Assigned to**: Sid Nguyen

### Part 5: Update
- **Responsibilities**: [Description]
- **Assigned to**: Jenny Jiang

### Part 6: Delete
- **Responsibilities**: [Description]
- **Assigned to**: Jenny Jiang

### Extra Credit
- **Responsibilities**: N/A
- **Assigned to**: N/A

## File Listing
```
filesys/
│
├── src/
│ ├── lexer.c
| ├── fat_utils.c
| ├── info.c
| ├── naviagtion.c
| ├── create.c
| ├── read,c
| ├── update.c
| ├── delete.c
│ └── filesys.c
│
├── include/
│ ├── lexer.h
| ├── fat_utils.h
| ├── filesys.h
│ └── navigation.h
│
├── README.md
└── Makefile
```
## How to Compile & Execute

### Requirements
- **Compiler**: e.g., `gcc` for C/C++, `rustc` for Rust.
- **Dependencies**: List any libraries or frameworks necessary (rust only).

### Compilation
For a C/C++ example:
```bash
make
```
This will build the executable in bin/filesys
### Execution
```bash
./filesys [FAT32 ISO]
```
This will run the program filesys

## Bugs
- **Bug 1**: This is bug 1.
- **Bug 2**: This is bug 2.
- **Bug 3**: This is bug 3.

## Extra Credit
N/A

## Considerations
[Description]
