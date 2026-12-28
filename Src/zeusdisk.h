#ifndef ZEUSDISK_H
#define ZEUSDISK_H

// Zeus's layout of the IBM 1301 disk and the character code its texts are in.
// It gives the reserved areas of cylinder 0, the file control record, the allotment array, the
// account list, the accounting file, a binary's directory, a tape file, the saved worlds and a
// paged text file.
// Included by zeus.ah for the in-core section and the phantoms, and by the host tool zeusdisk.c.
// Every number is octal with a leading 0, so am1 and C read it alike.
// Nothing here may use the syntax of only one of them.
// The layout follows memo 16 of the Stanford Time-Sharing Project (Jan 1964) where it fits.

// The disk as a fresh image of the emulator formats it.
#define ZDMODS 02               // modules
#define ZDCYL 0372              // cylinders a module, 250
#define ZDTKC 050               // tracks a cylinder, 40
#define ZDRTK 05                // records a track
#define ZDRWD 0260              // words a record, 176
#define ZDRCH 01020             // six-bit characters a record, 528

// A segment is five adjacent tracks of a cylinder, eight to a cylinder.
// A segment's number on its module is its cylinder times 8 plus its place in the cylinder.
// Its first track is the number times 5, and its record r, from 1, is record (r-1)%5 + 1 of track
// number*5 + (r-1)/5.
#define ZDSTK 05                // tracks a segment
#define ZDSGC 010               // segments a cylinder
#define ZDSGR 031               // records a segment, 25
#define ZDSGM 03720             // segments a module, 2000

// The reserved areas, in cylinder 0 of module 0.
// Its 200 records are numbered from 0, record n being record n%5 + 1 of track n/5.
#define ZDLB 0                  // the label
#define ZDAL 01                 // the allotment array, module 0's, then module 1's
#define ZDAC 03                 // the account list
#define ZDACN 03                // its records
#define ZDMF 031                // the master file, tracks 5 to 24
#define ZDMFN 0144              // its records, 100
#define ZDAF 0175               // the accounting file, tracks 25 to 39
#define ZDAFN 0113              // its records, 75

// The label's words.
#define ZDLMK 0                 // the mark of a Zeus disk, ZDLMV
#define ZDLMV 0574531
#define ZDLNA 01                // the accounting entries written
#define ZDLDT 02                // the date it was made, as the Chrono-Log clock's IO word
#define ZDLTM 03                // the time, as its AC word

// The allotment array, a record a module.
// A word holds two cylinders, the even one in bits 0-8 and the odd one in bits 9-17.
// A cylinder's segments 0-7 are its first eight bits, 1 when the segment is in use, and every ninth
// bit is a one, as memo 16 has it.
// Cylinders 0 to ZDRSV-1 of module 0 hold the reserved areas and the saved worlds, and are always
// in use.
// Module 0's record has one word more, ZDALM.
// It is how many of the master file's records, from the first, hold every file, a multiple of
// ZDALR, so that the Iceberg's start reads those alone.
// A ZDALM of 0 is not known, and all the records are read.
// ZDALM is never too low, because whoever puts a file past those records raises ZDALM first.
// ZDALM is in this record and not the label because the Iceberg alone writes the arrays while Zeus
// runs, and the Interpreter writes the label.
#define ZDALW 0175              // words a module, 125
#define ZDALM 0175              // module 0's word for the master file's records in use
#define ZDALR 04                // the records it counts by, a power of 2
#define ZDRSV 05

// The account list, in am1's ascii packing, two characters a word, the first in bits 0-8.
// Each account is its name and then its charge number, each a string ending in a 0 character.
// The list ends in a 0 word.
// Names are 1-12 letters and digits.
// Charge numbers are memo 39's, a letter and three decimal digits (M39 p31-32).
// All are in upper case.
// A charge number has room for 6 characters, ZDACCH.
// An account removed under Zeus leaves its place in the list.
// The place is also its saved world's, and the Interpreter keeps a user's place from LOGIN to
// LOGOUT.
// The place's name and charge number are then ZDARM each, the string "-".
// LOGIN never matches that string, since it takes letters and digits alone for a charge number.
// The next account added has the place.
#define ZDNACC 040              // accounts, 32, removed places counted
#define ZDARM 055000            // a removed account's name, and its charge number
#define ZDACNM 014              // a name's characters at most, 12
#define ZDACCH 06               // a charge number's, 6

// The saved worlds.
// Account n of the list, from 0, has segment ZDWSG+n of module 0, in cylinders 1-4.
// A world is a header record and the user's 4K in records 2-25.
#define ZDWSG 010

// The header record of a saved world.
// The PC word is the break's, bit 0 the overflow, bit 1 extend mode, with its bank bits 0.
// LOGIN puts the user bank there.
#define ZDHPC 0                 // the PC word
#define ZDHAC 01                // AC
#define ZDHIO 02                // IO
#define ZDHPF 03                // the program flags, in bits 12-17
#define ZDHWD 04                // the words used, from 0, and 0 for a world never saved
#define ZDHIR 02                // the image's first record

// A binary, memo 39's SAVE block (M39 p38-39).
// Record 1 is its directory.
// The words o1 to o2 follow from record ZDHIR on, in whole records, the last filled out with 0.
// o2 is at most ZDBTOP.
#define ZDBO1 0                 // o1, the block's first address
#define ZDBO2 01                // o2, its last
#define ZDBMK 02                // the mark of a binary's directory, ZDBMV, or 0 while it is written
#define ZDBMV 0624562
#define ZDBTOP 07717            // the last address a block may reach, since memo 39's
                                // Interpreter overwrote the 4K's top 060 words

// A binary's parts, code its program reads into core itself when the code is wanted.
// LOAD reads the block alone.
// Part k, from 1, is a record of the file, filled out with 0.
// It is record ZDPTR+k, in the segment's last track, when the block ends by record ZDPTR.
// A longer block's parts are in the file's second segment, part k its record k and so the file's
// record ZDPLR+k.
// On am1's tape a part is the words of bank k.
// Its first word is its mark, k in bits 2-5 and in bits 6-17 the address of two words of the block.
// There zeusdisk put writes the file's module and the number on the module of part 1's track.
// Part 6 is record 1 of the next track.
// Under Zeus the program PARTS, zeusparts.am1, puts the parts in the file and writes the two words.
#define ZDPTN 05                // parts at most, of a block that ends by record ZDPTR
#define ZDPTR 024               // the records before them
#define ZDPLN 011               // parts at most, of a longer block
#define ZDPLR 031               // the records before them, the first segment

// A tape file, a read-in paper tape's words, which a program writes in place of punching them.
// Record 1 is its directory.
// The tape's words, its loader's among them, follow from record ZDTFR on, ZDRWD a record.
// zeusdisk get writes them as a .rim.
// The directory's words 0 and 1 are 0, so it is never taken for a text's.
// The program writes ZDTMH before the first of the tape's words and ZDTMV after the last, so a file
// left half written is known, and the program may write over it.
#define ZDTMK 02                // the mark, in the word where a binary's directory has its mark
#define ZDTMV 0532716           // a finished tape
#define ZDTMH 0532561           // a tape being written
#define ZDTCT 03                // the tape's words, counted
#define ZDTFR 02                // the record its words start in

// The master file.
// File n, from 1, is file control record (n-1)%2 of the master file's record (n-1)/2, at its word 0
// or ZDFCW.
// A file control record is memo 16's 222 six-bit characters, three a word, character 1 in bits 0-5
// of word 0.
// A field of several characters holding a number holds it in binary.
// Each word offset below names its characters.
#define ZDFCW 0112              // words of a file control record, 74
#define ZDNFIL 0310             // files, 200
#define ZDFNM 0                 // ch 1-12, the name in the system's code without case bits,
                                // filled out with spaces
#define ZDFUS 04                // ch 13-15, ZDFMK, the module and the blocks 1-32
#define ZDFMK 057               // ch 13 of a record in use, as memo 16 has it, 0 when free
#define ZDFNR 05                // ch 16-18, the records
#define ZDFBK 06                // ch 19-114, a word a block, its first segment's number in
                                // bits 0-11 and its segments 1-8 in bits 12-17
#define ZDFMXB 040              // blocks at most, 32
#define ZDFAD 046               // ch 115-120, the last access's date and time words
#define ZDFAT 047
#define ZDFCD 052               // ch 127-132, the creation's date and time words
#define ZDFCT 053
#define ZDFJB 055               // ch 136-138, the creating user's number
#define ZDFJH 0777777           // in ZDFJB, a file the host tool put
#define ZDFCN 056               // ch 139-156, the creator's account name, as ZDFNM
#define ZDFCG 064               // ch 157-162, the owner's charge number, as ZDFNM
#define ZDFPR 066               // ch 163-165, the protection, ZDFPW
                                // ch 166-168, word 067, unused
#define ZDFLH 070               // ch 169-174, the length in words, the high half
#define ZDFLL 071               // and the low half
#define ZDFMG 072               // ch 175-177, the magic number, 1 to ZDMGMX, unique on the disk
#define ZDMGMX 01747            // magic numbers at most, 999, memo 39's three decimal digits
#define ZDFPW 01                // the write lock, so writing and destroying are refused

// The accounting file.
// It has an entry for each console a user held (M39 p32-33).
// One is written at LOGOUT for the console logged in from, with the run time and its minutes.
// One with a run time of 0 is written for each extra console, at RELCON or at LOGOUT.
// There are eleven to a record, and the label's ZDLNA is how many are written.
#define ZDAEW 020               // words of an entry, 16
#define ZDAER 013               // entries a record, 11
#define ZDANM 0                 // the account's name, packed as the account list, 0-filled
#define ZDACG 06                // its charge number, the same
#define ZDAMN 011               // console minutes
#define ZDASC 012               // run time, seconds
#define ZDAMS 013               // and milliseconds
#define ZDADT 014               // the logout's date and time words
#define ZDATM 015
#define ZDAUS 016               // the user's number
#define ZDACO 017               // the console's memo 39 number

// The system's character code, a Philco six-bit code.
// A character held in a word is its code plus ZCUPR for the upper case.
// A stream is three codes a word from the left, in the lower case at its start.
#define ZCUPR 0100
#define ZCNO 0400000            // in a translation table, no character
#define ZPTAB 071
#define ZPCR 073
#define ZPCALL 074              // the call, typed as #
#define ZPSEM 056               // semicolon, which ends an Interpreter's line as the return does
#define ZPLT 066                // < and >, which end it too while a register is open
#define ZPGT 001
#define ZPUPS 070               // in a stream, the upper case from here
#define ZPLWS 072               // the lower case from here
#define ZPNOP 077               // nothing, filling a stream's last word

// A text file is paged (THOR p7-8).
// Record 1 of the file is its page directory.
// The text is in text records chained by forward and backward links, from record ZTFTR.
// A text record holds whole lines as a stream, starting in the lower case and ended by the escape
// and ZTEER, with ZPNOP filling the last word.
// Its tail, behind that end, is its last four words.
// A line is its characters and a carriage return, or a page mark alone, the escape and ZTEPG.
// The escape is the call's code, so a call in the text is two escapes.
#define ZTESC 074               // the escape, ZPCALL
#define ZTEPG 041               // after it, a page mark
#define ZTEER 026               // after it, the record's end
#define ZTLMX 0170              // a line's characters at most, 120, its return not counted
#define ZTRSW 0254              // a text record's room for its stream, in words, 172
#define ZTRUS 0254              // in the tail, the words the stream uses, through its end
#define ZTRLN 0255              // in the tail, its lines
#define ZTRBK 0256              // in the tail, the record before it, 0 for the first
#define ZTRFW 0257              // in the tail, the record after it, 0 for the last
#define ZTRPF 0211              // the words the host tool fills at most, 137, leaving a fifth free
#define ZTFTR 02                // the first text record, where page 1 starts at line 0

// The page directory, record 1 of a text file.
// Page n starts at its record and its line in that record, from 0, at words ZTDPG+2(n-1) and the
// next.
// A page from 2 on starts with its mark.
#define ZTDMK 0                 // the mark of a paged text, ZTDMV
#define ZTDMV 0647470
#define ZTDNP 01                // the pages
#define ZTDNX 02                // the first record never used
#define ZTDFR 03                // the first freed record, chained by ZTRFW, 0 for none
#define ZTDPG 04                // the pages' starts
#define ZTDMXP 0124             // pages at most, 84

#endif
