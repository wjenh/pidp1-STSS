/*
 * passtape assembles a PASS text on the host.
 * It writes the program as the read-in tape that zeusdisk put takes, so a program written in PASS
 * goes on a Zeus disk with no emulator.
 *
 * Usage: passtape srcdir text tape [--words]
 * where:
 * srcdir  - the directory of Zeus's am1 sources.
 *           zeus.ah, zeuspass.am1 and zeusrvts.am1 there give PASS's permanent names and their
 *           values, and zeuschars.am1 the characters' codes and the names of those typed as @ and a
 *           name.
 * text    - the PASS text, in ASCII, as zeusdisk put -t takes it.
 *           A form feed is a page mark.
 * tape    - the tape to write
 * --words - prints each address and word, in octal
 *
 * The text is in PASS's language, which zeuspass.am1's header describes.
 * This file reads the statements, with their macros and repeats, as PASS does, and passmodel's
 * model of PASS assembles them, so the words and their places are PASS's, literals among them.
 * PASS's limits on a macro's parameters, a call's arguments and a list's names hold here.
 * Its room for symbols, forward references and macros' texts does not, but for texts within texts.
 *
 * An error is printed as PASS types it, the code, the page and the line.
 * An error in the form of a statement ends the reading and is the only one printed.
 * No tape is written then.
 * The exit status is 0 when the tape was written and 1 when it was not.
 *
 * Revision history:
 *
 * 24-Dec-2026 Claude initial version
 * 27-Dec-2026 Claude passmodel.c's arithmetic is signed, and gives 0 and -0 where PASS does
 * 27-Dec-2026 Claude all of PASS's language, macros and repeats among it, and the text read as
 *             PASS reads it, a character at a time
 * 27-Dec-2026 Claude the comments cleaned for release
 *
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "passmodel.h"

#define TAPEEND 0400000                 // the tape's last word, with the start
#define EIGHTHHOLE 0200                 // punched in every line of a read-in tape

#define CODES 0200                      // the characters' codes, with their case
#define CODEMASK 077                    // a code without its case
#define NOCODE 0400000                  // zeuschars.am1's mark of a character with no code
#define NAMELETTERS 3                   // the letters of an @ name at most
#define RETURN 073
#define TAB 071
#define PAGEMARK 01000                  // a form feed
#define TEXTEND 02000                   // the end of the text in hand
#define PARAMETER 04000                 // a parameter's place in a macro's text, plus its number
#define NOCHARACTER 010000              // a body's opening when it can have none in it
#define UPPERLESS 0105                  // the upper case's <, a comment too

// PASS's limits.
// More is an error there too.
#define PARAMSMAX 15                    // a macro's parameters, zeuspass.am1's PARG
#define ARGCODESMAX 158                 // the characters of a call's arguments and their commas
#define WORDMAX 24                      // the characters kept of a word in a macro's text
#define LISTMAX 10                      // the names a list of INTEGER or ARRAY holds at once
#define TEXTSMAX 27                     // the texts within one another

#define PLACELINES (1 << 20)            // a place is its page times this, plus its line

typedef struct
{
    int *itemsP;
    int count;
    int max;
} Codes;

// A macro's or a repeat's text being read, and what goes on when it ends.
typedef struct Frame
{
    Codes codes;
    int at;
    Value times;                        // left, the one in hand among them
    int saved;                          // the character after the call
    struct Frame *outerP;
} Frame;

typedef enum
{
    TOKEN_NAME,
    TOKEN_NUMBER,
    TOKEN_MARK,
    TOKEN_END,                          // of a statement
    TOKEN_EOF,
} TokenKind;

typedef enum
{
    WORD_NONE,
    WORD_LETTER,
    WORD_DIGIT,
    WORD_DOT,
    WORD_GREEK,
} WordClass;

typedef struct
{
    Tool *toolP;
    const char *pathP;
    Model *mP;
    Names names;                        // the @ names and their codes
    int asciiCodes[CODES];
    Codes source;
    int at;
    Frame *frameP;                      // the innermost text being read, NULL in the source
    int depth;
    bool hold;                          // the text in hand ends without what is outside it going on
    int c;                              // the next character
    int radix;
    int page;                           // the next character's place in the source
    int row;
    bool ended;                         // the program's END is read

    TokenKind kind;                     // the token in hand
    const char *textP;                  // a name's six characters, or a number in octal
    int mark;                           // a mark's character, or a statement's end
    bool up;                            // a ^ before the name
} Reader;

typedef enum
{
    KEY_NONE,
    KEY_BEGIN,
    KEY_END,
    KEY_DECIMAL,
    KEY_OCTAL,
    KEY_COMMENT,
    KEY_EXPUNGE,
    KEY_ORG,
    KEY_SETTOP,
    KEY_GLOBAL,
    KEY_ARRAY,
    KEY_SYMSET,
    KEY_REPEAT,
} Keyword;

// The keywords as PASS keeps them, six characters.
static const struct
{
    const char *nameP;
    Keyword keyword;
} keywords[] =
{
    { "BEGIN", KEY_BEGIN }, { "END", KEY_END }, { "DECIMA", KEY_DECIMAL },
    { "OCTAL", KEY_OCTAL }, { "COMMEN", KEY_COMMENT }, { "EXPUNG", KEY_EXPUNGE },
    { "ORG", KEY_ORG }, { "SETTOP", KEY_SETTOP }, { "GLOBAL", KEY_GLOBAL },
    { "ARRAY", KEY_ARRAY }, { "INTEGE", KEY_ARRAY }, { "SYMSET", KEY_SYMSET },
    { "REPEAT", KEY_REPEAT },
};

// The Greek letters alpha, delta, epsilon, pi and lambda have codes 110 to 114.
// The model has each as a small letter, which no other name has.
static const char greek[] = "adepl";
static const char *greekNames[] = { "ALP", "DEL", "EPS", "PI", "LAM" };

static void usage(void);
static void permanentValues(Tool *toolP, const char *srcDirP, Names *namesP);
static void readCodes(Reader *rP, const char *srcDirP);
static void readSource(Reader *rP);
static void readStatement(Reader *rP);
static Model *assemble(Tool *toolP, const char *srcDirP, const char *pathP);
static void writeTape(Tool *toolP, const Model *mP, const char *pathP);

int
main(int argc, char **argv)
{
Tool tool = { "passtape", NULL };
Model *mP;
int i;

    if( (argc < 4) || (argc > 5) || ((argc == 5) && (strcmp(argv[4], "--words") != 0)) )
    {
        usage();
        return(1);
    }
    mP = assemble(&tool, argv[1], argv[2]);
    writeTape(&tool, mP, argv[3]);
    if( argc == 5 )
    {
        for( i = 0; i < BLOCKWORDS; ++i )
        {
            if( mP->have[i] )
            {
                printf("%04o %06o\n", (unsigned)i, (unsigned)mP->words[i]);
            }
        }
    }
    toolDone(&tool);
    return(0);
}

// Prints the usage summary to stderr.
static void
usage(void)
{
    fprintf(stderr,
        "usage: passtape srcdir text tape [--words]\n"
        "Assembles a PASS text into the tape zeusdisk put takes.\n"
        "srcdir is the directory of Zeus's am1 sources, where PASS's names are read.\n"
        "--words prints each address and word, in octal.\n"
        "An error is printed with its page and line, and then no tape is written.\n");
}

// Reads PASS's permanent names and their values.
// Its tables come first, then memo 39's table for rstv, and a name's first entry counts.
// am1's other mnemonics are not among them, so a text that uses one is an error, as to PASS.
static void
permanentValues(Tool *toolP, const char *srcDirP, Names *namesP)
{
static const char *files[] = { "zeuspass.am1", "zeuspass.am1", "zeusrvts.am1" };
Defines defines = { NULL, 0, 0 };
PassEntry entry;
char *cursorP;
const char *lineP;
const char *textP;
bool found;
int i;

    readDefines(toolP, srcDirP, "zeus.ah", &defines);

    // PASS's calls are the first reading of zeuspass.am1, and its other names the second.
    for( i = 0; i < 3; ++i )
    {
        cursorP = readFile(toolP, poolPrint(toolP, "%s/%s", srcDirP, files[i]), NULL);
        while( (lineP = nextLine(&cursorP)) )
        {
            if( i == 0 )
            {
                found = scanPassCall(toolP, lineP, &entry);
            }
            else
            {
                found = (scanPassEntry(toolP, lineP, &entry) && entry.alone
                    && ((i == 1) || ((entry.words == 2) && (entry.valueP[0] == '0'))));
            }
            if( !found )
            {
                continue;
            }
            textP = entry.valueP;
            if( (*textP == 'Z') && !(textP = defineGet(&defines, textP)) )
            {
                toolFail(toolP, "%s is not in zeus.ah", entry.valueP);
            }
            namesSet(toolP, namesP, entry.nameP, evalAm1(toolP, textP, &defines), false);
        }
    }
    if( namesP->count < PASSNAMESMIN )
    {
        toolFail(toolP, "only %d permanent names found in PASS's tables", namesP->count);
    }
}

// Prints what is wrong at the statement being read, and ends the program.
static void __attribute__((noreturn))
readerFail(const Reader *rP, const char *whatP)
{
    toolFail(rP->toolP, "%s: %s %d %d", rP->pathP, whatP, (rP->mP->line / PLACELINES),
        (rP->mP->line % PLACELINES));
}

static void
codesAdd(Tool *toolP, Codes *codesP, int code)
{
    codesP->itemsP = poolGrow(toolP, codesP->itemsP, codesP->count, &codesP->max,
        sizeof(*codesP->itemsP));
    codesP->itemsP[codesP->count++] = code;
}

// -- the characters

// Reads the characters' codes from zeuschars.am1.
// Its table zatp gives an ASCII character's code, and zpnm the names, each a word of letters, six
// bits each from the left with A 1, and its code.
static void
readCodes(Reader *rP, const char *srcDirP)
{
char name[NAMELETTERS + 1];
char *cursorP;
const char *lineP;
char *endP;
Value word;
Value code;
int table;
int n;
int shift;
int length;

    cursorP = readFile(rP->toolP, poolPrint(rP->toolP, "%s/zeuschars.am1", srcDirP), NULL);
    table = 0;
    n = 0;
    while( (lineP = nextLine(&cursorP)) )
    {
        if( isWordChar(*lineP) )
        {
            table = ((strcmp(lineP, "zatp,") == 0) ? 1:((strcmp(lineP, "zpnm,") == 0) ? 2:0));
            continue;
        }
        lineP = skipBlanks(lineP);
        while( table && (*lineP >= '0') && (*lineP <= '7') )
        {
            word = strtol(lineP, &endP, 8);
            lineP = (endP + strspn(endP, "; "));
            if( table == 1 )
            {
                if( n < CODES )
                {
                    rP->asciiCodes[n] = (int)word;
                }
                ++n;
                continue;
            }
            code = strtol(lineP, &endP, 8);
            lineP = endP;
            length = 0;
            for( shift = (6 * (NAMELETTERS - 1)); shift >= 0; shift -= 6 )
            {
                if( (word >> shift) & CODEMASK )
                {
                    name[length++] = (char)('@' + ((word >> shift) & CODEMASK));
                }
            }
            namesSet(rP->toolP, &rP->names, poolString(rP->toolP, name, (size_t)length), code,
                false);
        }
    }
    if( (n != CODES) || !rP->names.count )
    {
        toolFail(rP->toolP, "the character tables of %s/zeuschars.am1 cannot be read", srcDirP);
    }
}

// Returns the code of the @ name at *atPP, in either case, and moves past it, or NOCODE when the
// letters there begin no name.
static int
namedCode(const Reader *rP, const char **atPP)
{
Value code;
int length;

    for( length = 1; length <= NAMELETTERS; ++length )
    {
        if( !isWordChar((*atPP)[length - 1]) )
        {
            break;
        }
        if( namesGet(&rP->names, upperString(rP->toolP, *atPP, (size_t)length), &code) )
        {
            *atPP += length;
            return((int)code);
        }
    }
    return(NOCODE);
}

// Reads the text as PASS's characters, as zeusdisk put -t makes them.
// A line's end is RETURN, and a form feed PAGEMARK, with a line feed right after it dropped.
static void
readSource(Reader *rP)
{
const char *atP;
const char *endP;
const char *whatP;
size_t length;
int page;
int row;
int column;
int code;
int c;

    atP = readFile(rP->toolP, rP->pathP, &length);
    endP = (atP + length);
    page = 1;
    row = 1;
    column = 0;
    whatP = NULL;
    while( (atP < endP) && !whatP )
    {
        c = (unsigned char)*atP++;
        if( c > 0177 )
        {
            toolFail(rP->toolP, "%s: a character that is not ASCII", rP->pathP);
        }
        if( (c == '\r') && (atP < endP) && (*atP == '\n') )
        {
            continue;
        }
        if( c == '\f' )
        {
            codesAdd(rP->toolP, &rP->source, PAGEMARK);
            atP += (((endP - atP) > 1) && (*atP == '\r') && (atP[1] == '\n'));
            atP += ((atP < endP) && (*atP == '\n'));
            ++page;
            row = 1;
            column = 0;
            continue;
        }
        code = ((c == '@') ? namedCode(rP, &atP):rP->asciiCodes[c]);
        codesAdd(rP->toolP, &rP->source, code);
        if( code == NOCODE )
        {
            whatP = ((c == '@') ? "an @ that names no character":"a character with no code");
        }
        else if( code == RETURN )
        {
            ++row;
            column = 0;
        }
        else if( ++column > PASSLINEMAX )
        {
            whatP = poolPrint(rP->toolP, "a line over %d characters", PASSLINEMAX);
        }
    }
    if( whatP )
    {
        toolFail(rP->toolP, "%s: %s %d %d", rP->pathP, whatP, page, row);
    }
    if( column )
    {
        codesAdd(rP->toolP, &rP->source, RETURN);
    }
}

// Ends the text in hand, and returns the character that comes next.
// A text with times left is begun again, a return between.
// Otherwise what was outside it goes on.
static int
endOfText(Reader *rP)
{
int c;

    do
    {
        if( --rP->frameP->times > 0 )
        {
            rP->frameP->at = 0;
            return(RETURN);
        }
        c = rP->frameP->saved;
        rP->frameP = rP->frameP->outerP;
        --rP->depth;
    }
    while( (c == TEXTEND) && rP->frameP );
    return(c);
}

// Moves to the next character, and counts the line or the page of the source it leaves.
// The end of the source is TEXTEND, and so is the end of any other text while hold is set.
static void
nextCode(Reader *rP)
{
Frame *frameP;

    if( rP->c == TEXTEND )
    {
        return;
    }
    if( !(frameP = rP->frameP) )
    {
        if( rP->c == PAGEMARK )
        {
            ++rP->page;
            rP->row = 1;
        }
        else if( rP->c == RETURN )
        {
            ++rP->row;
        }
        rP->c = ((rP->at < rP->source.count) ? rP->source.itemsP[rP->at++]:TEXTEND);
        return;
    }
    if( frameP->at < frameP->codes.count )
    {
        rP->c = frameP->codes.itemsP[frameP->at++];
        return;
    }
    rP->c = (rP->hold ? TEXTEND:endOfText(rP));
}

// Ends the reading of a text held to its end.
// What is outside it goes on when it is at its end.
static void
release(Reader *rP)
{
    rP->hold = false;
    if( (rP->c == TEXTEND) && rP->frameP )
    {
        rP->c = endOfText(rP);
    }
}

// Begins a macro's or a repeat's text.
// The first character read is a space.
static void
beginText(Reader *rP, const Codes *codesP, Value times)
{
Frame *frameP;

    if( ++rP->depth > TEXTSMAX )
    {
        readerFail(rP, "STO");
    }
    frameP = poolGet(rP->toolP, sizeof(*frameP));
    frameP->codes = *codesP;
    frameP->times = times;
    frameP->saved = rP->c;
    frameP->outerP = rP->frameP;
    rP->frameP = frameP;
    rP->hold = false;
    rP->c = 0;
}

static void
skipSpaces(Reader *rP)
{
    while( (rP->c == 0) || (rP->c == TAB) )
    {
        nextCode(rP);
    }
}

// Returns true when the next character begins a comment, a < in either case.
static bool
isComment(const Reader *rP)
{
    return((rP->c == rP->asciiCodes['<']) || (rP->c == UPPERLESS));
}

// Moves to the return that ends a comment's line, or to the text's end.
static void
skipLine(Reader *rP)
{
    while( (rP->c != RETURN) && (rP->c != TEXTEND) )
    {
        nextCode(rP);
    }
}

// Returns what the next character is in a word.
static WordClass
classOf(int c)
{
int low;

    low = (c & CODEMASK);
    if( (low >= 022) && (low <= 053) )
    {
        return(WORD_LETTER);
    }
    if( (c >= 010) && (c <= 021) )
    {
        return(WORD_DIGIT);
    }
    if( (c >= 0110) && (c <= 0114) )
    {
        return(WORD_GREEK);
    }
    return((c == 075) ? WORD_DOT:WORD_NONE);
}

// -- macros and repeats

// Reads the word at the next character. nameP gets its first six characters as the model has them,
// and codesP its characters.
static void
readWord(Reader *rP, char *nameP, Codes *codesP)
{
WordClass kind;
int length;

    length = 0;
    while( (kind = classOf(rP->c)) )
    {
        if( length < PASSNAMEMAX )
        {
            switch( kind )
            {
                case WORD_LETTER:
                    nameP[length++] = (char)('A' + (rP->c & CODEMASK) - 022);
                    break;
                case WORD_DIGIT:
                    nameP[length++] = (char)('0' + rP->c - 010);
                    break;
                case WORD_GREEK:
                    nameP[length++] = greek[rP->c - 0110];
                    break;
                default:
                    nameP[length++] = '.';
                    break;
            }
        }
        codesAdd(rP->toolP, codesP, rP->c);
        nextCode(rP);
    }
    nameP[length] = 0;
}

// Ends the program for a character out of place in a definition or a repeat.
// At the text's end the error is EOF, else ICH.
static void __attribute__((noreturn))
badText(const Reader *rP)
{
    readerFail(rP, ((rP->c == TEXTEND) ? "EOF":"ICH"));
}

// Adds the next character to a text, a page mark as a space, and moves on.
static void
copyCode(Reader *rP, Codes *codesP)
{
    codesAdd(rP->toolP, codesP, (((rP->c == PAGEMARK) || (rP->c == TEXTEND)) ? 0:rP->c));
    nextCode(rP);
}

// Adds a string to a text, its " and the three characters after it.
static void
copyString(Reader *rP, Codes *codesP)
{
int i;

    for( i = 0; i < 4; ++i )
    {
        copyCode(rP, codesP);
    }
}

// Reads a body from the next character to its closing one, and leaves that one next.
// An opening character inside it opens another body.
// Comments and &s are left out, and a word that is a parameter's name becomes PARAMETER and its
// number.
static void
readBody(Reader *rP, int opening, int closing, const Strings *paramsP, Codes *bodyP)
{
Codes word;
char name[PASSNAMEMAX + 1];
int depth;
int i;

    depth = 1;
    for( ;; )
    {
        if( (rP->c == closing) && (--depth == 0) )
        {
            return;
        }
        if( rP->c == TEXTEND )
        {
            if( closing == RETURN )
            {
                return;
            }
            badText(rP);
        }
        if( isComment(rP) )
        {
            skipLine(rP);
        }
        else if( rP->c == rP->asciiCodes['&'] )
        {
            nextCode(rP);
        }
        else if( rP->c == rP->asciiCodes['"'] )
        {
            copyString(rP, bodyP);
        }
        else if( classOf(rP->c) )
        {
            memset(&word, 0, sizeof(word));
            readWord(rP, name, &word);
            for( i = 0; (i < paramsP->count) && (strcmp(paramsP->itemsP[i], name) != 0); ++i )
            {
                ;
            }
            if( i < paramsP->count )
            {
                codesAdd(rP->toolP, bodyP, (PARAMETER + i));
                continue;
            }
            for( i = 0; (i < word.count) && (i < WORDMAX); ++i )
            {
                codesAdd(rP->toolP, bodyP, word.itemsP[i]);
            }
        }
        else
        {
            depth += (rP->c == opening);
            copyCode(rP, bodyP);
        }
    }
}

// Returns the code of an @ name.
static int
codeOf(const Reader *rP, const char *nameP)
{
Value code;

    if( !namesGet(&rP->names, nameP, &code) )
    {
        toolFail(rP->toolP, "zeuschars.am1 has no @%s", nameP);
    }
    return((int)code);
}

// Reads a macro's definition, its { the next character, and gives the name its text.
static void
defineMacro(Reader *rP, const char *macroNameP)
{
Strings params = { NULL, 0, 0 };
Codes word = { NULL, 0, 0 };
Codes *bodyP;
char name[PASSNAMEMAX + 1];

    rP->hold = true;
    nextCode(rP);
    for( ;; )
    {
        skipSpaces(rP);
        if( rP->c == rP->asciiCodes[','] )
        {
            nextCode(rP);
            continue;
        }
        if( rP->c == rP->asciiCodes['}'] )
        {
            break;
        }
        if( !classOf(rP->c) )
        {
            badText(rP);
        }
        readWord(rP, name, &word);
        if( params.count == PARAMSMAX )
        {
            readerFail(rP, "SOV");
        }
        stringsAdd(rP->toolP, &params, poolString(rP->toolP, name, strlen(name)));
    }

    // Returns may come between the parameters and the body.
    do
    {
        nextCode(rP);
        skipSpaces(rP);
    }
    while( rP->c == RETURN );
    if( rP->c != codeOf(rP, "LEQ") )
    {
        badText(rP);
    }
    nextCode(rP);
    bodyP = poolGet(rP->toolP, sizeof(*bodyP));
    readBody(rP, codeOf(rP, "LEQ"), codeOf(rP, "GEQ"), &params, bodyP);
    nextCode(rP);
    modelMacro(rP->mP, macroNameP, bodyP);
    release(rP);
}

// Reads a repeat's text, after the comma, and begins it unless times is 0 or less.
static void
readRepeat(Reader *rP, Value times)
{
Strings none = { NULL, 0, 0 };
Codes body = { NULL, 0, 0 };

    rP->hold = true;
    skipSpaces(rP);
    if( rP->c == codeOf(rP, "LQ") )
    {
        nextCode(rP);
        readBody(rP, codeOf(rP, "LQ"), codeOf(rP, "RQ"), &none, &body);
        nextCode(rP);
    }
    else
    {
        readBody(rP, NOCHARACTER, RETURN, &none, &body);
    }
    if( times && (times <= (WORDMASK >> 1)) )
    {
        beginText(rP, &body, times);
        return;
    }
    release(rP);
}

// Reads a call's arguments, its { the next character, and begins the macro's text with them in it.
// A comma or a } inside { } or in a string ends no argument.
// One not given is empty, and one too many is dropped.
static void
callMacro(Reader *rP, const Codes *bodyP)
{
Codes args[PARAMSMAX + 1];
Codes text = { NULL, 0, 0 };
const Codes *argP;
int depth;
int total;
int n;
int i;
int k;

    // The last of args takes all past the ones a macro can have.
    memset(args, 0, sizeof(args));
    rP->hold = true;
    depth = 0;
    total = 0;
    n = 0;
    nextCode(rP);
    skipSpaces(rP);
    for( ;; )
    {
        if( rP->c == TEXTEND )
        {
            readerFail(rP, "EOF");
        }
        if( rP->c == rP->asciiCodes['"'] )
        {
            copyString(rP, &args[n]);
        }
        else if( isComment(rP) )
        {
            skipLine(rP);
        }
        else if( (rP->c == rP->asciiCodes[',']) && !depth )
        {
            n += (n < PARAMSMAX);
            ++total;
            nextCode(rP);
            skipSpaces(rP);
        }
        else
        {
            depth += ((rP->c == rP->asciiCodes['{']) - (rP->c == rP->asciiCodes['}']));
            if( depth < 0 )
            {
                break;
            }
            copyCode(rP, &args[n]);
        }
    }
    nextCode(rP);
    for( i = 0; i <= PARAMSMAX; ++i )
    {
        total += args[i].count;
    }
    if( total > ARGCODESMAX )
    {
        readerFail(rP, "SOV");
    }

    for( i = 0; i < bodyP->count; ++i )
    {
        if( bodyP->itemsP[i] < PARAMETER )
        {
            codesAdd(rP->toolP, &text, bodyP->itemsP[i]);
            continue;
        }
        argP = &args[bodyP->itemsP[i] - PARAMETER];
        for( k = 0; k < argP->count; ++k )
        {
            codesAdd(rP->toolP, &text, argP->itemsP[k]);
        }
    }
    beginText(rP, &text, 1);
}

// -- the tokens

// Returns a number with one digit more, as PASS makes it in 18 bits.
static Value
digitAdd(Value value, int radix, int digit)
{
    if( radix != 10 )
    {
        return(((value * radix) + digit) & WORDMASK);
    }
    value = onesAdd(((value << 2) & WORDMASK), value);
    return(onesAdd(((value << 1) & WORDMASK), digit));
}

static void
giveNumber(Reader *rP, Value value)
{
    rP->kind = TOKEN_NUMBER;
    rP->textP = poolPrint(rP->toolP, "%o", (unsigned)value);
}

// Makes the number of a word of digits the token in hand.
static void
digitsNumber(Reader *rP, const Codes *codesP, int radix)
{
Value value;
bool bad;
int digit;
int i;

    value = 0;
    bad = false;
    for( i = 0; i < codesP->count; ++i )
    {
        digit = (codesP->itemsP[i] - 010);
        bad = (bad || (digit >= radix));
        value = digitAdd(value, radix, digit);
    }
    if( bad )
    {
        readerFail(rP, "DTB");
    }
    giveNumber(rP, value);
}

// Reads the $ at the next character, its radix and the number after it.
static void
readRadix(Reader *rP)
{
Codes digits = { NULL, 0, 0 };
int letter;
int radix;

    nextCode(rP);
    letter = ('A' + (rP->c & CODEMASK) - 022);
    radix = ((letter == 'O') ? 8:((letter == 'D') ? 10:((letter == 'B') ? 2:0)));
    if( radix )
    {
        nextCode(rP);
        skipSpaces(rP);
    }
    if( !radix || (classOf(rP->c) != WORD_DIGIT) )
    {
        readerFail(rP, "ICH");
    }
    for( ; classOf(rP->c) == WORD_DIGIT; nextCode(rP) )
    {
        codesAdd(rP->toolP, &digits, rP->c);
    }
    digitsNumber(rP, &digits, radix);
}

// Reads a string, the three characters after the " at the next character, as a number.
static void
readString(Reader *rP)
{
Value value;
int i;

    value = 0;
    for( i = 0; i < 3; ++i )
    {
        nextCode(rP);
        value = ((value << 6) | (rP->c & CODEMASK));
    }
    nextCode(rP);
    giveNumber(rP, value);
}

static void
giveMark(Reader *rP, TokenKind kind, int mark)
{
    rP->kind = kind;
    rP->mark = mark;
}

// Reads the word at the next character.
// It is a name when one of its first six characters is a letter, a number when all of it is digits,
// and the location when it is a dot.
// Returns false for a macro's call, whose text is then begun.
static bool
readWordToken(Reader *rP)
{
Codes word = { NULL, 0, 0 };
char name[PASSNAMEMAX + 1];
const Codes *bodyP;
int i;

    readWord(rP, name, &word);
    if( strcmp(name, ".") == 0 )
    {
        giveMark(rP, TOKEN_MARK, word.itemsP[0]);
        return(true);
    }
    for( i = 0; (i < word.count) && (classOf(word.itemsP[i]) == WORD_DIGIT); ++i )
    {
        ;
    }
    if( i == word.count )
    {
        if( rP->up )
        {
            readerFail(rP, "IDF");
        }
        digitsNumber(rP, &word, rP->radix);
        return(true);
    }
    if( strspn(name, ".0123456789") == strlen(name) )
    {
        readerFail(rP, "ICH");
    }
    skipSpaces(rP);
    if( rP->c == rP->asciiCodes['{'] )
    {
        if( !(bodyP = modelFindMacro(rP->mP, name)) )
        {
            readerFail(rP, "ICH");
        }
        callMacro(rP, bodyP);
        return(false);
    }
    rP->kind = TOKEN_NAME;
    rP->textP = poolString(rP->toolP, name, strlen(name));
    return(true);
}

// Reads the next token.
// A macro's call is the first token of its text.
static void
readToken(Reader *rP)
{
    rP->up = false;
    for( ;; )
    {
        skipSpaces(rP);
        if( isComment(rP) )
        {
            while( (rP->c != RETURN) && (rP->c != PAGEMARK) && (rP->c != TEXTEND) )
            {
                nextCode(rP);
            }
        }
        if( rP->c == rP->asciiCodes['^'] )
        {
            rP->up = true;
            nextCode(rP);
            if( !classOf(rP->c) )
            {
                readerFail(rP, "IDF");
            }
        }
        if( !classOf(rP->c) )
        {
            break;
        }
        if( readWordToken(rP) )
        {
            return;
        }
    }

    if( rP->c == TEXTEND )
    {
        giveMark(rP, TOKEN_EOF, TEXTEND);
    }
    else if( rP->c == rP->asciiCodes['"'] )
    {
        readString(rP);
    }
    else if( rP->c == rP->asciiCodes['$'] )
    {
        readRadix(rP);
    }
    else
    {
        giveMark(rP, (((rP->c == RETURN) || (rP->c == PAGEMARK) || (rP->c == rP->asciiCodes[';'])
            || (rP->c == rP->asciiCodes[','])) ? TOKEN_END:TOKEN_MARK), rP->c);
        nextCode(rP);
    }
}

// Returns true when the token in hand is that ASCII character, not one of a word.
static bool
isToken(const Reader *rP, char c)
{
    return(((rP->kind == TOKEN_MARK) || (rP->kind == TOKEN_END))
        && (rP->mark == rP->asciiCodes[(int)c]));
}

// Returns true when the statement has nothing more.
static bool
isEnd(const Reader *rP)
{
    return((rP->kind == TOKEN_END) || (rP->kind == TOKEN_EOF));
}

// -- the statements

// Appends the model's tokens for an expression, from the token in hand to the statement's end.
// A parenthesis left open is an error, and a bracket left open is closed at the end.
// As in PASS, a character that cannot begin an operand where one is wanted is an error before its
// bracket is.
static void
readExpression(Reader *rP, Strings *outP)
{
static const char marks[] = "+-*/()[].";
bool wanted;                            // an operand
Strings open = { NULL, 0, 0 };
const char *tokenP;
const char *topP;
int i;

    wanted = true;
    for( ; !isEnd(rP); readToken(rP) )
    {
        if( rP->kind != TOKEN_MARK )
        {
            stringsAdd(rP->toolP, outP, rP->textP);
            wanted = false;
            continue;
        }
        for( i = 0; marks[i] && (rP->mark != rP->asciiCodes[(int)marks[i]]); ++i )
        {
            ;
        }
        if( marks[i] )
        {
            tokenP = poolString(rP->toolP, &marks[i], 1);
        }
        else if( rP->mark == codeOf(rP, "AND") )
        {
            tokenP = TOKENAND;
        }
        else if( rP->mark == codeOf(rP, "OR") )
        {
            tokenP = TOKENOR;
        }
        else if( rP->mark == codeOf(rP, "TEX") )
        {
            readToken(rP);
            if( rP->kind != TOKEN_NAME )
            {
                readerFail(rP, "IDF");
            }
            stringsAdd(rP->toolP, outP, (rP->up ? TOKENUPVAR:TOKENVAR));
            stringsAdd(rP->toolP, outP, rP->textP);
            wanted = false;
            continue;
        }
        else
        {
            // No operator, so what is open is seen to first.
            for( i = 0; !wanted && (i < open.count); ++i )
            {
                if( *open.itemsP[i] == '(' )
                {
                    readerFail(rP, "MRP");
                }
            }
            readerFail(rP, "ICH");
        }
        if( wanted && !strchr("+-(.[", *tokenP) )
        {
            readerFail(rP, "ICH");
        }
        wanted = !strchr(".)]", *tokenP);
        stringsAdd(rP->toolP, outP, tokenP);

        topP = (open.count ? open.itemsP[open.count - 1]:"");
        switch( *tokenP )
        {
            case '(':
            case '[':
                stringsAdd(rP->toolP, &open, tokenP);
                break;
            case ')':
                if( *topP != '(' )
                {
                    readerFail(rP, "MLP");
                }
                --open.count;
                break;
            case ']':
                if( *topP != '[' )
                {
                    readerFail(rP, (*topP ? "MRP":"MLB"));
                }
                --open.count;
                break;
            default:
                break;
        }
    }
    if( wanted )
    {
        readerFail(rP, "ICH");
    }
    while( open.count )
    {
        if( *open.itemsP[--open.count] == '(' )
        {
            readerFail(rP, "MRP");
        }
        stringsAdd(rP->toolP, outP, "]");
    }
}

// Reads the expression after a keyword, which must have one.
static void
readArgument(Reader *rP, Strings *outP)
{
    readToken(rP);
    if( isEnd(rP) )
    {
        readerFail(rP, "IPS");
    }
    readExpression(rP, outP);
}

// Reads the end of a statement that has nothing after its keyword.
static void
readEnd(Reader *rP)
{
    readToken(rP);
    if( !isEnd(rP) )
    {
        readerFail(rP, "ICH");
    }
}

// Reads GLOBAL's names.
static void
readGlobal(Reader *rP)
{
    do
    {
        readToken(rP);
        if( (rP->kind != TOKEN_NAME) || namesGet(rP->mP->permP, rP->textP, NULL) )
        {
            readerFail(rP, "IPS");
        }
        modelGlobal(rP->mP, rP->textP);
        readEnd(rP);
    }
    while( isToken(rP, ',') );
}

// Reads the names of INTEGER, ARRAY or SYMSET.
// The words in parentheses are for each name since the last ones, and names with none after them
// have a word each.
// SYMSET's numbers are nothing, and it can have them, or an empty list, only before its first name.
static void
readDeclaration(Reader *rP, bool isSymset)
{
struct
{
    const char *nameP;
    bool up;
} list[LISTMAX];
Strings tokens = { NULL, 0, 0 };
Value words;
int n;
int i;

    n = 0;
    for( ;; )
    {
        readToken(rP);
        if( rP->kind == TOKEN_NAME )
        {
            if( n == LISTMAX )
            {
                readerFail(rP, "SOV");
            }
            list[n].nameP = rP->textP;
            list[n].up = rP->up;
            ++n;
            continue;
        }
        if( isToken(rP, ',') || (isSymset && (rP->kind == TOKEN_NUMBER)) )
        {
            continue;
        }
        words = 1;
        if( n && isToken(rP, '(') )
        {
            tokens.count = 0;
            readExpression(rP, &tokens);
            words = modelKnown(rP->mP, &tokens);
        }
        else if( (rP->kind != TOKEN_END) || (!n && !isSymset) )
        {
            readerFail(rP, "IPS");
        }
        for( i = 0; i < n; ++i )
        {
            modelStorage(rP->mP, list[i].nameP, list[i].up, words);
            isSymset = false;
        }
        n = 0;
        if( !isToken(rP, ',') )
        {
            return;
        }
    }
}

// Does the statement a keyword begins.
static void
readKeyword(Reader *rP, Keyword keyword)
{
Strings tokens = { NULL, 0, 0 };
Value times;

    switch( keyword )
    {
        case KEY_BEGIN:
            // Another statement may follow on its line.
            modelBegin(rP->mP);
            break;
        case KEY_END:
            modelEnd(rP->mP);
            if( !(rP->ended = !rP->mP->level) )
            {
                readEnd(rP);
            }
            break;
        case KEY_DECIMAL:
            rP->radix = 10;
            readEnd(rP);
            break;
        case KEY_OCTAL:
            rP->radix = 8;
            readEnd(rP);
            break;
        case KEY_EXPUNGE:
            readEnd(rP);
            break;
        case KEY_COMMENT:
            while( (rP->c != rP->asciiCodes[';']) && (rP->c != TEXTEND) )
            {
                nextCode(rP);
            }
            nextCode(rP);
            break;
        case KEY_ORG:
            readArgument(rP, &tokens);
            modelOrg(rP->mP, &tokens);
            break;
        case KEY_SETTOP:
            readArgument(rP, &tokens);
            modelSettop(rP->mP, &tokens);
            break;
        case KEY_GLOBAL:
            readGlobal(rP);
            break;
        case KEY_ARRAY:
        case KEY_SYMSET:
            readDeclaration(rP, (keyword == KEY_SYMSET));
            break;
        case KEY_REPEAT:
            readArgument(rP, &tokens);
            times = modelKnown(rP->mP, &tokens);
            if( !isToken(rP, ',') )
            {
                readerFail(rP, "IPS");
            }
            readRepeat(rP, times);
            break;
        default:
            break;
    }
}

// Returns the keyword the token in hand is, or KEY_NONE.
static Keyword
keywordOf(const Reader *rP)
{
size_t i;

    if( (rP->kind == TOKEN_NAME) && !rP->up )
    {
        for( i = 0; i < (sizeof(keywords) / sizeof(keywords[0])); ++i )
        {
            if( strcmp(keywords[i].nameP, rP->textP) == 0 )
            {
                return(keywords[i].keyword);
            }
        }
    }
    return(KEY_NONE);
}

// Reads a statement with its labels, and assembles it.
// The text is ended by its last END, or by its end when that comes first.
static void
readStatement(Reader *rP)
{
Strings tokens = { NULL, 0, 0 };
const char *nameP;
Keyword keyword;
bool up;

    rP->mP->line = ((rP->page * PLACELINES) + rP->row);
    for( ;; )
    {
        readToken(rP);
        keyword = keywordOf(rP);
        if( (rP->kind != TOKEN_NAME) || keyword || (rP->c != rP->asciiCodes[':']) )
        {
            break;
        }
        nextCode(rP);
        modelLabel(rP->mP, rP->textP, rP->up);
    }
    if( rP->kind == TOKEN_EOF )
    {
        rP->ended = true;
        return;
    }
    if( rP->kind == TOKEN_END )
    {
        return;
    }
    if( !rP->mP->level && (keyword != KEY_BEGIN) && (keyword != KEY_COMMENT) )
    {
        toolFail(rP->toolP, "%s: the text's first statement is not BEGIN", rP->pathP);
    }
    if( keyword )
    {
        readKeyword(rP, keyword);
        return;
    }
    if( (rP->kind != TOKEN_NAME)
        || ((rP->c != rP->asciiCodes['=']) && (rP->c != rP->asciiCodes['_'])) )
    {
        readExpression(rP, &tokens);
        modelWord(rP->mP, &tokens);
        return;
    }

    // An assignment, or a macro's definition.
    nameP = rP->textP;
    up = rP->up;
    nextCode(rP);
    skipSpaces(rP);
    if( rP->c == rP->asciiCodes['{'] )
    {
        defineMacro(rP, nameP);
        return;
    }
    readToken(rP);
    readExpression(rP, &tokens);
    modelAssign(rP->mP, nameP, up, &tokens);
}

// Returns a name as the text can have it, its Greek letters @ names.
static const char *
shownName(Tool *toolP, const char *nameP)
{
Text text = { NULL, 0, 0 };
const char *letterP;

    textAdd(toolP, &text, "", 0);
    for( ; *nameP; ++nameP )
    {
        if( (letterP = strchr(greek, *nameP)) )
        {
            textAdd(toolP, &text, "@", 1);
            textAdd(toolP, &text, greekNames[letterP - greek], strlen(greekNames[letterP - greek]));
            continue;
        }
        textAdd(toolP, &text, nameP, 1);
    }
    return(text.textP);
}

// Reads and assembles the text.
// Any error is printed and ends the program.
static Model *
assemble(Tool *toolP, const char *srcDirP, const char *pathP)
{
Reader reader;
Names *namesP;
Model *mP;
const ModelError *errorP;
int at;

    namesP = poolGet(toolP, sizeof(*namesP));
    permanentValues(toolP, srcDirP, namesP);
    mP = modelNew(toolP, namesP);

    memset(&reader, 0, sizeof(reader));
    reader.toolP = toolP;
    reader.pathP = pathP;
    reader.mP = mP;
    reader.radix = 8;
    reader.page = 1;
    reader.row = 1;
    readCodes(&reader, srcDirP);
    readSource(&reader);
    while( !reader.ended )
    {
        readStatement(&reader);
    }
    if( !mP->maxLevel )
    {
        toolFail(toolP, "%s: the text's first statement is not BEGIN", pathP);
    }

    modelFinish(mP);
    for( at = 0; at < mP->nErrors; ++at )
    {
        errorP = &mP->errorsP[at];
        fprintf(stderr, "%s: ", toolP->programP);
        if( at == 0 )
        {
            fprintf(stderr, "%s: ", pathP);
        }
        fprintf(stderr, "%s", errorP->codeP);
        if( errorP->line )
        {
            fprintf(stderr, " %d %d", (errorP->line / PLACELINES), (errorP->line % PLACELINES));
        }
        fprintf(stderr, "%s%s\n", (*errorP->nameP ? " ":""), shownName(toolP, errorP->nameP));
    }
    if( mP->nErrors )
    {
        exit(1);
    }
    for( at = 0; !mP->have[at]; )
    {
        if( ++at >= BLOCKWORDS )
        {
            toolFail(toolP, "%s: the text holds no words", pathP);
        }
    }
    return(mP);
}

// Adds a word to the tape, three lines of six bits, the high ones first.
static void
tapeWord(Tool *toolP, Text *tapeP, Value word)
{
char lines[3];

    lines[0] = (char)(EIGHTHHOLE | ((word >> 12) & 077));
    lines[1] = (char)(EIGHTHHOLE | ((word >> 6) & 077));
    lines[2] = (char)(EIGHTHHOLE | (word & 077));
    textAdd(toolP, tapeP, lines, sizeof(lines));
}

// Writes the program's words as a tape.
// Each run of words that follow one another is a block, its first address, its last plus one and
// the words.
// The lowest address is the start.
// The program has at least one word.
static void
writeTape(Tool *toolP, const Model *mP, const char *pathP)
{
Text tape = { NULL, 0, 0 };
FILE *fP;
bool written;
int first;
int low;
int end;
int i;

    low = -1;
    for( first = 0; first < BLOCKWORDS; first = (end + 1) )
    {
        for( end = first; (end < BLOCKWORDS) && mP->have[end]; ++end )
        {
            ;
        }
        if( end == first )
        {
            continue;
        }
        if( low < 0 )
        {
            low = first;
        }
        tapeWord(toolP, &tape, first);
        tapeWord(toolP, &tape, end);
        for( i = first; i < end; ++i )
        {
            tapeWord(toolP, &tape, mP->words[i]);
        }
    }
    tapeWord(toolP, &tape, (TAPEEND | low));

    if( !(fP = fopen(pathP, "wb")) )
    {
        toolFail(toolP, "%s: %s", pathP, strerror(errno));
    }
    written = (fwrite(tape.textP, 1, tape.length, fP) == tape.length);
    if( (fclose(fP) != 0) || !written )
    {
        toolFail(toolP, "%s: %s", pathP, strerror(errno));
    }
}
