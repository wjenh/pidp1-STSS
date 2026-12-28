/*
 * zeusdisk is the host tool for the disk of Zeus, Stanford's PDP-1 time-sharing system, as
 * recreated on the emulator.
 * It makes the IBM 1301 module images a Zeus run uses, keeps the account list LOGIN checks, and
 * puts host files on the disk as Zeus files and gets them back.
 *
 * Usage: zeusdisk [-d dsk1301] make [-f] image
 *        zeusdisk [-d dsk1301] account image add name charge
 *        zeusdisk [-d dsk1301] account image remove name
 *        zeusdisk [-d dsk1301] put [-t] [-p] [-m magic] [-r records] image charge name hostfile
 *        zeusdisk [-d dsk1301] get [-w] image charge name hostfile
 *        zeusdisk [-d dsk1301] delete image charge name
 *        zeusdisk [-d dsk1301] list image
 * where:
 * -d dsk1301 - the disk's own tool, which reads and writes every record, by default dsk1301
 *              found on the PATH
 * image      - the module images as ibm1301file names them, with %d for the module number
 * make       - makes fresh images of both modules with the label and the allotment array in
 *              cylinder 0, no accounts and no files.
 *              -f replaces existing images.
 * account    - adds an account, with no saved world, or removes one with its saved world.
 *              A name is 1-12 letters and digits, kept in upper case.
 *              A charge number is memo 39's, a letter and three decimal digits, as G100.
 *              The last account of a charge number that still owns files is not removed.
 *              No account may have the charge number SYS.
 *              The place of an account removed under Zeus goes to the next one added.
 * put        - puts the host file on the disk as the file name, owned by the charge number.
 *              The charge number must be an account's, or SYS, the system's, which no account
 *              may have.
 *              The host file is am1's read-in tape, a .rim or a .bin made with -r.
 *              It becomes memo 39's binary block of one segment.
 *              Record 1 is its directory, the lowest address loaded and the highest, and those
 *              words follow.
 *              A tape reaching past 7717 is refused.
 *              The tape's start is not kept, because memo 39's LOAD does not start a block.
 *              A tape's banks from 1, when bank 0 holds its block, are the block's parts, at most
 *              176 words each, which the program reads itself, as zeusdisk.h says.
 *              A block has at most 5, or 9 when it is longer than 3344 words, and those are in a
 *              second segment.
 *              -t takes the host file as an ASCII text, which becomes a paged text in the
 *              system's code.
 *              -p protects the file, with memo 39's write lock.
 *              -m gives the file that magic number, 1-999 in decimal, which no file may have
 *              already.
 *              Without -m the file has the lowest free.
 *              -r gives a text at least that many records, in decimal.
 *              -s is accepted and does nothing.
 *              Any file may be read by whoever names its magic number.
 *              In a text a form feed at a line's start is a page mark, and a line feed right
 *              after it is dropped.
 *              A last line without its line feed is given one.
 *              A line holds at most 120 characters.
 *              ESC is the call, as at the keyboard.
 *              # has no code, since it is the keyboard's erase (memo 39's table C).
 *              @ and a name of table C's, in either case, gives that special character, as at
 *              the keyboard.
 *              @TEX is there exists, and the other names are @AND, @OR, @PI and the rest.
 *              An @ that names none is refused.
 * get        - writes a file to the host file, - for standard output.
 *              A text comes back as ASCII, with the call as ESC and each page mark a form feed.
 *              A character the teletype prints by its @ name comes back as the ASCII that put
 *              takes for it, or as @ and its name when put takes no ASCII for it.
 *              A binary comes back as its first and last address and then one line for each
 *              word of its block, address and value.
 *              A tape file comes back as a read-in tape, a .rim, which the emulator's reader
 *              takes as it takes am1's.
 *              A file is a text when its record 1 is a page directory, a binary when it is a
 *              binary's directory, and a tape when it is a finished tape's.
 *              Only -w gets any other file.
 *              -w writes every word of every record of any file instead, a line for each,
 *              record, word and value.
 * delete     - removes a file and frees its segments
 * list       - lists the label, the accounts, the files, the free segments and the accounting
 *              file.
 *              A place left by an account removed under Zeus is listed among the accounts.
 *              Each file has its magic number and whether it is a text (PHILCO), a binary (BIN)
 *              or a finished tape (TAPE) by its record 1.
 *              Each accounting entry has its console's memo 39 number.
 *
 * Words, addresses, lengths in words and segment numbers are written in octal, and counts,
 * record numbers and dates in decimal.
 * The layout is zeusdisk.h's, which the Zeus sources share.
 * The tool reads cylinder 0's reserved areas whole, changes them in memory and writes back each
 * record it changed.
 * Every record moves through dsk1301's put and get, one host file of 528 six-bit characters
 * a record, so the image format is known only to dsk1301.
 * A run of Zeus must not have the images open while the tool changes them.
 *
 * Revision history:
 *
 * 12-Dec-2026 Claude initial version
 * 13-Dec-2026 Claude a text is paged, THOR's layout, and the system charge number SYS
 * 14-Dec-2026 Claude the tables of memo 39's table C, ESC the call and # no code
 * 14-Dec-2026 Claude memo 39's magic numbers, and the write lock alone, no shared bit
 * 15-Dec-2026 Claude memo 39's binary block and its directory, and the file type gone
 * 15-Dec-2026 Claude memo 39's charge number, and an accounting entry's console
 * 22-Dec-2026 Claude the master file's records in use, kept with module 0's allotment array
 * 23-Dec-2026 Claude the place of an account removed under Zeus, shown and used again
 * 23-Dec-2026 Claude a binary's parts, from a tape's further banks
 * 24-Dec-2026 Claude the comments cleaned for release
 * 26-Dec-2026 Claude a tape file, laid out in zeusdisk.h, which get writes as a .rim
 * 27-Dec-2026 Claude the parts of a block longer than 3344 words, in a second segment
 * 27-Dec-2026 Claude the names LEQ and GEQ
 */
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "zeusdisk.h"

#define WORDMASK 0777777
#define PATHMAX 4096
#define FCRPERREC (ZDRWD / ZDFCW)       // file control records a master file record
#define FILEMAXSEG (ZDFMXB * ZDSGC)     // segments a file may have
#define IMAGEWORDS 010000               // a user's 4K
#define BINRECS ZDSGR                   // a binary file is one segment
#define LONGRECS (ZDPLR + ZDSGR)        // and two when a long block has parts
#define TEXTFILL 0777777                // a text's records never used, all ZPNOP
#define SYSCHARGE "SYS"                 // the system's charge number, which no account has
#define GONE "-"                        // a removed account's name and charge number (ZDARM)
#define TMARK 0200                      // a page mark among a text's characters
#define LINECODES ((2 * ZTLMX) + 2)     // a line's codes at most, a code before each character,
                                        // and the return
#define TAPEBANKS 020                   // banks a tape may load
#define OPMASK 0760000
#define OPDIO 0320000
#define OPJMP 0600000
#define TAPEEND 0400000                 // the loader's last word, with the start
#define TAPESTOP 0200000                // and with this bit, a stop and no start
#define EIGHTHHOLE 0200                 // punched in every line of a read-in tape's words
#define BLANKLINES 120                  // lines of blank tape at each end, a foot

typedef uint32_t Word;

// An account of the list, its name and charge number in upper case.
typedef struct
{
    char name[ZDACNM + 1];
    char charge[ZDACCH + 1];
} Account;

// A Zeus disk as a command sees it.
// diskOpen reads cylinder 0's reserved areas into it whole, and a command writes back each record
// it changes.
typedef struct
{
    const char *patternP;       // the images, %d for the module number
    const char *toolP;          // dsk1301
    char tmpPath[PATHMAX];      // the host file a record passes through, "" when none
    Word label[ZDRWD];
    Word allot[ZDMODS][ZDRWD];
    Account acct[ZDNACC];
    int nAcct;
    Word master[ZDMFN][ZDRWD];
} Disk;

// Where a file's records are, its module and its blocks of adjacent segments.
typedef struct
{
    int module;
    int nBlock;
    int first[ZDFMXB];          // a block's first segment's number on the module
    int count[ZDFMXB];          // its segments, 1-8
} Extent;

// The words of one bank of a tape.
typedef struct
{
    Word words[IMAGEWORDS];
    int low;                    // the lowest address loaded, IMAGEWORDS when none
    int used;                   // the highest plus one, 0 when none
} BankImage;

// ASCII to the system's code, a copy of the in-core section's table zatp in zeuschars.am1, which
// names each entry's character.
// ESC is the call, which a text holds as ZTESC twice.
// # has no code (memo 39's table C).
static const Word asciiToSys[0200] =
{
    0400000, 0400000, 0400000, 0400000, 0400000, 0400000, 0400000, 0400000,    // 000-007
    0400000, 0000071, 0000073, 0400000, 0400000, 0000073, 0400000, 0400000,    // 010-017
    0400000, 0400000, 0400000, 0400000, 0400000, 0400000, 0400000, 0400000,    // 020-027
    0400000, 0400000, 0400000, 0000074, 0400000, 0400000, 0400000, 0400000,    // 030-037
    0000000, 0000076, 0000120, 0400000, 0000115, 0400000, 0000175, 0000121,    // 040-047
    0000061, 0000055, 0000057, 0000065, 0000067, 0000062, 0000075, 0000003,    // 050-057
    0000010, 0000011, 0000012, 0000013, 0000014, 0000015, 0000016, 0000017,    // 060-067
    0000020, 0000021, 0000006, 0000056, 0000066, 0000060, 0000001, 0000167,    // 070-077
    0400000, 0000122, 0000123, 0000124, 0000125, 0000126, 0000127, 0000130,    // 100-107
    0000131, 0000132, 0000133, 0000134, 0000135, 0000136, 0000137, 0000140,    // 110-117
    0000141, 0000142, 0000143, 0000144, 0000145, 0000146, 0000147, 0000150,    // 120-127
    0000151, 0000152, 0000153, 0000005, 0400000, 0000002, 0000107, 0000064,    // 130-137
    0400000, 0000022, 0000023, 0000024, 0000025, 0000026, 0000027, 0000030,    // 140-147
    0000031, 0000032, 0000033, 0000034, 0000035, 0000036, 0000037, 0000040,    // 150-157
    0000041, 0000042, 0000043, 0000044, 0000045, 0000046, 0000047, 0000050,    // 160-167
    0000051, 0000052, 0000053, 0000156, 0000165, 0000106, 0000161, 0400000,    // 170-177
};

// The system's code, with its case bit, to ASCII, the in-core section's table zpta.
// A code with no ASCII here, which the teletype prints by its @ name, is written as the ASCII
// asciiToSys gives it (codeToAscii).
static const Word sysToAscii[0200] =
{
    0000040, 0000076, 0000135, 0000057, 0400000, 0000133, 0000072, 0400000,    // 000-007
    0000060, 0000061, 0000062, 0000063, 0000064, 0000065, 0000066, 0000067,    // 010-017
    0000070, 0000071, 0000141, 0000142, 0000143, 0000144, 0000145, 0000146,    // 020-027
    0000147, 0000150, 0000151, 0000152, 0000153, 0000154, 0000155, 0000156,    // 030-037
    0000157, 0000160, 0000161, 0000162, 0000163, 0000164, 0000165, 0000166,    // 040-047
    0000167, 0000170, 0000171, 0000172, 0400000, 0000051, 0000073, 0000052,    // 050-057
    0000075, 0000050, 0000055, 0400000, 0000137, 0000053, 0000074, 0000054,    // 060-067
    0400000, 0000011, 0400000, 0000012, 0000043, 0000056, 0000041, 0400000,    // 070-077
    0000040, 0400000, 0400000, 0400000, 0400000, 0400000, 0000175, 0000136,    // 100-107
    0400000, 0400000, 0400000, 0400000, 0400000, 0000044, 0400000, 0400000,    // 110-117
    0000042, 0400000, 0000101, 0000102, 0000103, 0000104, 0000105, 0000106,    // 120-127
    0000107, 0000110, 0000111, 0000112, 0000113, 0000114, 0000115, 0000116,    // 130-137
    0000117, 0000120, 0000121, 0000122, 0000123, 0000124, 0000125, 0000126,    // 140-147
    0000127, 0000130, 0000131, 0000132, 0400000, 0400000, 0000173, 0400000,    // 150-157
    0400000, 0400000, 0400000, 0400000, 0400000, 0400000, 0400000, 0000077,    // 160-167
    0400000, 0000011, 0400000, 0000012, 0000043, 0000046, 0400000, 0400000,    // 170-177
};

// The special characters' names, a copy of table C's zpnm in zeuschars.am1 (M39 p176).
// An @ and a name gives its character, with its case bit, at the keyboard and in a text put.
// The first entry a name matches is taken, and a code's entry is the first that has it.
// LEQ and GEQ, less than or equal and greater than or equal, are not in table C.
static const struct
{
    const char *nameP;
    Word code;
} specialNames[] =
{
    { "EPS", 0112 }, { "ALP", 0110 }, { "DEL", 0111 }, { "PI", 0113 }, { "LAM", 0114 },
    { "STR", 0116 }, { "LQ", 0117 }, { "RQ", 0121 }, { "VBR", 0165 }, { "TEX", 0162 },
    { "FAL", 0157 }, { "CTS", 0103 }, { "UN", 0164 }, { "SCM", 0161 }, { "AND", 0166 },
    { "OR", 0163 }, { "NOT", 0160 }, { "ICT", 0105 }, { "ICE", 0102 }, { "INT", 0155 },
    { "LEQ", 0063 }, { "GEQ", 0004 },
};

static const char *monthNames[] =
{
    "???", "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};

static void usage(void);
static bool checkPattern(const char *patP);
static bool runArgv(char **argv);
static bool runTool(const Disk *dP, const char *opP, int module, int track, int rec);
static bool readRecord(Disk *dP, int module, int track, int rec, Word *wP);
static bool writeRecord(Disk *dP, int module, int track, int rec, const Word *wP);
static bool readArea(Disk *dP, int n, Word *wP);
static bool writeArea(Disk *dP, int n, const Word *wP);
static bool readSegRecord(Disk *dP, int module, int seg, int rec, Word *wP);
static bool writeSegRecord(Disk *dP, int module, int seg, int rec, const Word *wP);
static bool diskInit(Disk *dP, const char *patternP, const char *toolP);
static void diskDone(Disk *dP);
static bool diskOpen(Disk *dP, const char *patternP, const char *toolP);
static int unpackString(const Word *wP, int nWords, int at, char *outP, int max);
static int packString(Word *wP, int at, const char *sP);
static bool unpackAccounts(Disk *dP, const Word *wP);
static bool writeAccounts(Disk *dP);
static int findAccount(const Disk *dP, const char *nameP);
static int chargeAccount(const Disk *dP, const char *chargeP);
static int liveAccounts(const Disk *dP);
static bool upperName(const char *inP, char *outP, int max, const char *whatP);
static bool memo39Charge(const char *chargeP);
static void putSixName(Word *wP, int nWords, const char *nameP);
static void getSixName(const Word *wP, int nWords, char *outP);
static Word *fcrP(Disk *dP, int fileNo);
static int findFile(Disk *dP, const char *chargeP, const char *nameP);
static int freeFile(Disk *dP);
static int magicFile(Disk *dP, int magic);
static int freeMagic(Disk *dP);
static void fcrExtent(const Word *fP, Extent *eP);
static bool writeFcr(Disk *dP, int fileNo);
static bool countRecord(Disk *dP, int fileNo);
static bool fileRecord(const Extent *eP, int rec, int *segP, int *segRecP);
static bool segInUse(const Disk *dP, int module, int seg);
static void segMark(Disk *dP, int module, int seg, bool used);
static void allotFresh(Disk *dP);
static int freeSegs(const Disk *dP, int module);
static bool allotExtent(Disk *dP, int nSeg, Extent *eP);
static int findRun(const Disk *dP, int module, int want);
static void freeExtent(Disk *dP, const Extent *eP);
static bool writeAllot(Disk *dP, int module);
static void hostClock(Word *dateP, Word *timeP);
static void fmtDate(Word date, Word time, char *bufP);
static bool readTape(const char *pathP, BankImage *banksP, int *blockP);
static bool putParts(const char *pathP, const BankImage *banksP, Word *dataP, long blockRecs,
    int *placeP);
static void placeParts(const Extent *eP, Word *dataP, int place, bool isLong);
static bool caseless(Word code);
static Word codeToAscii(Word code);
static Word readSpecialName(FILE *fP);
static const char *specialName(Word code);
static void putCode(Word *wP, long n, Word code);
static Word *readHostText(const char *pathP, long *nP);
static int lineCodes(const Word *chP, long n, Word *upperP, Word *codesP);
static bool endRecord(Word *recP, const Word *codesP, int nCodes, int nLines, int back);
static Word *layoutText(const Word *chP, long n, long *nRecsP);
static bool getText(Disk *dP, const Extent *eP, FILE *outfP);
static bool putTape(const Word *wP, long nWords, FILE *outfP);
static long extentRecords(const Extent *eP);
static bool writeFileData(Disk *dP, const Extent *eP, const Word *dataP, long nWords, Word fill);
static Word *readFileData(Disk *dP, const Extent *eP, long nRecs);
static bool copyWorld(Disk *dP, int from, int to);
static int cmdMake(Disk *dP, int argc, char **argv);
static int cmdAccount(Disk *dP, int argc, char **argv);
static int cmdPut(Disk *dP, int argc, char **argv);
static int cmdGet(Disk *dP, int argc, char **argv);
static int cmdDelete(Disk *dP, int argc, char **argv);
static int cmdList(Disk *dP, int argc, char **argv);

// Returns 0 on success, 1 on any failure, 2 for a usage error.
int
main(int argc, char **argv)
{
Disk *dP;
const char *toolP;
int rslt;

    toolP = "dsk1301";
    if( (argc > 2) && (strcmp(argv[1], "-d") == 0) )
    {
        toolP = argv[2];
        argc -= 2;
        argv += 2;
    }
    if( argc < 2 )
    {
        usage();
        return(2);
    }

    // The disk is large, so it lives on the heap.
    if( !(dP = calloc(1, sizeof(Disk))) )
    {
        fprintf(stderr, "zeusdisk: out of memory\n");
        return(1);
    }
    dP->toolP = toolP;

    if( strcmp(argv[1], "make") == 0 )
    {
        rslt = cmdMake(dP, argc - 1, argv + 1);
    }
    else if( strcmp(argv[1], "account") == 0 )
    {
        rslt = cmdAccount(dP, argc - 1, argv + 1);
    }
    else if( strcmp(argv[1], "put") == 0 )
    {
        rslt = cmdPut(dP, argc - 1, argv + 1);
    }
    else if( strcmp(argv[1], "get") == 0 )
    {
        rslt = cmdGet(dP, argc - 1, argv + 1);
    }
    else if( strcmp(argv[1], "delete") == 0 )
    {
        rslt = cmdDelete(dP, argc - 1, argv + 1);
    }
    else if( strcmp(argv[1], "list") == 0 )
    {
        rslt = cmdList(dP, argc - 1, argv + 1);
    }
    else
    {
        usage();
        rslt = 2;
    }

    diskDone(dP);
    free(dP);
    return(rslt);
}

// Prints the usage summary to stderr.
static void
usage(void)
{
    fprintf(stderr,
        "usage:\n"
        "  zeusdisk [-d dsk1301] make [-f] image\n"
        "  zeusdisk [-d dsk1301] account image add name charge\n"
        "  zeusdisk [-d dsk1301] account image remove name\n"
        "  zeusdisk [-d dsk1301] put [-t] [-p] [-m magic] [-r records] image charge name hostfile\n"
        "  zeusdisk [-d dsk1301] get [-w] image charge name hostfile\n"
        "  zeusdisk [-d dsk1301] delete image charge name\n"
        "  zeusdisk [-d dsk1301] list image\n"
        "The image names the module images as ibm1301file does, with %%d for the module.\n"
        "make makes fresh images with no accounts and no files. -f replaces existing images.\n"
        "account adds an account or removes one with its saved world.\n"
        "Names are 1-12 letters and digits. A charge number is a letter and three decimal\n"
        "digits, as G100.\n"
        "put puts am1's read-in tape as memo 39's binary block, at most to 7717, with banks\n"
        "1-9 as parts its program reads itself, or with -t an ASCII text, paged at each form\n"
        "feed, where @ and a name of table C's, as @TEX, gives that special character.\n"
        "-p protects the file, -m gives its magic number, 1-999, else the lowest free, -r\n"
        "gives a text at least that many records.\n"
        "-s does nothing.\n"
        "The charge number SYS, the system's, needs no account.\n"
        "get writes a file back, - for standard output, and -w writes every word. A file\n"
        "is a text, a binary or a tape by its record 1, and a tape is written as a .rim.\n"
        "delete removes a file, and list lists the disk.\n");
}

// Returns true when the image pattern holds one %d and no other conversion, with a message
// when it does not.
static bool
checkPattern(const char *patP)
{
const char *pP;
int count;

    count = 0;
    for( pP = patP; *pP; ++pP )
    {
        if( *pP != '%' )
        {
            continue;
        }
        if( pP[1] != 'd' )
        {
            break;
        }
        ++count;
        ++pP;
    }
    if( (*pP != '\0') || (count != 1) )
    {
        fprintf(stderr, "zeusdisk: the image '%s' must hold %%d once, for the module\n", patP);
        return(false);
    }
    return(true);
}

// Runs a program with its arguments, with no shell between, and waits for it.
// Returns true when it exited with status 0.
static bool
runArgv(char **argv)
{
pid_t pid;
int status;

    fflush(stdout);
    if( (pid = fork()) < 0 )
    {
        perror("zeusdisk: fork");
        return(false);
    }
    if( pid == 0 )
    {
        execvp(argv[0], argv);
        fprintf(stderr, "zeusdisk: cannot run %s\n", argv[0]);
        _exit(127);
    }
    if( waitpid(pid, &status, 0) < 0 )
    {
        perror("zeusdisk: waitpid");
        return(false);
    }
    return(WIFEXITED(status) && (WEXITSTATUS(status) == 0));
}

// Runs dsk1301 put or get on one record, through the disk's temporary host file.
// Returns true when dsk1301 succeeded.
// dsk1301 reports its own failures.
static bool
runTool(const Disk *dP, const char *opP, int module, int track, int rec)
{
char path[PATHMAX];
char trackArg[16];
char recArg[16];
char *argv[7];

    snprintf(path, sizeof(path), dP->patternP, module);
    snprintf(trackArg, sizeof(trackArg), "%d", track);
    snprintf(recArg, sizeof(recArg), "%d", rec);
    argv[0] = (char *)dP->toolP;
    argv[1] = (char *)opP;
    argv[2] = path;
    argv[3] = trackArg;
    argv[4] = recArg;
    argv[5] = (char *)dP->tmpPath;
    argv[6] = NULL;
    if( !runArgv(argv) )
    {
        fprintf(stderr, "zeusdisk: %s %s of module %d track %d record %d failed\n",
            dP->toolP, opP, module, track, rec);
        return(false);
    }
    return(true);
}

// Reads a record, each word from three six-bit characters, the first in bits 0-5.
// Returns false, with a message, when it cannot be read.
static bool
readRecord(Disk *dP, int module, int track, int rec, Word *wP)
{
unsigned char chars[ZDRCH];
FILE *fP;
size_t n;
int i;

    if( !runTool(dP, "get", module, track, rec) )
    {
        return(false);
    }
    if( !(fP = fopen(dP->tmpPath, "rb")) )
    {
        perror("zeusdisk: the temporary file");
        return(false);
    }
    n = fread(chars, 1, sizeof(chars), fP);
    fclose(fP);
    if( n != sizeof(chars) )
    {
        fprintf(stderr, "zeusdisk: module %d track %d record %d is not %d characters\n",
            module, track, rec, ZDRCH);
        return(false);
    }
    for( i = 0; i < ZDRWD; ++i )
    {
        wP[i] = (((chars[3 * i] & 077) << 12) | ((chars[(3 * i) + 1] & 077) << 6)
            | (chars[(3 * i) + 2] & 077));
    }
    return(true);
}

// Writes a record, each word as three six-bit characters.
// Returns false, with a message, when it cannot be written.
static bool
writeRecord(Disk *dP, int module, int track, int rec, const Word *wP)
{
unsigned char chars[ZDRCH];
FILE *fP;
int i;

    for( i = 0; i < ZDRWD; ++i )
    {
        chars[3 * i] = ((wP[i] >> 12) & 077);
        chars[(3 * i) + 1] = ((wP[i] >> 6) & 077);
        chars[(3 * i) + 2] = (wP[i] & 077);
    }
    if( !(fP = fopen(dP->tmpPath, "wb")) )
    {
        perror("zeusdisk: the temporary file");
        return(false);
    }
    if( (fwrite(chars, 1, sizeof(chars), fP) != sizeof(chars)) | (fclose(fP) != 0) )
    {
        perror("zeusdisk: the temporary file");
        return(false);
    }
    return(runTool(dP, "put", module, track, rec));
}

// Reads record n, from 0, of cylinder 0 of module 0, where the reserved areas are.
static bool
readArea(Disk *dP, int n, Word *wP)
{
    return(readRecord(dP, 0, (n / ZDRTK), ((n % ZDRTK) + 1), wP));
}

// Writes record n, from 0, of cylinder 0 of module 0.
static bool
writeArea(Disk *dP, int n, const Word *wP)
{
    return(writeRecord(dP, 0, (n / ZDRTK), ((n % ZDRTK) + 1), wP));
}

// Reads record rec, from 1, of a segment.
static bool
readSegRecord(Disk *dP, int module, int seg, int rec, Word *wP)
{
    return(readRecord(dP, module, ((seg * ZDSTK) + ((rec - 1) / ZDRTK)),
        (((rec - 1) % ZDRTK) + 1), wP));
}

// Writes record rec, from 1, of a segment.
static bool
writeSegRecord(Disk *dP, int module, int seg, int rec, const Word *wP)
{
    return(writeRecord(dP, module, ((seg * ZDSTK) + ((rec - 1) / ZDRTK)),
        (((rec - 1) % ZDRTK) + 1), wP));
}

// Names the images and makes the temporary host file records pass through.
// Returns false, with a message, when the pattern is wrong or the file cannot be made.
static bool
diskInit(Disk *dP, const char *patternP, const char *toolP)
{
const char *dirP;
int fd;

    dP->patternP = patternP;
    dP->toolP = toolP;
    if( !checkPattern(patternP) )
    {
        return(false);
    }
    if( !(dirP = getenv("TMPDIR")) || !*dirP )
    {
        dirP = "/tmp";
    }
    snprintf(dP->tmpPath, sizeof(dP->tmpPath), "%s/zeusdiskXXXXXX", dirP);
    if( (fd = mkstemp(dP->tmpPath)) < 0 )
    {
        perror("zeusdisk: mkstemp");
        dP->tmpPath[0] = '\0';
        return(false);
    }
    close(fd);
    return(true);
}

// Removes the temporary host file.
static void
diskDone(Disk *dP)
{
    if( dP->tmpPath[0] )
    {
        unlink(dP->tmpPath);
        dP->tmpPath[0] = '\0';
    }
}

// Reads cylinder 0's reserved areas, the label, the allotment arrays, the account list and the
// master file.
// Returns false, with a message, when the disk is not a Zeus disk or cannot be read.
static bool
diskOpen(Disk *dP, const char *patternP, const char *toolP)
{
Word accts[ZDACN * ZDRWD];
int i;

    if( !diskInit(dP, patternP, toolP) )
    {
        return(false);
    }
    if( !readArea(dP, ZDLB, dP->label) )
    {
        return(false);
    }
    if( dP->label[ZDLMK] != ZDLMV )
    {
        fprintf(stderr, "zeusdisk: %s is not a Zeus disk, made by zeusdisk make\n", patternP);
        return(false);
    }
    for( i = 0; i < ZDMODS; ++i )
    {
        if( !readArea(dP, (ZDAL + i), dP->allot[i]) )
        {
            return(false);
        }
    }
    for( i = 0; i < ZDACN; ++i )
    {
        if( !readArea(dP, (ZDAC + i), (accts + (i * ZDRWD))) )
        {
            return(false);
        }
    }
    if( !unpackAccounts(dP, accts) )
    {
        return(false);
    }
    for( i = 0; i < ZDMFN; ++i )
    {
        if( !readArea(dP, (ZDMF + i), dP->master[i]) )
        {
            return(false);
        }
    }
    return(true);
}

// Copies the ascii string at word at, two characters a word, the first in bits 0-8.
// Returns the word after its 0 character, or -1 when it is longer than max or runs past the
// area.
static int
unpackString(const Word *wP, int nWords, int at, char *outP, int max)
{
int n;
int c;

    for( n = 0; ; ++n )
    {
        if( (at + (n / 2)) >= nWords )
        {
            return(-1);
        }
        c = ((n % 2) == 0) ? ((wP[at + (n / 2)] >> 9) & 0777) : (wP[at + (n / 2)] & 0777);
        if( c == 0 )
        {
            break;
        }
        if( n >= max )
        {
            return(-1);
        }
        outP[n] = c;
    }
    outP[n] = '\0';
    return(at + (n / 2) + 1);
}

// Packs a string as am1's ascii directive does, ending in a 0 character, at word at.
// Returns the word after it.
static int
packString(Word *wP, int at, const char *sP)
{
int n;
int len;

    len = strlen(sP);
    for( n = 0; n <= len; ++n )
    {
        if( (n % 2) == 0 )
        {
            wP[at + (n / 2)] = ((sP[n] & 0777) << 9);
        }
        else
        {
            wP[at + (n / 2)] |= (sP[n] & 0777);
        }
    }
    return(at + (len / 2) + 1);
}

// Reads the account list from its records' words.
// Returns false, with a message, when the list is malformed.
static bool
unpackAccounts(Disk *dP, const Word *wP)
{
int at;

    dP->nAcct = 0;
    at = 0;
    while( (at < (ZDACN * ZDRWD)) && (wP[at] != 0) )
    {
        if( dP->nAcct >= ZDNACC )
        {
            break;
        }
        at = unpackString(wP, (ZDACN * ZDRWD), at, dP->acct[dP->nAcct].name, ZDACNM);
        if( at >= 0 )
        {
            at = unpackString(wP, (ZDACN * ZDRWD), at, dP->acct[dP->nAcct].charge, ZDACCH);
        }
        if( at < 0 )
        {
            break;
        }
        ++dP->nAcct;
    }
    if( (at < 0) || (at >= (ZDACN * ZDRWD)) || (wP[at] != 0) )
    {
        fprintf(stderr, "zeusdisk: the account list is malformed after account %d\n",
            dP->nAcct);
        return(false);
    }
    return(true);
}

// Writes the account list's records.
static bool
writeAccounts(Disk *dP)
{
Word accts[ZDACN * ZDRWD];
int at;
int i;

    // At most 32 accounts of 7 and 4 words, and the 0 word, fit the three records.
    memset(accts, 0, sizeof(accts));
    at = 0;
    for( i = 0; i < dP->nAcct; ++i )
    {
        at = packString(accts, at, dP->acct[i].name);
        at = packString(accts, at, dP->acct[i].charge);
    }
    for( i = 0; i < ZDACN; ++i )
    {
        if( !writeArea(dP, (ZDAC + i), (accts + (i * ZDRWD))) )
        {
            return(false);
        }
    }
    return(true);
}

// Returns the account's place in the list, or -1 when it is not there.
static int
findAccount(const Disk *dP, const char *nameP)
{
int i;

    for( i = 0; i < dP->nAcct; ++i )
    {
        if( strcmp(dP->acct[i].name, nameP) == 0 )
        {
            return(i);
        }
    }
    return(-1);
}

// Returns the place of the first account with the charge number, or -1 when none has it.
static int
chargeAccount(const Disk *dP, const char *chargeP)
{
int i;

    for( i = 0; i < dP->nAcct; ++i )
    {
        if( strcmp(dP->acct[i].charge, chargeP) == 0 )
        {
            return(i);
        }
    }
    return(-1);
}

// Returns the accounts of the list, its removed places not counted.
static int
liveAccounts(const Disk *dP)
{
int n;
int i;

    n = 0;
    for( i = 0; i < dP->nAcct; ++i )
    {
        if( strcmp(dP->acct[i].name, GONE) != 0 )
        {
            ++n;
        }
    }
    return(n);
}

// Copies a name of 1 to max letters and digits in upper case.
// Returns false, with a message naming what it is, when it is not one.
static bool
upperName(const char *inP, char *outP, int max, const char *whatP)
{
int n;

    for( n = 0; inP[n]; ++n )
    {
        if( (n >= max) || !isalnum((unsigned char)inP[n]) )
        {
            break;
        }
        outP[n] = toupper((unsigned char)inP[n]);
    }
    if( (n == 0) || inP[n] )
    {
        fprintf(stderr, "zeusdisk: the %s '%s' is not 1-%d letters and digits\n", whatP, inP,
            max);
        return(false);
    }
    outP[n] = '\0';
    return(true);
}

// Returns true when the charge number, in upper case, is memo 39's, a letter and three decimal
// digits (M39 p31-32), and otherwise prints why and returns false.
static bool
memo39Charge(const char *chargeP)
{
    if( (strlen(chargeP) == 4) && isupper((unsigned char)chargeP[0])
        && isdigit((unsigned char)chargeP[1]) && isdigit((unsigned char)chargeP[2])
        && isdigit((unsigned char)chargeP[3]) )
    {
        return(true);
    }
    fprintf(stderr, "zeusdisk: the charge number '%s' is not a letter and three decimal digits\n",
        chargeP);
    return(false);
}

// Puts a name of letters and digits into nWords words of six-bit characters, the system's
// code without case bits, filled out with spaces.
static void
putSixName(Word *wP, int nWords, const char *nameP)
{
int n;
Word c;

    memset(wP, 0, nWords * sizeof(Word));
    for( n = 0; nameP[n] && (n < (3 * nWords)); ++n )
    {
        c = (asciiToSys[nameP[n] & 0177] & 077);
        wP[n / 3] |= (c << (6 * (2 - (n % 3))));
    }
}

// Gets a name put by putSixName, its letters in upper case.
// Code 0 is a space.
// A space within the name is kept, as memo 39's names may hold them, and the spaces that fill the
// name out are dropped.
static void
getSixName(const Word *wP, int nWords, char *outP)
{
int n;
int len;
Word c;

    len = 0;
    for( n = 0; n < (3 * nWords); ++n )
    {
        c = ((wP[n / 3] >> (6 * (2 - (n % 3)))) & 077);
        if( c == 0 )
        {
            outP[n] = ' ';
            continue;
        }
        c = sysToAscii[c];
        outP[n] = (c & ZCNO) ? '?' : toupper((int)c);
        len = n + 1;
    }
    outP[len] = '\0';
}

// Returns file fileNo's control record, 1 to ZDNFIL, in the master file as read.
static Word *
fcrP(Disk *dP, int fileNo)
{
    return(&dP->master[(fileNo - 1) / FCRPERREC][((fileNo - 1) % FCRPERREC) * ZDFCW]);
}

// Returns the number of the file of that name owned by the charge number, or 0 when there is
// none.
static int
findFile(Disk *dP, const char *chargeP, const char *nameP)
{
char name[ZDACNM + 1];
char charge[ZDACCH + 1];
Word *fP;
int i;

    for( i = 1; i <= ZDNFIL; ++i )
    {
        fP = fcrP(dP, i);
        if( ((fP[ZDFUS] >> 12) & 077) != ZDFMK )
        {
            continue;
        }
        getSixName(fP + ZDFNM, 4, name);
        getSixName(fP + ZDFCG, 2, charge);
        if( (strcmp(name, nameP) == 0) && (strcmp(charge, chargeP) == 0) )
        {
            return(i);
        }
    }
    return(0);
}

// Returns the number of the first free file control record, or 0 when the master file is
// full.
static int
freeFile(Disk *dP)
{
int i;

    for( i = 1; i <= ZDNFIL; ++i )
    {
        if( ((fcrP(dP, i)[ZDFUS] >> 12) & 077) != ZDFMK )
        {
            return(i);
        }
    }
    return(0);
}

// Returns the number of the file with that magic number, or 0 when there is none.
static int
magicFile(Disk *dP, int magic)
{
Word *fP;
int i;

    for( i = 1; i <= ZDNFIL; ++i )
    {
        fP = fcrP(dP, i);
        if( (((fP[ZDFUS] >> 12) & 077) == ZDFMK) && (fP[ZDFMG] == (Word)magic) )
        {
            return(i);
        }
    }
    return(0);
}

// Returns the lowest magic number no file has, as the Iceberg gives one, or 0 when every one
// is taken.
static int
freeMagic(Disk *dP)
{
int magic;

    for( magic = 1; magic <= ZDMGMX; ++magic )
    {
        if( !magicFile(dP, magic) )
        {
            return(magic);
        }
    }
    return(0);
}

// Takes a file's module and blocks from its control record.
static void
fcrExtent(const Word *fP, Extent *eP)
{
int i;

    eP->module = ((fP[ZDFUS] >> 6) & 077);
    eP->nBlock = (fP[ZDFUS] & 077);
    for( i = 0; i < eP->nBlock; ++i )
    {
        eP->first[i] = ((fP[ZDFBK + i] >> 6) & 07777);
        eP->count[i] = (fP[ZDFBK + i] & 077);
    }
}

// Writes the master file record that holds file fileNo's control record.
static bool
writeFcr(Disk *dP, int fileNo)
{
int rec;

    rec = ((fileNo - 1) / FCRPERREC);
    return(writeArea(dP, (ZDMF + rec), dP->master[rec]));
}

// Counts the master file record of a file about to be put among those in use (ZDALM), and writes
// module 0's allotment array when that changes the count.
// A disk whose count is 0, not known, keeps it.
// Returns false, with a message, when the array cannot be written.
static bool
countRecord(Disk *dP, int fileNo)
{
Word recs;

    recs = ((((fileNo - 1) / FCRPERREC) | (ZDALR - 1)) + 1);
    if( (dP->allot[0][ZDALM] == 0) || (dP->allot[0][ZDALM] >= recs) )
    {
        return(true);
    }
    dP->allot[0][ZDALM] = recs;
    return(writeAllot(dP, 0));
}

// Finds a file's record rec, from 1, giving its segment and its record in the segment.
// Returns false when the file has no such record.
static bool
fileRecord(const Extent *eP, int rec, int *segP, int *segRecP)
{
int i;
int r;

    r = (rec - 1);
    for( i = 0; i < eP->nBlock; ++i )
    {
        if( r < (eP->count[i] * ZDSGR) )
        {
            *segP = (eP->first[i] + (r / ZDSGR));
            *segRecP = ((r % ZDSGR) + 1);
            return(true);
        }
        r -= (eP->count[i] * ZDSGR);
    }
    return(false);
}

// Returns true when the allotment array marks the segment in use.
static bool
segInUse(const Disk *dP, int module, int seg)
{
int cyl;

    cyl = (seg / ZDSGC);
    return((dP->allot[module][cyl / 2] & (0400000 >> (((cyl % 2) * 9) + (seg % ZDSGC)))) != 0);
}

// Marks a segment in use or free in the allotment array.
static void
segMark(Disk *dP, int module, int seg, bool used)
{
Word bit;
int cyl;

    cyl = (seg / ZDSGC);
    bit = (0400000 >> (((cyl % 2) * 9) + (seg % ZDSGC)));
    if( used )
    {
        dP->allot[module][cyl / 2] |= bit;
    }
    else
    {
        dP->allot[module][cyl / 2] &= ~bit;
    }
}

// Sets the allotment arrays of a fresh disk, with every ninth bit a one, the reserved
// cylinders of module 0 in use and every other segment free, and no file yet.
static void
allotFresh(Disk *dP)
{
int m;
int i;

    memset(dP->allot, 0, sizeof(dP->allot));
    for( m = 0; m < ZDMODS; ++m )
    {
        for( i = 0; i < ZDALW; ++i )
        {
            dP->allot[m][i] = 01001;
        }
    }
    dP->allot[0][ZDALM] = ZDALR;
    for( i = 0; i < (ZDRSV * ZDSGC); ++i )
    {
        segMark(dP, 0, i, true);
    }
}

// Returns the module's free segments.
static int
freeSegs(const Disk *dP, int module)
{
int seg;
int n;

    n = 0;
    for( seg = 0; seg < ZDSGM; ++seg )
    {
        if( !segInUse(dP, module, seg) )
        {
            ++n;
        }
    }
    return(n);
}

// Returns the first of the first want adjacent free segments in one cylinder of the module,
// or -1 when no cylinder has them.
static int
findRun(const Disk *dP, int module, int want)
{
int cyl;
int at;
int i;

    for( cyl = 0; cyl < ZDCYL; ++cyl )
    {
        for( at = 0; at <= (ZDSGC - want); ++at )
        {
            for( i = 0; i < want; ++i )
            {
                if( segInUse(dP, module, ((cyl * ZDSGC) + at + i)) )
                {
                    break;
                }
            }
            if( i == want )
            {
                return((cyl * ZDSGC) + at);
            }
        }
    }
    return(-1);
}

// Allots nSeg segments on one module, in blocks of eight adjacent segments in a cylinder and a last
// block of the rest, as memo 16 lays a file out.
// Returns false, with a message and nothing allotted, when no module has room.
static bool
allotExtent(Disk *dP, int nSeg, Extent *eP)
{
int left;
int want;
int seg;
int i;

    for( eP->module = 0; eP->module < ZDMODS; ++eP->module )
    {
        eP->nBlock = 0;
        for( left = nSeg; (left > 0) && (eP->nBlock < ZDFMXB); left -= want )
        {
            want = (left < ZDSGC) ? left : ZDSGC;
            if( (seg = findRun(dP, eP->module, want)) < 0 )
            {
                break;
            }
            eP->first[eP->nBlock] = seg;
            eP->count[eP->nBlock] = want;
            ++eP->nBlock;
            for( i = 0; i < want; ++i )
            {
                segMark(dP, eP->module, (seg + i), true);
            }
        }
        if( left == 0 )
        {
            return(true);
        }
        freeExtent(dP, eP);
    }
    fprintf(stderr, "zeusdisk: no module has room for %d segments in %d blocks\n", nSeg,
        ZDFMXB);
    return(false);
}

// Frees a file's segments in the allotment array.
static void
freeExtent(Disk *dP, const Extent *eP)
{
int b;
int i;

    for( b = 0; b < eP->nBlock; ++b )
    {
        for( i = 0; i < eP->count[b]; ++i )
        {
            segMark(dP, eP->module, (eP->first[b] + i), false);
        }
    }
}

// Writes a module's allotment array.
static bool
writeAllot(Disk *dP, int module)
{
    return(writeArea(dP, (ZDAL + module), dP->allot[module]));
}

// Gives the host's date and time as the Chrono-Log clock's IO and AC words.
static void
hostClock(Word *dateP, Word *timeP)
{
time_t now;
struct tm *tmP;

    now = time(NULL);
    tmP = localtime(&now);
    *dateP = (((tmP->tm_mon + 1) << 14) | (tmP->tm_mday << 9) | ((tmP->tm_year - 100) & 0777));
    *timeP = ((tmP->tm_hour << 13) | (tmP->tm_min << 6) | tmP->tm_sec);
}

// Formats a date and time word as 12-Dec-2026 16:57:03, or "no date" for a date of 0.
static void
fmtDate(Word date, Word time, char *bufP)
{
int month;

    if( date == 0 )
    {
        strcpy(bufP, "no date");
        return;
    }
    month = ((date >> 14) & 017);
    sprintf(bufP, "%02d-%s-%04d %02d:%02d:%02d", ((date >> 9) & 037),
        monthNames[(month <= 12) ? month : 0], (2000 + (date & 0777)), ((time >> 13) & 037),
        ((time >> 6) & 077), (time & 077));
}

// Reads am1's read-in tape.
// Each bank's words go to banksP, TAPEBANKS of them, and to blockP the bank that holds the block,
// the tape's one bank or bank 0 of several.
// Returns false, with a message, when the tape is malformed, holds words of several banks and none
// of bank 0, starts in a bank that is neither 0 nor the block's, or ends with a stop and no start.
// Notes:
// - Only a line with the eighth hole is read, as the read-in mode reads it, so the labels and the
//   blank tape are passed over, and three lines make a word.
// - A tape with the read-in loader starts with the loader's dio and data pairs, up to its jmp.
// - Then come the loader's blocks, each its first address, its last plus one and its words, and a
//   last word with the start.
static bool
readTape(const char *pathP, BankImage *banksP, int *blockP)
{
FILE *fP;
BankImage *bP;
Word *wordsP;
Word *grownP;
Word word;
Word first;
Word end;
Word a;
long nWords;
long max;
long i;
int lines;
int c;
int b;
int nBanks;
int startBank;

    if( !(fP = fopen(pathP, "rb")) )
    {
        perror(pathP);
        return(false);
    }
    wordsP = NULL;
    nWords = 0;
    max = 0;
    lines = 0;
    word = 0;
    while( (c = getc(fP)) != EOF )
    {
        if( !(c & 0200) )
        {
            continue;
        }
        word = (((word << 6) | (c & 077)) & WORDMASK);
        if( (++lines % 3) != 0 )
        {
            continue;
        }
        if( nWords == max )
        {
            max = (max == 0) ? 010000 : (max * 2);
            if( !(grownP = realloc(wordsP, max * sizeof(Word))) )
            {
                fprintf(stderr, "zeusdisk: out of memory\n");
                free(wordsP);
                fclose(fP);
                return(false);
            }
            wordsP = grownP;
        }
        wordsP[nWords++] = word;
    }
    fclose(fP);

    // The read-in loader's pairs, when the tape has the loader, up to its jmp.
    i = 0;
    if( (nWords > 0) && ((wordsP[0] & OPMASK) == OPDIO) )
    {
        while( ((i + 1) < nWords) && ((wordsP[i] & OPMASK) == OPDIO) )
        {
            i += 2;
        }
        if( (i >= nWords) || ((wordsP[i] & OPMASK) != OPJMP) )
        {
            i = nWords;
        }
        ++i;
    }

    // The loader's blocks.
    // A block's first address is below 0200000, so a word with the sign bit is the last word.
    memset(banksP, 0, TAPEBANKS * sizeof(BankImage));
    for( b = 0; b < TAPEBANKS; ++b )
    {
        banksP[b].low = IMAGEWORDS;
    }
    while( i < nWords )
    {
        first = wordsP[i++];
        if( first & TAPEEND )
        {
            free(wordsP);
            if( first & TAPESTOP )
            {
                fprintf(stderr, "zeusdisk: %s ends with a stop, not a start\n", pathP);
                return(false);
            }
            nBanks = 0;
            *blockP = 0;
            for( b = 0; b < TAPEBANKS; ++b )
            {
                if( banksP[b].used > 0 )
                {
                    ++nBanks;
                    *blockP = b;
                }
            }
            if( nBanks == 0 )
            {
                fprintf(stderr, "zeusdisk: %s holds no words\n", pathP);
                return(false);
            }
            if( nBanks > 1 )
            {
                *blockP = 0;
                if( banksP[0].used == 0 )
                {
                    fprintf(stderr, "zeusdisk: %s holds words of more than one bank, and none "
                        "of bank 0\n", pathP);
                    return(false);
                }
            }
            startBank = ((first >> 12) & 017);
            if( (startBank != 0) && (startBank != *blockP) )
            {
                fprintf(stderr, "zeusdisk: %s starts outside its bank\n", pathP);
                return(false);
            }
            return(true);
        }
        if( i >= nWords )
        {
            break;
        }
        end = wordsP[i++];
        if( (end <= first) || (end > 0200000) || ((long)(end - first) > (nWords - i)) )
        {
            break;
        }
        for( a = first; a < end; ++a )
        {
            bP = (banksP + (a >> 12));
            bP->words[a & 07777] = wordsP[i++];
            if( (int)(a & 07777) < bP->low )
            {
                bP->low = (a & 07777);
            }
            if( (int)((a & 07777) + 1) > bP->used )
            {
                bP->used = ((a & 07777) + 1);
            }
        }
    }
    free(wordsP);
    fprintf(stderr, "zeusdisk: %s is not am1's read-in tape\n", pathP);
    return(false);
}

// Puts the parts of a tape, its banks from 1 when bank 0 holds the block, in their records of a
// binary's words at dataP, LONGRECS records, whose block ends in record blockRecs.
// The address of the two words of the block their marks name goes to placeP, or -1 when the tape
// has no parts.
// Returns false, with a message, when a bank is not a part.
// Notes:
// - A bank is not a part when it is past the parts the block may have or longer than a record.
// - Nor is it one when it does not begin with a mark of its number and of two words of the block,
//   the same two for every part.
static bool
putParts(const char *pathP, const BankImage *banksP, Word *dataP, long blockRecs, int *placeP)
{
const BankImage *bP;
Word mark;
int before;
int most;
int place;
int b;

    before = (blockRecs > ZDPTR) ? ZDPLR : ZDPTR;
    most = (blockRecs > ZDPTR) ? ZDPLN : ZDPTN;
    place = -1;
    for( b = 1; b < TAPEBANKS; ++b )
    {
        bP = (banksP + b);
        if( bP->used == 0 )
        {
            continue;
        }
        if( b > most )
        {
            fprintf(stderr, "zeusdisk: %s holds words of bank %o, and a block of %ld records has "
                "parts 1-%o\n", pathP, b, blockRecs, most);
            return(false);
        }
        if( (bP->used - bP->low) > ZDRWD )
        {
            fprintf(stderr, "zeusdisk: %s bank %o is %o words, and a part has at most %o\n",
                pathP, b, (bP->used - bP->low), ZDRWD);
            return(false);
        }
        mark = bP->words[bP->low];
        if( ((mark >> 12) != (Word)b) || ((int)(mark & 07777) < banksP[0].low)
            || ((int)((mark & 07777) + 1) >= banksP[0].used)
            || ((place >= 0) && ((int)(mark & 07777) != place)) )
        {
            fprintf(stderr, "zeusdisk: %s bank %o does not begin with a part's mark\n", pathP, b);
            return(false);
        }
        place = (mark & 07777);
        memcpy((dataP + ((before + b - 1) * ZDRWD)), (bP->words + bP->low),
            ((bP->used - bP->low) * sizeof(Word)));
    }
    *placeP = place;
    return(true);
}

// Writes a binary's module and its parts' first track into the two words at address place of the
// block at dataP. The parts are in the file's second segment when isLong is true. allotExtent puts
// two segments in one block, so the second is the one after the first.
static void
placeParts(const Extent *eP, Word *dataP, int place, bool isLong)
{
Word *blockP;

    blockP = (dataP + ZDRWD + (place - (int)dataP[ZDBO1]));
    blockP[0] = eP->module;
    blockP[1] = ((eP->first[0] * ZDSTK) + ((isLong ? ZDPLR : ZDPTR) / ZDRTK));
}

// Returns true for a code with no case, which a stream carries without a case code.
static bool
caseless(Word code)
{
    return((code == 0) || (code == ZPTAB) || (code == ZPCR) || (code == ZPCALL));
}

// Returns the ASCII for code, with its case bit, or ZCNO when it has none.
// It is sysToAscii's, or for a code with none there the character asciiToSys gives that code, so
// that a text put comes back the same.
static Word
codeToAscii(Word code)
{
int c;

    if( !(sysToAscii[code] & ZCNO) )
    {
        return(sysToAscii[code]);
    }
    for( c = 0; c < 0200; ++c )
    {
        if( asciiToSys[c] == code )
        {
            return((Word)c);
        }
    }
    return(ZCNO);
}

// Reads the name after an @ from fP, in either case, letter by letter as the keyboard takes it,
// until the letters are one of specialNames.
// Returns that name's code, or ZCNO when the letters read begin no name.
static Word
readSpecialName(FILE *fP)
{
char name[4];
int len;
int c;
int i;
bool begins;

    for( len = 0; len < 3; )
    {
        if( (c = getc(fP)) == EOF )
        {
            return(ZCNO);
        }
        if( !isalpha(c) )
        {
            ungetc(c, fP);
            return(ZCNO);
        }
        name[len++] = (char)toupper(c);
        name[len] = '\0';
        begins = false;
        for( i = 0; i < (int)(sizeof(specialNames) / sizeof(specialNames[0])); ++i )
        {
            if( strcmp(specialNames[i].nameP, name) == 0 )
            {
                return(specialNames[i].code);
            }
            if( strncmp(specialNames[i].nameP, name, len) == 0 )
            {
                begins = true;
            }
        }
        if( !begins )
        {
            return(ZCNO);
        }
    }
    return(ZCNO);
}

// Returns the name of specialNames that code has, or NULL when it has none.
static const char *
specialName(Word code)
{
int i;

    for( i = 0; i < (int)(sizeof(specialNames) / sizeof(specialNames[0])); ++i )
    {
        if( specialNames[i].code == code )
        {
            return(specialNames[i].nameP);
        }
    }
    return(NULL);
}

// Puts code n of a stream in its word, from the left, clearing the word at its first code.
static void
putCode(Word *wP, long n, Word code)
{
    if( (n % 3) == 0 )
    {
        wP[n / 3] = 0;
    }
    wP[n / 3] |= (code << (6 * (2 - (n % 3))));
}

// Reads an ASCII text as the system's characters, each its code with its case bit.
// Returns the characters, which the caller frees, or NULL, with a message, when the file cannot be
// read, or holds a character with no code, a form feed within a line or a line over ZTLMX.
// Notes:
// - A line's end is ZPCR, and a form feed at a line's start is TMARK, a line of its own.
// - A carriage return before a line feed is dropped, and so is a line feed right after a form feed.
// - A last line without its line feed is given its return.
static Word *
readHostText(const char *pathP, long *nP)
{
FILE *fP;
Word *chP;
Word *grownP;
Word code;
long n;
long max;
long line;
int col;
int c;
int next;
bool afterMark;

    if( !(fP = fopen(pathP, "rb")) )
    {
        perror(pathP);
        return(NULL);
    }
    chP = NULL;
    n = 0;
    max = 0;
    line = 1;
    col = 0;
    afterMark = false;
    while( (c = getc(fP)) != EOF )
    {
        if( c == '\r' )
        {
            if( (next = getc(fP)) == '\n' )
            {
                c = next;
            }
            else if( next != EOF )
            {
                ungetc(next, fP);
            }
        }
        if( afterMark )
        {
            afterMark = false;
            if( c == '\n' )
            {
                ++line;
                continue;
            }
        }

        // Room for this character and the return a last line may be given.
        if( (n + 2) > max )
        {
            max = (max == 0) ? 01000 : (max * 2);
            if( !(grownP = realloc(chP, max * sizeof(Word))) )
            {
                fprintf(stderr, "zeusdisk: out of memory\n");
                free(chP);
                fclose(fP);
                return(NULL);
            }
            chP = grownP;
        }
        if( c == '\f' )
        {
            if( col != 0 )
            {
                fprintf(stderr, "zeusdisk: %s line %ld holds a form feed within it\n", pathP,
                    line);
                break;
            }
            chP[n++] = TMARK;
            afterMark = true;
            continue;
        }
        if( c == '@' )
        {
            if( (code = readSpecialName(fP)) & ZCNO )
            {
                fprintf(stderr, "zeusdisk: %s line %ld holds an @ that names no character\n",
                    pathP, line);
                break;
            }
        }
        else if( (c > 0177) || (asciiToSys[c] & ZCNO) )
        {
            fprintf(stderr, "zeusdisk: %s line %ld holds character %03o, which has no code\n",
                pathP, line, c);
            break;
        }
        else
        {
            code = asciiToSys[c];
        }
        chP[n++] = code;
        if( code == ZPCR )
        {
            col = 0;
            ++line;
        }
        else if( ++col > ZTLMX )
        {
            fprintf(stderr, "zeusdisk: %s line %ld holds more than %d characters\n", pathP,
                line, ZTLMX);
            break;
        }
    }
    if( c != EOF )
    {
        free(chP);
        fclose(fP);
        return(NULL);
    }
    fclose(fP);
    if( col > 0 )
    {
        chP[n++] = ZPCR;
    }
    if( !chP )
    {
        chP = calloc(1, sizeof(Word));
    }
    *nP = n;
    return(chP);
}

// Puts the codes of one line, its characters through its return or a mark alone, at codesP.
// A case code goes where the case changes from *upperP, which is left the line's last case.
// A mark is the escape and ZTEPG, and a call is two escapes.
// Returns the count of codes, at most LINECODES.
static int
lineCodes(const Word *chP, long n, Word *upperP, Word *codesP)
{
Word c;
long i;
int k;

    k = 0;
    for( i = 0; i < n; ++i )
    {
        c = chP[i];
        if( c == TMARK )
        {
            codesP[k++] = ZTESC;
            codesP[k++] = ZTEPG;
            continue;
        }
        if( c == ZPCALL )
        {
            codesP[k++] = ZTESC;
            codesP[k++] = ZTESC;
            continue;
        }
        if( !caseless(c) && ((c & ZCUPR) != *upperP) )
        {
            *upperP = (c & ZCUPR);
            codesP[k++] = (*upperP ? ZPUPS : ZPLWS);
        }
        codesP[k++] = (c & 077);
    }
    return(k);
}

// Ends a text record.
// Its codes, then the escape and ZTEER, filled out with ZPNOP, are packed into its words.
// Its tail is the words used, its lines, the record before it, and 0 for the record after it until
// the next is begun.
// Returns false, with a message, when the codes overrun the record's room.
static bool
endRecord(Word *recP, const Word *codesP, int nCodes, int nLines, int back)
{
long n;
int i;

    n = 0;
    for( i = 0; i < nCodes; ++i )
    {
        if( n >= (3 * ZTRSW) )
        {
            break;
        }
        putCode(recP, n++, codesP[i]);
    }
    if( (n + 2) > (3 * ZTRSW) )
    {
        fprintf(stderr, "zeusdisk: a text record overran its room\n");
        return(false);
    }
    putCode(recP, n++, ZTESC);
    putCode(recP, n++, ZTEER);
    while( (n % 3) != 0 )
    {
        putCode(recP, n++, ZPNOP);
    }
    recP[ZTRUS] = (n / 3);
    recP[ZTRLN] = nLines;
    recP[ZTRBK] = back;
    recP[ZTRFW] = 0;
    return(true);
}

// Lays out a text's characters as a paged text file, the page directory as record 1 and then text
// records from ZTFTR, linked both ways.
// Each text record holds whole lines, filled to ZTRPF words at most so a fifth is left free for
// insertions.
// Returns the records' words, which the caller frees, with the count of records used in *nRecsP, or
// NULL, with a message, when there are more than ZTDMXP pages.
static Word *
layoutText(const Word *chP, long n, long *nRecsP)
{
Word codes[3 * ZTRSW];
Word line[LINECODES];
Word *recsP;
Word *grownP;
Word *dirP;
Word upper;
Word lineUpper;
long cur;
long max;
long s;
long e;
int nCodes;
int nLines;
int nPages;
int k;
int back;

    max = 010;
    if( !(recsP = calloc((max * ZDRWD), sizeof(Word))) )
    {
        fprintf(stderr, "zeusdisk: out of memory\n");
        return(NULL);
    }
    cur = ZTFTR;
    back = 0;
    nCodes = 0;
    nLines = 0;
    nPages = 1;
    upper = 0;
    recsP[ZTDPG] = ZTFTR;
    recsP[ZTDPG + 1] = 0;
    for( s = 0; s < n; s = e )
    {
        // A line runs through its return, or is a mark alone.
        e = s;
        if( chP[s] != TMARK )
        {
            while( chP[e] != ZPCR )
            {
                ++e;
            }
        }
        ++e;
        lineUpper = upper;
        k = lineCodes((chP + s), (e - s), &lineUpper, line);

        // A line that does not fit in this record's share begins the next, in the lower case.
        if( (nLines > 0) && ((nCodes + k + 2) > (3 * ZTRPF)) )
        {
            if( !endRecord((recsP + ((cur - 1) * ZDRWD)), codes, nCodes, nLines, back) )
            {
                free(recsP);
                return(NULL);
            }
            recsP[((cur - 1) * ZDRWD) + ZTRFW] = (cur + 1);
            back = cur++;
            if( cur > max )
            {
                if( !(grownP = realloc(recsP, (2 * max * ZDRWD * sizeof(Word)))) )
                {
                    fprintf(stderr, "zeusdisk: out of memory\n");
                    free(recsP);
                    return(NULL);
                }
                recsP = grownP;
                memset((recsP + (max * ZDRWD)), 0, (max * ZDRWD * sizeof(Word)));
                max *= 2;
            }
            nCodes = 0;
            nLines = 0;
            lineUpper = 0;
            k = lineCodes((chP + s), (e - s), &lineUpper, line);
        }
        if( chP[s] == TMARK )
        {
            if( nPages >= ZTDMXP )
            {
                fprintf(stderr, "zeusdisk: the text has more than %d pages\n", ZTDMXP);
                free(recsP);
                return(NULL);
            }
            recsP[ZTDPG + (2 * nPages)] = cur;
            recsP[ZTDPG + (2 * nPages) + 1] = nLines;
            ++nPages;
        }
        memcpy((codes + nCodes), line, (k * sizeof(Word)));
        nCodes += k;
        upper = lineUpper;
        ++nLines;
    }
    if( !endRecord((recsP + ((cur - 1) * ZDRWD)), codes, nCodes, nLines, back) )
    {
        free(recsP);
        return(NULL);
    }
    dirP = recsP;
    dirP[ZTDMK] = ZTDMV;
    dirP[ZTDNP] = nPages;
    dirP[ZTDNX] = (cur + 1);
    dirP[ZTDFR] = 0;
    *nRecsP = cur;
    return(recsP);
}

// Writes a paged text as ASCII, following the forward links from ZTFTR.
// A return is written as a line feed, a page mark as a form feed and a call as ESC.
// A code with no ASCII character is written as @ and its name, or as a question mark when it has no
// name either.
// Returns false, with a message, when the directory has no mark, a record is not in the file or has
// no end, or the links loop.
static bool
getText(Disk *dP, const Extent *eP, FILE *outfP)
{
Word rec[ZDRWD];
Word upper;
Word code;
Word c;
const char *nameP;
long r;
long seen;
int seg;
int segRec;
int i;
int k;
bool esc;
bool ended;

    if( !fileRecord(eP, 1, &seg, &segRec) || !readSegRecord(dP, eP->module, seg, segRec, rec) )
    {
        fprintf(stderr, "zeusdisk: the text has no directory\n");
        return(false);
    }
    if( rec[ZTDMK] != ZTDMV )
    {
        fprintf(stderr, "zeusdisk: the text's directory has no mark, %06o\n", rec[ZTDMK]);
        return(false);
    }
    seen = 0;
    for( r = ZTFTR; r != 0; r = rec[ZTRFW] )
    {
        if( ++seen > extentRecords(eP) )
        {
            fprintf(stderr, "zeusdisk: the text's links loop\n");
            return(false);
        }
        if( !fileRecord(eP, r, &seg, &segRec) )
        {
            fprintf(stderr, "zeusdisk: the text links to record %ld, not in the file\n", r);
            return(false);
        }
        if( !readSegRecord(dP, eP->module, seg, segRec, rec) )
        {
            return(false);
        }
        upper = 0;
        esc = false;
        ended = false;
        for( i = 0; (i < ZTRSW) && !ended; ++i )
        {
            for( k = 0; (k < 3) && !ended; ++k )
            {
                code = ((rec[i] >> (6 * (2 - k))) & 077);
                if( esc )
                {
                    esc = false;
                    if( code == ZTEER )
                    {
                        ended = true;
                    }
                    else if( code == ZTEPG )
                    {
                        putc('\f', outfP);
                    }
                    else
                    {
                        putc(((code == ZTESC) ? 033 : '?'), outfP);
                    }
                    continue;
                }
                if( code == ZTESC )
                {
                    esc = true;
                }
                else if( code == ZPUPS )
                {
                    upper = ZCUPR;
                }
                else if( code == ZPLWS )
                {
                    upper = 0;
                }
                else if( code != ZPNOP )
                {
                    code = (caseless(code) ? code : (code | upper));
                    c = codeToAscii(code);
                    if( !(c & ZCNO) )
                    {
                        putc((int)c, outfP);
                    }
                    else if( (nameP = specialName(code)) )
                    {
                        fprintf(outfP, "@%s", nameP);
                    }
                    else
                    {
                        putc('?', outfP);
                    }
                }
            }
        }
        if( !ended )
        {
            fprintf(stderr, "zeusdisk: text record %ld has no end\n", r);
            return(false);
        }
    }
    return(true);
}

// Writes a tape's words as a read-in tape, three lines a word, with blank tape at each end.
// Returns false, with a message, when the host does not take them all.
static bool
putTape(const Word *wP, long nWords, FILE *outfP)
{
long n;
int i;

    for( i = 0; i < BLANKLINES; ++i )
    {
        putc(0, outfP);
    }
    for( n = 0; n < nWords; ++n )
    {
        for( i = 12; i >= 0; i -= 6 )
        {
            putc((int)(((wP[n] >> i) & 077) | EIGHTHHOLE), outfP);
        }
    }
    for( i = 0; i < BLANKLINES; ++i )
    {
        putc(0, outfP);
    }

    // A tape has no checksum, so one cut short by a full host disk must not pass for whole.
    if( (fflush(outfP) != 0) || ferror(outfP) )
    {
        fprintf(stderr, "zeusdisk: the tape could not be written\n");
        return(false);
    }
    return(true);
}

// Returns the records a file's blocks hold.
static long
extentRecords(const Extent *eP)
{
long n;
int b;

    n = 0;
    for( b = 0; b < eP->nBlock; ++b )
    {
        n += (eP->count[b] * ZDSGR);
    }
    return(n);
}

// Writes every record of a file, the data's words and then fill.
static bool
writeFileData(Disk *dP, const Extent *eP, const Word *dataP, long nWords, Word fill)
{
Word rec[ZDRWD];
long r;
long at;
int seg;
int segRec;
int i;

    for( r = 1; r <= extentRecords(eP); ++r )
    {
        for( i = 0; i < ZDRWD; ++i )
        {
            at = (((r - 1) * ZDRWD) + i);
            rec[i] = (at < nWords) ? dataP[at] : fill;
        }
        fileRecord(eP, r, &seg, &segRec);
        if( !writeSegRecord(dP, eP->module, seg, segRec, rec) )
        {
            return(false);
        }
    }
    return(true);
}

// Reads a file's first nRecs records.
// Returns their words, which the caller frees, or NULL, with a message, on a failure.
static Word *
readFileData(Disk *dP, const Extent *eP, long nRecs)
{
Word *dataP;
long r;
int seg;
int segRec;

    if( !(dataP = calloc((nRecs > 0) ? (nRecs * ZDRWD) : 1, sizeof(Word))) )
    {
        fprintf(stderr, "zeusdisk: out of memory\n");
        return(NULL);
    }
    for( r = 1; r <= nRecs; ++r )
    {
        if( !fileRecord(eP, r, &seg, &segRec) )
        {
            fprintf(stderr, "zeusdisk: the file has no record %ld\n", r);
            free(dataP);
            return(NULL);
        }
        if( !readSegRecord(dP, eP->module, seg, segRec, (dataP + ((r - 1) * ZDRWD))) )
        {
            free(dataP);
            return(NULL);
        }
    }
    return(dataP);
}

// Copies account from's saved world to account to's segment, or marks to's world as never
// saved when from's is.
static bool
copyWorld(Disk *dP, int from, int to)
{
Word rec[ZDRWD];
int r;

    if( !readSegRecord(dP, 0, (ZDWSG + from), 1, rec) )
    {
        return(false);
    }
    if( rec[ZDHWD] == 0 )
    {
        return(writeSegRecord(dP, 0, (ZDWSG + to), 1, rec));
    }
    for( r = 1; r <= ZDSGR; ++r )
    {
        if( !readSegRecord(dP, 0, (ZDWSG + from), r, rec)
            || !writeSegRecord(dP, 0, (ZDWSG + to), r, rec) )
        {
            return(false);
        }
    }
    return(true);
}

// Carries out zeusdisk make [-f] image, which makes fresh images with the label and the allotment
// arrays.
// Returns 0 on success, 1 on a failure, 2 for a usage error.
static int
cmdMake(Disk *dP, int argc, char **argv)
{
char path[PATHMAX];
char modArg[16];
char *makeArgv[6];
bool force;
int i;
int k;
int m;

    force = false;
    for( i = 1; (i < argc) && (argv[i][0] == '-'); ++i )
    {
        if( strcmp(argv[i], "-f") != 0 )
        {
            usage();
            return(2);
        }
        force = true;
    }
    if( (argc - i) != 1 )
    {
        usage();
        return(2);
    }
    if( !diskInit(dP, argv[i], dP->toolP) )
    {
        return(1);
    }

    for( m = 0; m < ZDMODS; ++m )
    {
        snprintf(path, sizeof(path), dP->patternP, m);
        snprintf(modArg, sizeof(modArg), "%d", m);
        k = 0;
        makeArgv[k++] = (char *)dP->toolP;
        makeArgv[k++] = "make";
        if( force )
        {
            makeArgv[k++] = "-f";
        }
        makeArgv[k++] = path;
        makeArgv[k++] = modArg;
        makeArgv[k] = NULL;
        if( !runArgv(makeArgv) )
        {
            fprintf(stderr, "zeusdisk: %s make %s failed\n", dP->toolP, path);
            return(1);
        }
    }

    // A fresh image's records are 0, so it has no accounts, no files, no accounting, no worlds.
    memset(dP->label, 0, sizeof(dP->label));
    dP->label[ZDLMK] = ZDLMV;
    hostClock(&dP->label[ZDLDT], &dP->label[ZDLTM]);
    allotFresh(dP);
    if( !writeArea(dP, ZDLB, dP->label) )
    {
        return(1);
    }
    for( m = 0; m < ZDMODS; ++m )
    {
        if( !writeAllot(dP, m) )
        {
            return(1);
        }
    }
    return(0);
}

// Carries out zeusdisk account image add name charge, or remove name.
// Returns 0 on success, 1 on a failure, 2 for a usage error.
static int
cmdAccount(Disk *dP, int argc, char **argv)
{
Word hdr[ZDRWD];
char name[ZDACNM + 1];
char charge[ZDACCH + 1];
char fileCharge[ZDACCH + 1];
int at;
int i;
bool add;

    add = ((argc == 5) && (strcmp(argv[2], "add") == 0));
    if( !add && ((argc != 4) || (strcmp(argv[2], "remove") != 0)) )
    {
        usage();
        return(2);
    }
    if( !upperName(argv[3], name, ZDACNM, "account name")
        || (add && !upperName(argv[4], charge, ZDACCH, "charge number")) )
    {
        return(2);
    }

    // SYS is refused below, as the system's, not as a malformed charge number.
    if( add && (strcmp(charge, SYSCHARGE) != 0) && !memo39Charge(charge) )
    {
        return(2);
    }
    if( !diskOpen(dP, argv[1], dP->toolP) )
    {
        return(1);
    }
    at = findAccount(dP, name);

    if( add )
    {
        if( strcmp(charge, SYSCHARGE) == 0 )
        {
            fprintf(stderr, "zeusdisk: %s is the system's charge number, which no account has\n",
                SYSCHARGE);
            return(1);
        }
        if( at >= 0 )
        {
            fprintf(stderr, "zeusdisk: the account %s is already on the list\n", name);
            return(1);
        }
        // The first removed place, or a new one at the list's end.
        at = findAccount(dP, GONE);
        if( at < 0 )
        {
            at = dP->nAcct;
        }
        if( at >= ZDNACC )
        {
            fprintf(stderr, "zeusdisk: the list is full, %d accounts\n", ZDNACC);
            return(1);
        }

        // The new account's world is marked never saved before the list names the account.
        memset(hdr, 0, sizeof(hdr));
        if( !writeSegRecord(dP, 0, (ZDWSG + at), 1, hdr) )
        {
            return(1);
        }
        strcpy(dP->acct[at].name, name);
        strcpy(dP->acct[at].charge, charge);
        if( at == dP->nAcct )
        {
            ++dP->nAcct;
        }
        return(writeAccounts(dP) ? 0 : 1);
    }

    if( at < 0 )
    {
        fprintf(stderr, "zeusdisk: the account %s is not on the list\n", name);
        return(1);
    }

    // A charge number that owns files keeps its last account.
    for( i = 0; i < dP->nAcct; ++i )
    {
        if( (i != at) && (strcmp(dP->acct[i].charge, dP->acct[at].charge) == 0) )
        {
            break;
        }
    }
    if( i == dP->nAcct )
    {
        for( i = 1; i <= ZDNFIL; ++i )
        {
            if( ((fcrP(dP, i)[ZDFUS] >> 12) & 077) != ZDFMK )
            {
                continue;
            }
            getSixName(fcrP(dP, i) + ZDFCG, 2, fileCharge);
            if( strcmp(fileCharge, dP->acct[at].charge) == 0 )
            {
                fprintf(stderr, "zeusdisk: charge number %s still owns files, delete them "
                    "first\n", fileCharge);
                return(1);
            }
        }
    }

    // The worlds after the account's move down with their accounts.
    for( i = at; i < (dP->nAcct - 1); ++i )
    {
        if( !copyWorld(dP, (i + 1), i) )
        {
            return(1);
        }
        dP->acct[i] = dP->acct[i + 1];
    }
    --dP->nAcct;
    if( !writeAccounts(dP) )
    {
        return(1);
    }
    memset(hdr, 0, sizeof(hdr));
    return(writeSegRecord(dP, 0, (ZDWSG + dP->nAcct), 1, hdr) ? 0 : 1);
}

// Carries out zeusdisk put [-t] [-p] [-s] [-m magic] [-r records] image charge name hostfile.
// Returns 0 on success, 1 on a failure, 2 for a usage error.
static int
cmdPut(Disk *dP, int argc, char **argv)
{
Extent ext;
Word *dataP;
Word *chP;
Word *fP;
BankImage *banksP;
const BankImage *bP;
Word fill;
Word date;
Word time;
char name[ZDACNM + 1];
char charge[ZDACCH + 1];
char *endP;
long nWords;
long nChars;
long length;
long recs;
long minRecs;
long blockRecs;
int block;
int place;
bool text;
bool isLong;
int prot;
int acct;
int fileNo;
int nSeg;
int magic;
int i;
int b;

    text = false;
    prot = 0;
    minRecs = 0;
    magic = 0;
    place = -1;
    isLong = false;
    for( i = 1; (i < argc) && (argv[i][0] == '-'); ++i )
    {
        if( strcmp(argv[i], "-t") == 0 )
        {
            text = true;
        }
        else if( strcmp(argv[i], "-p") == 0 )
        {
            prot |= ZDFPW;
        }
        else if( strcmp(argv[i], "-s") == 0 )
        {
            // -s is accepted and does nothing.
        }
        else if( (strcmp(argv[i], "-m") == 0) && ((i + 1) < argc) )
        {
            magic = strtol(argv[++i], &endP, 10);
            if( *endP || (magic < 1) || (magic > ZDMGMX) )
            {
                fprintf(stderr, "zeusdisk: -m takes a magic number of 1 to %d\n", ZDMGMX);
                return(2);
            }
        }
        else if( (strcmp(argv[i], "-r") == 0) && ((i + 1) < argc) )
        {
            minRecs = strtol(argv[++i], &endP, 10);
            if( *endP || (minRecs < 1) || (minRecs > (FILEMAXSEG * ZDSGR)) )
            {
                fprintf(stderr, "zeusdisk: -r takes 1 to %d records\n", (FILEMAXSEG * ZDSGR));
                return(2);
            }
        }
        else
        {
            usage();
            return(2);
        }
    }
    if( (argc - i) != 4 )
    {
        usage();
        return(2);
    }
    if( (minRecs > 0) && !text )
    {
        fprintf(stderr, "zeusdisk: -r is for a text, a binary file is one segment\n");
        return(2);
    }
    if( !upperName(argv[i + 1], charge, ZDACCH, "charge number")
        || !upperName(argv[i + 2], name, ZDACNM, "file name") )
    {
        return(2);
    }
    if( !diskOpen(dP, argv[i], dP->toolP) )
    {
        return(1);
    }
    acct = chargeAccount(dP, charge);
    if( (acct < 0) && (strcmp(charge, SYSCHARGE) != 0) )
    {
        fprintf(stderr, "zeusdisk: no account has charge number %s\n", charge);
        return(1);
    }
    if( findFile(dP, charge, name) )
    {
        fprintf(stderr, "zeusdisk: charge number %s already has a file %s\n", charge, name);
        return(1);
    }
    if( !(fileNo = freeFile(dP)) )
    {
        fprintf(stderr, "zeusdisk: the master file is full, %d files\n", ZDNFIL);
        return(1);
    }
    if( magic && magicFile(dP, magic) )
    {
        fprintf(stderr, "zeusdisk: a file already has magic number %d\n", magic);
        return(1);
    }
    if( !magic && !(magic = freeMagic(dP)) )
    {
        fprintf(stderr, "zeusdisk: every magic number is taken\n");
        return(1);
    }

    // The file's words are a text's directory and records, or a binary's directory and its
    // block.
    if( text )
    {
        if( !(chP = readHostText(argv[i + 3], &nChars)) )
        {
            return(1);
        }
        dataP = layoutText(chP, nChars, &recs);
        free(chP);
        if( !dataP )
        {
            return(1);
        }
        nWords = (recs * ZDRWD);
        length = nWords;
        recs = (recs < minRecs) ? minRecs : recs;
        fill = TEXTFILL;
    }
    else
    {
        if( !(banksP = calloc(TAPEBANKS, sizeof(BankImage)))
            || !(dataP = calloc((LONGRECS * ZDRWD), sizeof(Word))) )
        {
            fprintf(stderr, "zeusdisk: out of memory\n");
            free(banksP);
            return(1);
        }
        if( !readTape(argv[i + 3], banksP, &block) )
        {
            free(banksP);
            free(dataP);
            return(1);
        }
        bP = (banksP + block);
        if( (bP->used - 1) > ZDBTOP )
        {
            fprintf(stderr, "zeusdisk: %s reaches %o, past memo 39's %o\n", argv[i + 3],
                (bP->used - 1), ZDBTOP);
            free(banksP);
            free(dataP);
            return(1);
        }
        dataP[ZDBO1] = bP->low;
        dataP[ZDBO2] = (bP->used - 1);
        dataP[ZDBMK] = ZDBMV;
        length = (bP->used - bP->low);
        memcpy((dataP + ZDRWD), (bP->words + bP->low), (length * sizeof(Word)));
        blockRecs = (1 + ((length + ZDRWD - 1) / ZDRWD));
        if( (block == 0) && !putParts(argv[i + 3], banksP, dataP, blockRecs, &place) )
        {
            free(banksP);
            free(dataP);
            return(1);
        }
        free(banksP);
        isLong = ((place >= 0) && (blockRecs > ZDPTR));
        recs = isLong ? LONGRECS : BINRECS;
        nWords = (recs * ZDRWD);
        fill = 0;
    }
    nSeg = ((recs + ZDSGR - 1) / ZDSGR);
    if( (nSeg > FILEMAXSEG) || !allotExtent(dP, nSeg, &ext) )
    {
        free(dataP);
        return(1);
    }
    if( place >= 0 )
    {
        placeParts(&ext, dataP, place, isLong);
    }
    if( !writeFileData(dP, &ext, dataP, nWords, fill) || !writeAllot(dP, ext.module) )
    {
        free(dataP);
        return(1);
    }
    free(dataP);

    // The control record is written last, so the file appears only when its records are there.
    fP = fcrP(dP, fileNo);
    memset(fP, 0, (ZDFCW * sizeof(Word)));
    putSixName((fP + ZDFNM), 4, name);
    fP[ZDFUS] = ((ZDFMK << 12) | (ext.module << 6) | ext.nBlock);
    fP[ZDFNR] = (nSeg * ZDSGR);
    for( b = 0; b < ext.nBlock; ++b )
    {
        fP[ZDFBK + b] = ((ext.first[b] << 6) | ext.count[b]);
    }
    hostClock(&date, &time);
    fP[ZDFAD] = date;
    fP[ZDFAT] = time;
    fP[ZDFCD] = date;
    fP[ZDFCT] = time;
    fP[ZDFJB] = ZDFJH;
    putSixName((fP + ZDFCN), 6, ((acct < 0) ? SYSCHARGE : dP->acct[acct].name));
    putSixName((fP + ZDFCG), 2, charge);
    fP[ZDFPR] = prot;
    fP[ZDFLH] = ((length >> 18) & WORDMASK);
    fP[ZDFLL] = (length & WORDMASK);
    fP[ZDFMG] = magic;
    if( !countRecord(dP, fileNo) || !writeFcr(dP, fileNo) )
    {
        return(1);
    }
    printf("file %d, magic number %d, %s of charge number %s, %lo words in %d segments on "
        "module %d\n", fileNo, magic, name, charge, length, nSeg, ext.module);
    return(0);
}

// Carries out zeusdisk get [-w] image charge name hostfile.
// Returns 0 on success, 1 on a failure, 2 for a usage error.
static int
cmdGet(Disk *dP, int argc, char **argv)
{
Extent ext;
Word *fP;
Word *dataP;
FILE *outfP;
char name[ZDACNM + 1];
char charge[ZDACCH + 1];
long recs;
long nWords;
long r;
int fileNo;
int rslt;
int i;
int w;
bool raw;
bool text;
bool tape;

    rslt = 0;
    raw = false;
    for( i = 1; (i < argc) && (argv[i][0] == '-') && argv[i][1]; ++i )
    {
        if( strcmp(argv[i], "-w") != 0 )
        {
            usage();
            return(2);
        }
        raw = true;
    }
    if( (argc - i) != 4 )
    {
        usage();
        return(2);
    }
    if( !upperName(argv[i + 1], charge, ZDACCH, "charge number")
        || !upperName(argv[i + 2], name, ZDACNM, "file name") )
    {
        return(2);
    }
    if( !diskOpen(dP, argv[i], dP->toolP) )
    {
        return(1);
    }
    if( !(fileNo = findFile(dP, charge, name)) )
    {
        fprintf(stderr, "zeusdisk: charge number %s has no file %s\n", charge, name);
        return(1);
    }
    fP = fcrP(dP, fileNo);
    fcrExtent(fP, &ext);
    text = false;
    tape = false;
    nWords = 0;
    if( raw )
    {
        recs = extentRecords(&ext);
    }
    else if( extentRecords(&ext) > 0 )
    {
        recs = 1;               // its directory, a text's, a binary's or a tape's
    }
    else
    {
        fprintf(stderr, "zeusdisk: file %s has no records\n", name);
        return(1);
    }
    if( !(dataP = readFileData(dP, &ext, recs)) )
    {
        return(1);
    }
    if( !raw && (dataP[ZTDMK] == ZTDMV) )
    {
        text = true;
    }
    else if( !raw && (dataP[ZDBMK] == ZDBMV) && (dataP[ZDBO1] <= dataP[ZDBO2])
        && (dataP[ZDBO2] <= ZDBTOP) )
    {
        recs = (1 + ((dataP[ZDBO2] - dataP[ZDBO1] + ZDRWD) / ZDRWD));
        free(dataP);
        if( !(dataP = readFileData(dP, &ext, recs)) )
        {
            return(1);
        }
    }
    else if( !raw && (dataP[ZDTMK] == ZDTMV) )
    {
        tape = true;
        nWords = dataP[ZDTCT];
        recs = ((ZDTFR - 1) + ((nWords + ZDRWD - 1) / ZDRWD));
        free(dataP);
        if( (nWords == 0) || (recs > extentRecords(&ext)) )
        {
            fprintf(stderr, "zeusdisk: tape %s does not hold the %lo words its directory gives\n",
                name, nWords);
            return(1);
        }
        if( !(dataP = readFileData(dP, &ext, recs)) )
        {
            return(1);
        }
    }
    else if( !raw && (dataP[ZDTMK] == ZDTMH) )
    {
        fprintf(stderr, "zeusdisk: tape %s was not finished, which only -w gets\n", name);
        free(dataP);
        return(1);
    }
    else if( !raw )
    {
        fprintf(stderr, "zeusdisk: file %s is not a text, a binary or a tape, which only -w "
            "gets\n", name);
        free(dataP);
        return(1);
    }
    if( strcmp(argv[i + 3], "-") == 0 )
    {
        outfP = stdout;
    }
    else if( !(outfP = fopen(argv[i + 3], "w")) )
    {
        perror(argv[i + 3]);
        free(dataP);
        return(1);
    }

    if( raw )
    {
        for( r = 0; r < recs; ++r )
        {
            for( w = 0; w < ZDRWD; ++w )
            {
                fprintf(outfP, "%ld %03o %06o\n", (r + 1), w, dataP[(r * ZDRWD) + w]);
            }
        }
    }
    else if( text )
    {
        if( !getText(dP, &ext, outfP) )
        {
            rslt = 1;
        }
    }
    else if( tape )
    {
        if( !putTape((dataP + ((ZDTFR - 1) * ZDRWD)), nWords, outfP) )
        {
            rslt = 1;
        }
    }
    else
    {
        fprintf(outfP, "o1 %04o\no2 %04o\n", dataP[ZDBO1], dataP[ZDBO2]);
        for( w = dataP[ZDBO1]; w <= (int)dataP[ZDBO2]; ++w )
        {
            fprintf(outfP, "%04o %06o\n", w, dataP[ZDRWD + (w - dataP[ZDBO1])]);
        }
    }
    free(dataP);
    if( (outfP != stdout) && (fclose(outfP) != 0) )
    {
        perror(argv[i + 3]);
        return(1);
    }
    return(rslt);
}

// Carries out zeusdisk delete image charge name.
// Returns 0 on success, 1 on a failure, 2 for a usage error.
static int
cmdDelete(Disk *dP, int argc, char **argv)
{
Extent ext;
Word *fP;
char name[ZDACNM + 1];
char charge[ZDACCH + 1];
int fileNo;

    if( argc != 4 )
    {
        usage();
        return(2);
    }
    if( !upperName(argv[2], charge, ZDACCH, "charge number")
        || !upperName(argv[3], name, ZDACNM, "file name") )
    {
        return(2);
    }
    if( !diskOpen(dP, argv[1], dP->toolP) )
    {
        return(1);
    }
    if( !(fileNo = findFile(dP, charge, name)) )
    {
        fprintf(stderr, "zeusdisk: charge number %s has no file %s\n", charge, name);
        return(1);
    }

    // The control record goes first, so a failure leaves segments in use, never a file
    // whose segments are free.
    fP = fcrP(dP, fileNo);
    fcrExtent(fP, &ext);
    memset(fP, 0, (ZDFCW * sizeof(Word)));
    if( !writeFcr(dP, fileNo) )
    {
        return(1);
    }
    freeExtent(dP, &ext);
    return(writeAllot(dP, ext.module) ? 0 : 1);
}

// Carries out zeusdisk list image.
// Returns 0 on success, 1 on a failure, 2 for a usage error.
static int
cmdList(Disk *dP, int argc, char **argv)
{
Extent ext;
Word rec[ZDRWD];
Word *fP;
Word *eP;
char date[32];
char name[ZDACNM + 1];
char charge[ZDACCH + 1];
char creator[(3 * 6) + 1];
long length;
long n;
int i;
int b;
int m;
const char *kindP;

    if( argc != 2 )
    {
        usage();
        return(2);
    }
    if( !diskOpen(dP, argv[1], dP->toolP) )
    {
        return(1);
    }
    fmtDate(dP->label[ZDLDT], dP->label[ZDLTM], date);
    printf("Zeus disk %s, made %s\n", dP->patternP, date);

    printf("\naccounts, %d of %d\n", liveAccounts(dP), ZDNACC);
    for( i = 0; i < dP->nAcct; ++i )
    {
        if( strcmp(dP->acct[i].name, GONE) == 0 )
        {
            printf("%3d removed\n", i);
            continue;
        }
        if( !readSegRecord(dP, 0, (ZDWSG + i), 1, rec) )
        {
            return(1);
        }
        printf("%3d %-12s %-6s ", i, dP->acct[i].name, dP->acct[i].charge);
        if( rec[ZDHWD] == 0 )
        {
            printf("no world\n");
        }
        else
        {
            printf("world of %o words, pc %06o\n", rec[ZDHWD], rec[ZDHPC]);
        }
    }

    printf("\nfiles\n");
    for( i = 1; i <= ZDNFIL; ++i )
    {
        fP = fcrP(dP, i);
        if( ((fP[ZDFUS] >> 12) & 077) != ZDFMK )
        {
            continue;
        }
        fcrExtent(fP, &ext);
        getSixName((fP + ZDFNM), 4, name);
        getSixName((fP + ZDFCG), 2, charge);
        getSixName((fP + ZDFCN), 6, creator);
        kindP = "?";
        if( (extentRecords(&ext) > 0) && fileRecord(&ext, 1, &b, &m) )
        {
            if( !readSegRecord(dP, ext.module, b, m, rec) )
            {
                return(1);
            }
            if( rec[ZTDMK] == ZTDMV )
            {
                kindP = "PHILCO";
            }
            else if( rec[ZDBMK] == ZDBMV )
            {
                kindP = "BIN";
            }
            else if( rec[ZDTMK] == ZDTMV )
            {
                kindP = "TAPE";
            }
        }
        length = ((((long)fP[ZDFLH]) << 18) | fP[ZDFLL]);
        fmtDate(fP[ZDFCD], fP[ZDFCT], date);
        printf("%3d %3d %-12s %-6s %-6s %c %7lo words %4d records, made %s by %s",
            i, fP[ZDFMG], name, charge, kindP, ((fP[ZDFPR] & ZDFPW) ? 'p' : '-'),
            length, fP[ZDFNR], date, creator);
        if( fP[ZDFJB] != ZDFJH )
        {
            printf(" as user %o", fP[ZDFJB]);
        }
        fmtDate(fP[ZDFAD], fP[ZDFAT], date);
        printf(", used %s\n    module %d, blocks", date, ext.module);
        for( b = 0; b < ext.nBlock; ++b )
        {
            printf(" %o+%o", ext.first[b], ext.count[b]);
        }
        printf("\n");
    }

    printf("\nfree segments");
    for( m = 0; m < ZDMODS; ++m )
    {
        printf(", module %d %d", m, freeSegs(dP, m));
    }
    printf("\n");

    n = dP->label[ZDLNA];
    printf("\naccounting, %ld entries\n", n);
    if( n > (ZDAFN * ZDAER) )
    {
        n = (ZDAFN * ZDAER);
    }
    for( i = 0; i < n; ++i )
    {
        if( ((i % ZDAER) == 0) && !readArea(dP, (ZDAF + (i / ZDAER)), rec) )
        {
            return(1);
        }
        eP = (rec + ((i % ZDAER) * ZDAEW));
        if( (unpackString(eP, ZDACG, ZDANM, name, ZDACNM) < 0)
            || (unpackString((eP + ZDACG), (ZDAMN - ZDACG), 0, charge, ZDACCH) < 0) )
        {
            strcpy(name, "?");
            strcpy(charge, "?");
        }
        fmtDate(eP[ZDADT], eP[ZDATM], date);
        printf("%4d %-12s %-6s user %2o, console %o, %d minutes, run %d.%03d s, out %s\n",
            (i + 1), name, charge, eP[ZDAUS], eP[ZDACO], eP[ZDAMN], eP[ZDASC], eP[ZDAMS],
            date);
    }
    return(0);
}
