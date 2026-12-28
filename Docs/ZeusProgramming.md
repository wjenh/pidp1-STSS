# Programming for Zeus

This is version 1.1\
Edit date 28-Dec-2026\
Add updated PASS instructions.

A program for Zeus is an ordinary PDP-1 program that uses the STSS system's calls in place of the device IOTs.
It can be written under Zeus in PASS, the Zeus assembler, or in GOGOL II, a small ALGOL.
It can also be written on the host in am1 or PASS and transferred to the Zeus disk.

This document describes what a program sees, the edit, assemble, and debug cycle, the two languages,
how to add an am1 program from the host, and every system call.

`UsingZeus.md` describes the commands typed here, such as LOAD and START.\
`UsingZeusPrograms.md` describes the editors and RAID, the debugger.\
`UsingZeusHostTools.md` describes `zeusdisk` and `passtape`.

"M39" used below is Stanford Time-Sharing Project Memo 39, the THOR User's Manual, August 1966, cited by page.

Numbers are octal unless the text says decimal.

## The system a program sees

A program has one 4K bank of its own, locations 0 to 7777.
Zeus swaps the bank between core and the drum, other programs run between a program's run slice.
A program does not handle swapping, that is a system function.

The system command LOAD puts a file's block at the locations it was saved from, at most 0 to 7717.
Locations 7720 to 7777 are the program's to use at run time.

START with an address clears AC and IO and starts execution at the address.
START without an address continues a stopped program.

Every IOT is trapped.

An IOT that is one of the calls below is handled by the Zeus kernel.
Any other IOT stops the program with `igl iot`.
A reference to core that is not in what the program can access stops it with `igl mem ref`,
an unused opcode with `igl op`, and `hlt` with `igl halt`.

Zeus then types the user number, AC, the PC, IO, and the instruction, then the console returns to the Interpreter.

The PDP-1D instructions are available, such as `lia`, `lai`, `swp`, `lch`, `dch` and `idc`.\
Program flags 1 to 6 can also be used by the program.

A program ends with the call `thor`, 720117.
The console then is talking to the Interpreter which types its dot prompt.

Put a `jmp` after `thor, START without an address continues at that location.

### The rules in summary

- Start at location 0 where the users of installed programs expect it.
- Use the calls, never a device IOT.
- Type and read the system's six-bit character codes, not ASCII.
- End with `thor` and a `jmp` to where the program should continue or restart from.
- Leave extend mode off unless the program uses core 3, core 5, or core 7.
- With extend mode on, give an indirect pointer its bank, 4xxxx for the program's own 4K bank.

## The character codes

Zeus uses the Philco display's six-bit code for consoles and text files.
The character set uses shift codes like FIODEC does.
A code represents two characters, one in the lower case and one in the upper case.
Code 70 selects upper case for the codes after it and code 72 for lower case.
Letters are in both cases, digits and most signs are in one case.
Space, tab, return, and the call code are the same regardless of the shift state.

A word holds three characters, the first in bits 0-5.
A list of character words is called a stream and the system starts using it in lower case.

Code 77 types nothing, it is used to pad out a stream's last word.

`Hello` and a return are the codes 70 31 72 26 35 35 40 73.
Packed three to a word with 77 to fill the last, they are 703172, 263535 and 407377.

| Code | Lower case | Upper case |
|---|---|---|
| 00 | Space | Space |
| 01 | > | Equivalence |
| 02 | ] | @ICE |
| 03 | / | @CTS |
| 04 | @GEQ | Double arrow |
| 05 | [ | @ICT |
| 06 | : | } |
| 07 | Divide | ^, the up arrow |
| 10 | 0 | @ALP |
| 11 | 1 | @DEL |
| 12 | 2 | @EPS |
| 13 | 3 | @PI |
| 14 | 4 | @LAM |
| 15 | 5 | $ |
| 16 | 6 | @STR |
| 17 | 7 | @LQ |
| 20 | 8 | " |
| 21 | 9 | @RQ |
| 22-53 | a-z, `a` 22, `i` 32, `q` 42, `y` 52 | A-Z |
| 54 | Not equal | Right arrow |
| 55 | ) | @INT |
| 56 | ; | { |
| 57 | *, the times sign | @FAL |
| 60 | = | @NOT |
| 61 | ( | @SCM |
| 62 | - | @TEX |
| 63 | @LEQ | @OR |
| 64 | _, the left arrow | @UN |
| 65 | + | @VBR |
| 66 | < | @AND |
| 67 | , | ? |
| 70 | Selects upper case | The same |
| 71 | Tab | Tab |
| 72 | Selects lower case | The same |
| 73 | Return | Return |
| 74 | The CALL key | The same |
| 75 | . | & |
| 76 | ! | Partial |
| 77 | The backspace key from a keyboard, nothing when typed | The same |

The names that begin with `@` are the ones a teletype types and prints for the special characters.
`UsingZeus.md` lists them with their meanings.

## Writing a program in Zeus

The cycle has five steps and each uses one installed program or command.

1. Write the source with ATE at a teletype or with TVEDIT at a display console.
2. Assemble it with PASS or compile it with GOGOL.
3. Load the binary with LOAD.
4. Run it with START 0.
5. Debug it with RAID5.

This PASS program types `hello` and stops:

```pass
BEGIN
< Types hello and a return, then stops.
SETTOP 777
ORG 0
GO: LAW MSG
DAC PTR
NEXT: LIO I PTR
TYPE
IDX PTR
SAS [MEND]
JMP NEXT
THOR
JMP GO
PTR: 0
MSG: 31, 26, 35, 35, 40, 73
MEND: 0
END
```

TYPE types the character in the low six bits of IO.
The message has one character to a word so the loop needs no unpacking logic.

`[MEND]` is a literal, a word that holds the address of MEND.
Literals extend down from the address SETTOP gives.
Without SETTOP they start at 7717, where RAID5 writes over them when it loads symbols.
A program to be debugged needs a SETTOP below 5000.

THOR stops the program and `JMP GO` runs it again when START is typed.

### Typing the text

The teletype console first needs DUPLEX so that what is typed to a program also shows on it.
By default, there is no echo of what is typed.
The READ display echos automatically.

ATE creates the file when it is given just a name.

```zeus
.ATE
.START 0
FILE?HELLOP
1 is the magic number
*I
BEGIN
< Types hello and a return, then stops.
SETTOP 777
ORG 0
GO: LAW MSG
DAC PTR
NEXT: LIO I PTR
TYPE
IDX PTR
SAS [MEND]
JMP NEXT
THOR
JMP GO
PTR: 0
MSG: 31, 26, 35, 35, 40, 73
MEND: 0
END
.
```

`I` inserts lines until a line that has only a period is typed.
The next commands find the message and add an exclamation mark, code 76, before the return.

```zeus
*1U
END
*G1
*3P
BEGIN
< Types hello and a return, then stops.
SETTOP 777
*SMSG:S
MSG: 31, 26, 35, 35, 40, 73
*C40, 73C40, 76, 73C
MSG: 31, 26, 35, 35, 40, 76, 73
*F
DONE
```

`F` finishes the edit.
A text file without `F` can lose its last changes.

### Assembling, loading and running

PASS writes a table of symbols when internal file 3 is open.
RAID uses the table, so make a file for it first.

```zeus
.CREATE SYMBOLS
2 is the magic number
.OPEN 3 2 SYMBOLS
.PASS
.START 0
SOURCE?1 HELLOP
BINARY?HELLOB
3 is the magic number
DONE
```

PASS creates the binary's file and types its magic number.
Load the binary by its number and name and start it.

```zeus
.LOAD 3 HELLOB
.START 0
hello!

.START
hello!
```

START without an address continues at `JMP GO`.

### Debugging

RAID5 loads RAID above the program and starts it.
The program's binary stays in core below 5000.
Open the symbols on internal file 3, then type `$T` to load them.

```zeus
.OPEN 3 2 SYMBOLS
.RAID5

000000 000000 000000
0/ 700012 LAW 12 $TGO/ 700012 LAW 12 MSG/ 000031 $D 25. NEXT$BGO$G
000012 000000 000002
NEXT/ 230011 LIO I PTR $S
000012 000031 000003
NEXT+1/ 721214 IOT 1214 $Sh
000012 000031 000004
NEXT+2/ 440011 IDX PTR 5000$B$Gello!
```

`GO/` opens a location and RAID types its contents in octal and as an instruction.
`NEXT$B` sets a break, `GO$G` runs to it and `$S` steps one instruction.
At a break or a step RAID types AC, IO and the PS, then opens the next instruction.
Type the CALL key and `S` to leave RAID.

`UsingZeusPrograms.md` lists every RAID command.

### An error

This program was given a `JMP` to a name that is not defined.

```zeus
.PASS
.START 0
SOURCE?1 HELLOP
BINARY?3 HELLOB
UDS 1 11 NXET
NO BINARY
```

PASS types a code, the page, the line and the name.
It continues to the end of the text so one run finds every error.
A binary with an error is refused by LOAD.

## PASS

PASS is a one-pass assembler and its language is that defined in M39 p151-157.
It also has the macros, REPEAT, INTEGER and ARRAY that PASS 1966 adds.

Type `PASS` and `START 0`.\
It asks `SOURCE?` for the source file and `BINARY?` for the file to write.
Answer each with a magic number and a name.
At `BINARY?` a name alone creates a new file.

### Statements

A statement ends at a return, a semicolon or a comma.\
Spaces and tabs separate words.\
Letters are in either case.\
The program is one block and the END of its first BEGIN ends the program.\
Blocks can be nested inside the program block.\
A statement can follow BEGIN on the same line.

| Form | What it does |
|---|---|
| name: | Defines a label, the location's value. Multiple can begin a statement |
| ^name: | Defines a label that is also seen outside its block, a global |
| name = expression | Defines a name. The same name can be defined again |
| name _ expression | Does the same as `=` |
| name _ {a, b} @LEQ text @GEQ | Defines a macro |
| expression | Puts a word at the location and advances the program counter |
| < text | Makes the rest of the line a comment |
| comment text ; | Makes the text to the next semicolon a comment |

| Word | What it does |
|---|---|
| BEGIN, END | Open and close a block. A name defined in a block is local to it |
| GLOBAL a, b | Gives the names to the enclosing block |
| ORG expression | Sets the location |
| SETTOP expression | Sets the storage pointer, it starts at 7717 |
| DECIMAL, OCTAL | Set the radix for numbers, initially octal |
| INTEGER a, b | Reserves a word for each name at the storage pointer. `^` before a name makes it a global |
| ARRAY a, b(n) | Reserves n words for each name at the storage pointer. The name is the lowest address |
| REPEAT n, text | Assembles the text n times |
| SYMSET n, m | Does nothing. Old programs use it |
| EXPUNGE | Leaves the block's names out of the symbols file |

### Names, numbers and expressions

- A name has letters, digits, and periods with a letter in its first six characters.
  Only the first six characters count, the rest are ignored.
- A period by itself is the current location.
- `$O`, `$D` or `$B` before a number makes it octal, decimal, or binary, as in `$D100`.
- `I` is the indirect bit, 10000.
- Two terms with no operator between them are added, so `LAC I PTR` is the sum of the individual values.
  This is the same (silly) form **macro** uses.
- `*` multiplies and `/` divides.
  They have higher precedence than `+` and `-` and are done first.
- `@AND` and `@OR` are done last, from left to right.
- A unary `-` gives the complement.
- Parentheses group.
- `[expression]` is a literal.
  Its value is stored at the storage pointer which then moves down and the literal's value is the word's address.
  The `]` can be left out at the end of a statement.
- `"` and three characters is a number, the codes of the three characters.
  It has no shift codes.
- `@TEX name` is a variable.
  It uses a word at the storage pointer when the block has not defined the name.

A name can be used before it is defined, added, or removed in a word or a literal.
The value must be known when PASS reaches it in a definition, in an argument of ORG or SETTOP, and in the operands of `*`, `/`, `@AND` and `@OR`.

PASS knows the PDP-1's instruction names and PDP-1D additions and the name of each call an ordinary program can give.
These names cannot be given a different value.
They include `read`, `rskp`, `type`, `thor`, `open`, `disk`, `ddsm`, `bktr`, and the other calls below, including
`cks`, `esm`, `lsm` and `cbs`.

### Storage

INTEGER and ARRAY reserve words from the storage pointer down, as `@TEX` does.

```pass
INTEGER COUNT, ^TOTAL
ARRAY XTAB, YTAB(100), NAME(5)
```

XTAB and YTAB each have 100 words, because a size applies to every name before it that has none.
If there is no size, it is one word.

One INTEGER can have ten names.
An ARRAY can have ten names before a size.

### Macros

A macro is a name, _, and text, with braces defining its parameters.
PASS assembles the text wherever the name is used with braces after it.\
This sample defines two macros, OUT and DIGIT, then uses them.

```pass
BEGIN
< Types 1966 and a return, then stops.
SETTOP 777
OUT _ {C} @LEQ LIO [C]; TYPE @GEQ
DIGIT _ {N} @LEQ OUT{N+10} @GEQ
ORG 0
GO: DIGIT{1}
DIGIT{$D9}
REPEAT 2, DIGIT{6}
OUT{73}
THOR
JMP GO
END
```

OUT has one parameter, C, and its text is two statements.
`OUT{73}` is assembled as `LIO [73]; TYPE`.
DIGIT uses OUT, and adds 10 to its number because the code for the digit 0 is 10.

- `@LEQ` begins the text and `@GEQ` ends it.
  They are the less than or equal and the greater than or equal characters.
- The text can be on several lines and it can use and define other macros.
- A macro with no parameters is defined and used with empty braces, `NAME{}`.
- A parameter is replaced only where it is a complete word.
- `&` joins the words on both sides of it after the parameters are replaced.
  With A given as `X`, `A&1` is the name X1.
- An argument that is not given is empty and an extra one is ignored.
- A comma that is part of an argument must be inside braces or a `"` string.
- A macro belongs to its block and the blocks inside that block can use it without GLOBAL.
- A name defined by the text belongs to the block that uses the macro.

A macro can have 15 parameters and arguments for each use can have 158 total characters.

The text file `3DWORLD`, 503 GUEST, is a program from 1966 that uses macros as well as
REPEAT, ARRAY, and INTEGER.

### REPEAT

`REPEAT n,` assembles the rest of its line n times.
To repeat several lines, put `@LQ` before them and `@RQ` after them.

```pass
N _ 0
REPEAT 10, @LQ
N
N _ N+1
@RQ
```

This makes a table of the numbers 0 to 7.
The text is read again each time and the definitions in it change the value.

The value of n must be known.
When n is 0 or negative the text is skipped, making REPEAT a conditional.
This skips a statement when SMALL is 0.

```pass
REPEAT SMALL, JSP CHECK
```

### The errors

| Code | Meaning |
|---|---|
| CFL | A word past the storage pointer or past 7717, or an array that overwrites the program |
| DTB | A digit not valid for the radix |
| EOF | The source file ends before the program ends |
| ICH | A character out of place or a division by 0 |
| IDF | A definition of something that is not a name |
| IPS | A wrong or missing argument |
| IUS | A name used before its definition when the value must be known |
| MDS | A name defined twice or a permanent name given a different value |
| MLB | A `]` with no `[` |
| MLP | An unmatched left parenthesis |
| MRP | An unmatched right parenthesis |
| SFO | Too many forward references |
| SOV | An expression too complex or a macro or a list past its limit |
| STO | Too many names or blocks or too much macro text |
| UDS | A name used and never defined |

SFO, SOV and STO end the assembly.
The others are typed and assembly continues.
An error in a macro's text shows the line that uses the macro.

### A display program

The text `READDEMO`, file 501 GUEST, is a commented PASS program that draws on a display console.
It shows the calls `skpp`, `skfr`, `bktr`, `sim`, `swm`, `read`, and `page`, and the words
defining the image.
List it with LIST or copy it with TXCOPY and edit the copy.

## GOGOL II

GOGOL II is the ALGOL dialect defined in M39 p133-138.
It is a very limited subset of fill ALGOL.
It has integers and one-dimensional arrays but no real numbers.
The compiler has no built-in command, load it from its file.

```zeus
.LOAD 705 GOGOL
.START 0
SOURCE?610 SQUARES
BINARY?SQUARESB
6 is the magic number
begin comment a table of squares;
integer i;
...
end.

DONE

.LOAD 6 SQUARESB
.START 0

0001 0001
0002 0004
0003 0009
0004 0016
0005 0025
```

The compiler types the source as it reads it so an error message follows the last character read.\
The three dots stand for the rest of the source, following.\
This is the full text of `SQUARES`.

```gogol
begin comment a table of squares;
integer i;
procedure write (n); value n;
begin integer j; array d [1:4];
for j _ 4 step -1 until 1 do
begin d [j] _ n mod 10; n _ n / 10 end;
for j _ 1 step 1 until 4 do out (d [j] + 8)
end;
out ("73);
for i _ 1 step 1 until 5 do begin
write (i); out (0); write (i * i); out ("73) end
end.
```

### A program

A program is one statement and a period and usually a block.
A block is `begin`, its declarations, its statements, and `end`.
A semicolon ends each declaration and separates the statements.
Letters are accepted in either case and only a name's first six characters are used.

| Declaration | What it declares |
|---|---|
| integer a, b | Variables |
| array a [low:high] | An array and its bounds constants. Separate multiple arrays by commas |
| label a, b | The block's labels |
| procedure name (a, b); value a; block | A procedure |

Every variable keeps its value when its block ends and is entered again.
The compiler does not build `external` and gives the error `EXTERNAL NOT BUILT`.

### Statements

| Statement | What it does |
|---|---|
| v _ e | Stores e in the variable v or the array element a [e] |
| begin ... end | Groups multiple statements into one logical statement |
| if e < f then s else t | Tests a relation. The `else` part can be omitted |
| for v _ e step n until f do s | Repeats s. The step is a constant and f is computed again each time |
| go to label | Continues at the label |
| label: s | Names a statement |
| name (e, f) | Calls a procedure. `name ()` calls one without parameters |
| return (e) | Leaves a procedure with a value |
| in (v) | Reads a character from the keyboard into v |
| out (e) | Types the character whose code is the low six bits of e |
| fill a with e, f, g | Stores values in an array from its first element |
| comment text ; | Is ignored |

The relations are `<`, `=` and `>`, with `leq`, `neq`, and `geq` for less or equal, not equal and greater or equal.
A relation is allowed only after `if`.

A parameter named after `value` takes the argument's value.
Any other parameter also returns its last value to an argument that is a variable.
A procedure used in an expression has the value its `return` gave.
Procedures are not recursive.

### Expressions

- `_` is the left arrow.
  It can also be inside an expression.
- `^ n` shifts left n places or right with a negative n.
  The count is a constant.
- `*`, `/` and `mod` come next, then `+` and `-`, then `and` and `or`, which are bitwise operators.
- A number is decimal, and a `"` before it makes it octal, as `"73`.
- `@LQabc@RQ` is a constant of three characters.
- Numbers rate to 131071 and an overflow is not detected.
- A division by 0 stops the program with `igl halt`.

`out (d + 8)` types the digit d, because the code of the digit 0 is 8 in decimal.

### Limits

| Limit | Most |
|---|---|
| Program and data | Locations 0 to 4777 |
| Names | 258 |
| Different constants | 63 |
| Blocks inside blocks | 23 |
| `go to` statements that forward-reference their label | 64 |

A compiled program is a binary that RAID5 can debug.
Open a file on internal file 3 before the compiler is started, the compiler writes the symbols to it.

### The errors

The compiler types `ERROR`, the number, and `NO BINARY`, and stops.
The numbers are decimal.

| Number | Meaning |
|---|---|
| 000 | The source file cannot be read |
| 001 | Missing END |
| 002 | Missing right quote |
| 003 | Statement too complex |
| 005 | A name does not begin with a letter |
| 006 | Duplicate declaration in the same block |
| 007, 010, 014 | Core full |
| 008 | Too many names |
| 009 | An array of no words |
| 011 | Expression too complex |
| 013 | The item before a colon is not a label |
| 015 | Extra END, or no period after the last END |
| 016 | Undeclared name or misspelled word |
| 017 | Missing TO in a go to statement |
| 018, 019 | Missing left, right parenthesis in an input statement |
| 020 | Missing parenthesis in an output statement |
| 021 | Missing semicolon between statements of a block |
| 022 | Missing semicolon between statements |
| 023 | Missing semicolon between declarations |
| 024, 025, 026 | Missing `[`, `:`, `]` in an array declaration |
| 027, 028, 029 | Missing `(`, `)`, semicolon in a procedure declaration |
| 030 | Missing semicolon after a procedure body |
| 031, 032 | Missing relation, THEN in an if statement |
| 033, 034, 035, 036 | Missing left arrow, STEP, UNTIL, DO in a for statement |
| 037 | A statement the compiler does not know |
| 038 | Missing right parenthesis in a procedure call |
| 039 | A number is required |
| 040 | A number too large |
| 041, 043 | Missing `)`, `]` in an expression |
| 042 | Undeclared name |
| 045 | Return statement outside a procedure |
| 046 | Missing parenthesis in a return statement |
| 047, 048 | Undeclared name, missing WITH in a fill statement |
| 049 | A procedure body is not a block |
| 050, 051 | Undefined, improper name in a value part |

## Writing a program in am1

A program can be written on the host in am1 and transferred to the Zeus disk.
Zeus has no am1, so the source stays on the host.
`UsingAM1.md` describes the assembler.

Four files in Zeus's sources give an am1 program what it needs to assemble Zeus programs.

| File | What it gives |
|---|---|
| zeus.ah | The call names, `ZC` and the name, as `ZCTYPE` and `ZCTHOR` |
| zeusdisk.h | The sizes and attributes of files. zeus.ah includes it |
| zeusulib.am1 | Routines that read and type lines and open, read, and write files |
| zeustext.am1 | Routines that read and write text files a character at a time |

An am1 program follows the rules in "The system a program sees" and these:

- The program is in bank 0, locations 0 to 7717.
  `zeusdisk` refuses a rim tape that extends past 7717.
- Location 0 holds a `jmp` to the start location.
  LOAD does not keep the start address of a program.
- `zeusulib.am1` is included after the code and before `constants`.
- `zeustext.am1` is included before the code that uses its names.

### An example

This program types `hello` and stops.

```am1
Hello for Zeus
#include "zeus.ah"

0/
    jmp go

0100/
go,
    jsp zuini
    law msg
    lio [6]
    jda zutyb
done,
    ZCTHOR
    jmp done

msg,                            // "hello" and a return, six characters, three a word
    0312635; 0354073

#define ZULEAN
#include "zeusulib.am1"

    constants
    start go
```

`zuini` prepares the library's reading and typing.
`zutyb` types the stream at the address in AC and IO gives the number of characters including shifts.
`ZULEAN` leaves out the library's routines that open and extend files.

### Putting it on the disk

These shell variables shorten the commands.
`ZEUSSRC` is Zeus's `Src` directory, here with Zeus in `~/zeus`.

```sh
ZEUSSRC=~/zeus/Src
ZD="/opt/pidp1-mods/STSS/zeusdisk -d /opt/pidp1-mods/bin/dsk1301"
IMG=/opt/pidp1-mods/ibm1301m%d
```

Assemble the program giving `hello.rim`.

```sh
/opt/pidp1-mods/bin/am1 -I$ZEUSSRC hello.am1
```

Stop the emulator because it cannot have the disk open while `zeusdisk` changes it.
Put the tape on the disk as the file HELLO with the charge number G100 and magic number 600.

```sh
$ZD put -m 600 $IMG G100 HELLO hello.rim
```

Without `-m` the file gets the lowest free magic number.
`-p` protects the file from being written.
The charge number SYS, which owns the installed programs, is also accepted.
`list` shows the file and its magic number.

```sh
$ZD list $IMG
```

Start the emulator, boot Zeus, and log in.
Any user can run the program by its number and name.

```zeus
.LOAD 600 HELLO
.START 0
hello
```

`put` refuses a name that the charge number already has.
To replace the program, delete it first.

```sh
$ZD delete $IMG G100 HELLO
$ZD put -m 600 $IMG G100 HELLO hello.rim
```

To remove it, just delete it.

```sh
$ZD delete $IMG G100 HELLO
```

### An example that reads a text file

This program counts the lines of the text file open on internal file 1.
It uses `zeustext.am1`, which reads the pages and records of the file and prints one character at a time.

```am1
Lines for Zeus
// Counts the lines of the text file open on internal file 1.
#include "zeus.ah"

0/
    jmp go

0100/
#include "zeustext.am1"

go,
    jsp zuini
    law 1
    dac zuif                    // the internal file to read
    jsp ztopn
    sza                         // skip when it is a text file
    jmp bad
    lio [1]
    jsp ztpag                   // go to the first character of page 1
    sza                         // skip when there is one
    jmp bad
    dzm n
next,
    jsp ztgch
    sad [ZTBAD]                 // skip unless unreadable
    jmp bad
    sad [ZTEND]                 // skip unless EOF
    jmp show
    sad [ZPCR]                  // skip unless a line's end
    idx n
    jmp next

// The count in four digits, by subtracting 1000, 100, 10 and 1.
show,
    law tens
    dac p
    law i 4
    dac k
digit,
    lio [ZPLWS]
    ZCTYPE
    dzm d
again,
    lac n
    sub i p
    spa                         // skip while the count holds more
    jmp put
    dac n
    idx d
    jmp again
put,
    lac d
    add [010]                   // a digit's code is 10 more than the digit
    lia
    ZCTYPE
    idx p
    isp k                       // skip after the fourth digit
    jmp digit
    law mlin
    lio [7]
    jmp quit
bad,
    law mbad
    lio [024]
quit,
    jda zutyb
    ZCTHOR
    jmp go                      // START begins again

n, 0
d, 0
p, 0
k, 0
tens,
    0d1000; 0d100; 0d10; 1

mlin,                           // " lines" and a return, 7 characters
    0003532; 0372644; 0737777
mbad,                           // "No text on file 1" and a return, 20 characters
    0703772; 0400045; 0265145; 0004037; 0002732; 0352600; 0117377

#define ZULEAN
#include "zeusulib.am1"

    constants

ztbuf,                          // the record zeustext.am1 reads and the word that terminates it
    table ZDRWD
    ZTGRD

    start go
```

The user opens the text file before the program is started.

```zeus
.OPEN 1 500 SAMPLE
.LOAD 602 LINES
.START 0
0035 lines

.CLOSE 1
.START 0
No text on file 1
```

Of the installed programs, LIST is the best next example, in `zeuslist.am1`.
It asks questions, reads answers and types a text file.

### The routines in zeusulib.am1

Each name begins with `zu`.
A routine called by `jda` takes an argument in AC.
AC and IO are not preserved unless the table says so.

| Routine | Called by | What it does |
|---|---|---|
| zuini | jsp | Prepares reading and typing. Call it first |
| zurdb | jda | Reads a line through its <return> into the stream at AC, at most IO characters. Returns the count in IO |
| zutyb | jda | Types the stream at AC, IO characters of it |
| zuopn | jda | Opens the file that the stream at AC names, IO characters of it, on the internal file in `zuif`. A name alone creates the file. Returns AC 0 when the file is open |
| zuinf | jsp | Asks about the internal file in `zuif`. Returns its magic number in AC, 0 when no file is open |
| zudrd | jda | Reads record IO into the 260-word buffer at AC. Returns AC 0 when done |
| zudwr | jda | Writes record IO from the buffer at AC. Returns AC 0 when done |
| zuext | jsp | Lengthens the file by a segment. Returns AC 0 when done |
| zuend | jda | Closes the files `zuopn` opened, types the stream at AC, IO characters of it, and stops |

Define these names before the include to change the library.

| Name | What it does |
|---|---|
| ZULEAN | Leaves out zuopn, zuext, and zuend |
| ZUSEMI | Makes a semicolon end a line as a return does |
| ZUNOCALL | Makes zutyb the call code so typing a text file cannot give the Interpreter a command |

### The routines in zeustext.am1

Each name begins with `zt`, and each routine is called by `jsp`.
The program supplies `ztbuf`, a buffer of `ZDRWD` words with a word `ZTGRD` after it.

| Routine | What it does |
|---|---|
| ztopn | Checks that the internal file in `zuif` is a text file. Returns AC 0 when it is, 1 when no file is open, 2 when it is not a text file |
| ztpag | Goes to page IO, from 1. Returns AC 0 when it is there |
| ztgch | Returns the next character in AC, its code plus 100 for upper case. Returns `ZTMRK` for a page mark, `ZTEND` at the end and `ZTBAD` when the file cannot be read |

Define `ZTWRITER` before the include to get the routines that write text on internal file 1 while another is read from internal file 3.
They need `zuext`, so `ZULEAN` must not be defined.
The program then also supplies `ztobf` and `ztodr`, of `ZDRWD` words each, and `ztwln`, of `ZTWLM`+1 words.

| Routine | What it does |
|---|---|
| ztwok | Checks that internal file 1 is open and can be written |
| ztwnw | Begins new text |
| ztwap | Goes to the end of the text to add to it |
| ztput | Writes the character in IO, or a page mark |
| ztwcl | Ends the text |

Each returns AC 0 when done.

### Text files from the host

A PASS or GOGOL file written on the host goes on the disk with `zeusdisk put -t`.
It is then assembled or compiled in Zeus.

```sh
printf 'BEGIN\nORG 0\nTHOR\nEND\n' > stop.txt
$ZD put -t $IMG G100 STOP stop.txt
```

`passtape` assembles a PASS source file on the host for a program that is to be transferred as a binary.
`UsingZeusHostTools.md` describes both tools.

### A command of its own

A program that every user runs can have a command as LIST has.
Add it to the Interpreter's source, `zeusintp.am1`, in three places.

1. In the table `ictab`, add the command's name and the label of its routine, as `ascii "LIST"` and `ilist`.
2. Next to `iuli`, add the file's name and magic number.
3. Next to `ilist`, add the routine.
   A `jmp` to `iut3` loads the program and starts it, and one to `iut1` only loads it.

Then assemble the system tape again and boot it.
The Interpreter's bank has room for only a few more commands.

## The calls

A call is an IOT with a number of its own.
PASS knows each call by its name and am1 knows them by the name with `ZC` before it, from `zeus.ah`.
`esm`, `lsm` and `cbs` are am1's names and the privileged `ttyo` is `ZCPTYO`.
The calls are those from M39 p52-116 except where the text says otherwise.

"Pointer" means that IO holds the 12-bit address of a list of words in the program.
"Skips" means that the next instruction is skipped when the call is done.
A word out of its range makes the call illegal and the program stops with `igl iot`.
AC and IO keep their values unless the table gives a result.

### Running and stopping

| Code | Name | What it does |
|---|---|---|
| 720117 | thor | Stops the program and gives the console to the Interpreter |
| 721517 | spsc | Closes internal file 2 and stops as `thor` does |
| 720017 | qsyn | Ends the program's run slice. It runs again when its turn comes again |
| 720116 | skip | Skips if the program runs under the system |
| 720617 | odin | Does nothing |
| 721714 | user | Returns the program's user number in IO |

### The console

A character in IO is the six-bit code in bits 12-17 with the left button in bit 10 and the right button in bit 11.

| Code | Name | What it does |
|---|---|---|
| 720714 | read | Waits for the next character and returns it in IO. Bits 0-8 give its source, a console's number, 400 plus a program's number or 424 for the Interpreter. A change of case comes first, as code 70 or 72 |
| 730714 | rskp | Reads as `read` does and skips. With no character waiting it does not skip |
| 721214 | type | Types the character in IO |
| 721314 | send | Sends the character in IO to the destination in bits 0-8. 0-23 is a program, 24 the Interpreter and 414-423 a teletype. The permission table must allow it |
| 720414 | gtim | Makes `read` return each character's input time in AC, in milliseconds |
| 720514 | stim | Ends what `gtim` began |

A `read` that waits continues at a delimiter or when the input buffer is full.
A new login makes every character a delimiter.
A line typed by a program that begins with the call code 74 goes to the Interpreter as a command,
up through its <return>.

### Waiting

A program waits when no bit of its "active" word is set through its wait mask.
`stat` returns the active word.
Bits are numbered from 0 at the left.

| Bits | Meaning when 1 |
|---|---|
| 1-3 | Internal file 1, 2 or 3 has no disk request under way |
| 5 | The timer has expired,or none is running |
| 6 | A character waits |
| 7 | A delimiter waits or the input buffer is full |
| 8 | Pseudo sequence break mode is on |
| 9 | The program was started so it runs without waiting |
| 13 | The program is in a pseudo sequence break |
| 14 | A light pen hit waits |

| Code | Name | What it does |
|---|---|---|
| 722014 | stat | Returns the active word in AC and the emulator's `cks` word in IO |
| 722114 | wait | Sets the wait mask from IO and waits until a bit in it is 1. The mask stays until logout. It is 2400 at login |
| 720014 | sndt | Sets the delimiters from the eight words at the pointer, four for the lower case and four for the upper |
| 720114 | ssdt | Selects a standard delimiter table from IO. 0 is every character, 1 is all but letters and digits, and 2 is the Interpreter's |
| 720316 | stmr | Starts the timer for the milliseconds in IO. 0 stops it |

### Pseudo sequence breaks

In this mode a rising bit of the active word breaks into the program.
AC, the PC, and IO go to locations 0, 1 and 2, and the program continues at location 3.

| Code | Name | What it does |
|---|---|---|
| 721716 | ssbm | Sets the break mask from IO in the active word's form |
| 720217 | dbrk | Returns from a break |

`esm`, `lsm` and `cbs`, with their usual instruction codes,
turn the mode on, turn it off, and drop waiting breaks.

### Files

A file's name in a list is four words, three characters to a word, filled out with spaces.
An internal file is 1, 2, or 3.
Records are numbered from 1 and each holds 260 words.

| Code | Name | What it does |
|---|---|---|
| 722414 | open | Opens a file. The pointer is to six words, the internal file, the magic number, and the name |
| 722514 | clos | Closes the internal file in IO |
| 722214 | disk | Starts a transfer and continues. The pointer is to five words, the internal file, the operation, the buffer's address, the first record, and the number of records. Operation 0 seeks, 1 reads, and 2 writes. The buffer is in the program's 4K or in core 5 |
| 732214 | ddsm | Starts a transfer as `disk` does and waits until it is done |
| 721516 | finf | Fills in eight words about the internal file. They are its magic number, name, state, and number of records. The state is 570000 when it can be written, 170000 when it is locked, and 0 when none is open |
| 722416 | make | Creates a file. The pointer is to five words, the first for the magic number that comes back and four for the name. The first is 777777 when the file was refused |
| 722314 | renm | Renames a file. The pointer is to six words, the internal file, its magic number, and the new name |
| 722516 | extn | Adds segments. The pointer is to three words, the internal file, its magic number, and the number of segments, 1 to 10 in decimal. The third is 777777 when they were refused |
| 722616 | redc | Takes segments away |
| 722614 | prot | Protects the file on the internal file in IO. Only its owner can do this |
| 722714 | perm | Takes the protection off. Only its owner can do this |
| 725616 | isfo | Skips when no other user has the file in IO open. Otherwise returns the lowest such user's number in IO. M39 has no such call |

A transfer that cannot be done is dropped and Zeus types a `flushed` message that `UsingZeus.md` describes.
The program continues.

### Time and date

| Code | Name | What it does |
|---|---|---|
| 721514 | time | Returns the minutes since Zeus was started in AC and the milliseconds of the minute in IO |
| 721614 | date | Writes the date in the four words at the pointer, as `24 dec. 2026` |
| 720716 | sdat | Sets the date from four words in the form of `date` |
| 721116 | rdtm | Returns the hour in AC and the minute in IO |
| 721016 | sttm | Sets the time of day from the hour in AC and the minute in IO |

Zeus takes the date and time from the host at each minute so a set value lasts until the next minute.

### The display

These calls are for display consoles.
A console's buffer is core 3, 513 words from 30000 and the program needs extend mode to refer to it.
A reference to core 3, or a `bktr`, puts the console in free mode where the buffer is drawn.
`UsingPhilcoREAD.md` describes the words of an image.

| Code | Name | What it does |
|---|---|---|
| 723114 | free | Shows the program's buffer in place of the page display |
| 723214 | page | Shows the page display |
| 720216 | skpp | Skips in page display mode |
| 730216 | skfr | Skips in free mode |
| 720317 | bktr | Moves a block between the program and the buffer, low addresses first. The pointer is to three words, from, to, and the count as extended addresses. The program begins at 40000 |
| 730317 | btri | Moves a block, high addresses first |
| 720346 | sim | Sets where the image starts from IO, 30000 to 30512 |
| 720046 | swm | Sets the image's length from IO and displays it. The length is at most 512 |
| 725516 | lpen | Returns the word the light pen saw in AC and the buffer's user in IO, with 400000 when the pen's switch was on. AC is 0 when there was no hit. M39 has no such call |

With AC 1 to 4, `sim` and `swm` act on a buffer obtained by `mreq`, in the order obtained, and with any other AC on the program's own buffer.
At a teletype `free`, `page`, `skpp`, `skfr`, `sim`, and `swm` do nothing, and `bktr` and `btri` are illegal.

### More consoles and users

A master program can use the display buffers and files of other users of its charge number, its slaves.
A slave is logged in at a display console.

| Code | Name | What it does |
|---|---|---|
| 724416 | mreq | Gets the buffer of the user in AC, at most four. The user must have the same charge number and be logged in at a display console |
| 724516 | mrel | Releases the user in AC |
| 724716 | slop | Opens a file, as `open` does, for the slave in AC |
| 725016 | slcl | Closes one, as `clos` does |
| 724616 | slrn | Renames one, as `renm` does |
| 725116 | slpr | Protects one, as `prot` does |
| 725216 | slpe | Permits one, as `perm` does |
| 725416 | sldo | Starts a transfer, as `disk` does |
| 735416 | sldd | Makes a transfer, as `ddsm` does |
| 723216 | slve | Makes the console in IO a slave so that its CALL key is an ordinary character |
| 723316 | unsl | Ends that |
| 723516 | sapt | Sets, resets, or reads a bit of the switchboard or permission table. The pointer is to six words, described below |

The six words of `sapt` are 0 to reset, 1 to set, or 2 to read,
then 0 for the switchboard or 1 for the permission table.
Then is 0 for a keyboard or 1 for a program, its number, 0 for an input or 1 for ouput, and its number.
A bit that is read comes back in IO.

### A teletype's character codes

| Code | Name | What it does |
|---|---|---|
| 720016 | wtty | Sends the ASCII character in bits 9-17 of IO to the teletype in bits 4-8. 600 in place of the character sends a mark |
| 723616 | bttc | Sends many. The pointer is to three words, the teletype, an address, and a count. Skips when all are sent |
| 720416 | trck | Returns in IO the milliseconds since the mark was reached on the teletype in IO, -1 while it waits and 0 when none was sent |
| 720516 | rtbs | Returns in IO the free space in the output buffer of the teletype in IO |
| 723716 | ertm | Makes `read` return the ASCII characters of the caller's teletype in IO |
| 724016 | lrtm | Ends that |

### More core and the drum

Core 5 is one 4K bank that a program can share with other users.

| Code | Name | What it does |
|---|---|---|
| 724074 | eem | Turns extend mode on |
| 720074 | lem | Turns extend mode off |
| 724116 | creq | Asks for core 5, 50000 to 57777, and skips when it is given. IO is -0 for the program alone, or a pointer to a list of users, the caller among them, that ends in -0 |
| 724216 | crel | Releases core 5 when IO is -0, or drops the users in the list at the pointer |
| 724316 | cwho | Returns in IO the user who asked for core 5, -0 when it is free |
| 721414 | drum | Makes a drum transfer. The pointer is to three words, the IO values of `dia`, `dwc`, and `dcl`, with the core address in 40000 to 47777. Any track can be read, but only the program's own written |
| 723014 | bare | Reads the disk outside the file system. The pointer is to five words, the module, the track, the record, the address, and the count. Returns IO 0, or 5 when the read failed |

### The paper tape and the typewriter

The reader, the punch, and the console typewriter each belong to one program at a time.

| Code | Name | What it does |
|---|---|---|
| 721617 | rask | Asks for the reader and skips when it is given |
| 722017 | rrel | Releases the reader |
| 720214 | rrdr | Reads 200 frames into the 100 words at the pointer. The first frame of a word is in bits 10-17 and the second in bits 1-8. A tape that ends early leaves zeros |
| 721717 | pask | Asks for the punch and skips when it is given |
| 722117 | prel | Releases the punch |
| 720314 | rpch | Punches 200 frames from the 100 words at the pointer |
| 721216 | atyp | Asks for the typewriter and skips when it is given |
| 721316 | ttyo | Types the typewriter code in IO bits 12-17 |
| 721416 | utyp | Releases the typewriter |

### Symbols

| Code | Name | What it does |
|---|---|---|
| 721317 | rstv | Returns in IO the value of the instruction name in IO, three characters, or 0 |
| 721417 | rvts | Returns in AC the instruction name for the value in IO, and in IO the rest of the value |

### The processor instructions that Zeus executes

| Code | Name | What it does |
|---|---|---|
| 720033 | cks | Returns the processor's status word in IO |
| 720055 | esm | Turns pseudo sequence break mode on |
| 720054 | lsm | Turns it off |
| 720056 | cbs | Drops the waiting breaks |
| 720n07 | dpy | Draws a point on the Type 30 display, n its brightness |
| 722027 | gpl | Draws the left half of a Type 33 character |
| 720027 | gpr | Draws the right half |
| 720026 | gsp | Draws a space |
| 722026 | glf | Sets the character size and spacing |

The Type 30 display is one screen that every program shares.

### The privileged calls

These are illegal for an ordinary program.
The console test word makes one user's programs privileged.

Set the test word switches to 400000 plus the user number that USER types.
A program is then privileged until the switches change.
A privileged program can write all of core, so a mistake in one can crash Zeus.

The first table's calls act for the user in AC, and skip when done.

| Code | Name | What it does |
|---|---|---|
| 721315 | guts | Does `finf` |
| 721415 | scrt | Does `make` |
| 721515 | sext | Does `extn` |
| 721615 | sred | Does `redc` |
| 722215 | skil | Destroys the file that a list of `open`'s form names |
| 722315 | sren | Does `renm` |
| 722415 | sopn | Does `open` |
| 722515 | scls | Does `clos` |
| 722615 | sprt | Does `prot` |
| 722715 | sper | Does `perm` |
| 723415 | rset | Logs the user out |

| Code | Name | What it does |
|---|---|---|
| 720115 | ttyo | Types on the typewriter, whoever holds it |
| 720715 | sppm | Puts the console of the user in IO in page display mode |
| 721015 | sfrm | Puts it in free mode |
| 721115 | scal | Stops the user in IO, and skips |
| 721215 | bdsk | Writes the disk outside the file system with the five words of `bare` |
| 723015 | swit | Changes the switchboard for a user |
| 723115 | etyp | Types the ASCII character in IO |
| 723215 | sslv | Makes a user's console a slave |
| 723315 | srel | Ends that |
| 723515 | cbuf | Empties the input buffer of the user in IO |

The Interpreter and the other parts of Zeus use the rest.

| Code | Name | What it does |
|---|---|---|
| 724021 | wrk | Waits for the Interpreter's next line |
| 724221 | sta | Starts a user |
| 724421 | lgi | Logs a user in |
| 725121 | ice | Orders the file system |
| 725221 | idn | Ends such an order |
| 725421 | cnc | Gives and takes consoles and core 7 |
| 725521 | ifd | Gives a program the file system's answer |
| 720061 | dia | Sets a drum transfer's first address |
| 720062 | dwc | Sets its word count |
| 720063 | dcl | Sets its core address and starts it |
