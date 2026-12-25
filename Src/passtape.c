/*
 * passtape assembles a PASS text on the host. It writes the program as the read-in tape that
 * zeusdisk put takes, so a program written in PASS goes on a Zeus disk with no emulator.
 *
 * Usage: passtape srcdir text tape [--words]
 * where:
 * srcdir  - the directory of Zeus's am1 sources. zeus.ah, zeuspass.am1 and zeusrvts.am1 there
 *           give PASS's permanent names and their values.
 * text    - the PASS text, in ASCII, as zeusdisk put -t takes it. A form feed is a page mark.
 * tape    - the tape to write
 * --words - prints each address and word, in octal
 *
 * The text is in memo 39's language, which zeuspass.am1's header describes. This file reads the
 * statements and passmodel's model of PASS assembles them, so the words and their places are
 * PASS's, literals among them. Not taken are a variable (@TEX), @AND, @OR, a Greek letter and a
 * name that begins with a digit. The message for one of them says "not taken here".
 *
 * An error is printed as PASS types it, the code, the page and the line. No tape is written
 * then. The exit status is 0 when the tape was written and 1 when it was not.
 *
 * Revision history:
 *
 * 24-Dec-2026 Claude initial version
 *
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "passmodel.h"

#define TAPEEND 0400000                 // the tape's last word, with the start
#define EIGHTHHOLE 0200                 // punched in every line of a read-in tape

// The text being read, made into the model's lines, one statement each.
typedef struct
{
    Tool *toolP;
    const char *pathP;
    Strings lines;
    int *pagesP;                        // the page and the line each of them came from
    int *rowsP;
    int maxPages;
    int maxRows;
    int radix;
    int page;                           // the place being read
    int row;
    bool comment;                       // inside a COMMENT, up to its semicolon
} Reader;

static void usage(void);
static void permanentValues(Tool *toolP, const char *srcDirP, Names *namesP);
static void readerFail(const Reader *rP, const char *whatP) __attribute__((noreturn));
static const char *numberText(const Reader *rP, const char *digitsP, int radix);
static const char *nameText(const Reader *rP, const char *tokenP);
static void readExpression(const Reader *rP, const Strings *tokensP, int first, Strings *outP);
static void giveLine(Reader *rP, const Strings *labelsP, const Strings *tokensP);
static void readStatement(Reader *rP, const Strings *tokensP);
static void readLine(Reader *rP, const char *lineP, size_t length);
static void readText(Reader *rP, const char *textP, size_t length);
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

// Reads PASS's permanent names and their values. Its tables come first, then memo 39's table
// for rstv, and a name's first entry counts.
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

// Prints what is wrong at the place being read, and ends the program.
static void
readerFail(const Reader *rP, const char *whatP)
{
    toolFail(rP->toolP, "%s: %s %d %d", rP->pathP, whatP, rP->page, rP->row);
}

// Returns a number's 18-bit value as octal digits, the form the model takes.
static const char *
numberText(const Reader *rP, const char *digitsP, int radix)
{
Value value;

    if( !*digitsP )
    {
        readerFail(rP, "DTB");
    }
    for( value = 0; *digitsP; ++digitsP )
    {
        if( (*digitsP < '0') || (*digitsP >= ('0' + radix)) )
        {
            readerFail(rP, "DTB");
        }
        value = (((value * radix) + (*digitsP - '0')) & WORDMASK);
    }
    return(poolPrint(rP->toolP, "%o", (unsigned)value));
}

// Returns a name as PASS keeps it, its first six characters.
static const char *
nameText(const Reader *rP, const char *tokenP)
{
    if( (*tokenP >= '0') && (*tokenP <= '9') )
    {
        readerFail(rP, poolPrint(rP->toolP, "%s begins with a digit, not taken here", tokenP));
    }
    return(poolString(rP->toolP, tokenP, strnlen(tokenP, PASSNAMEMAX)));
}

// Returns true when one of the first six characters is a letter, which makes a word a name.
static bool
isName(const char *tokenP)
{
int i;

    for( i = 0; (i < PASSNAMEMAX) && tokenP[i]; ++i )
    {
        if( (tokenP[i] >= 'A') && (tokenP[i] <= 'Z') )
        {
            return(true);
        }
    }
    return(false);
}

// Appends an expression's tokens, from first on, in the model's forms. Its numbers become octal
// and its names six characters.
static void
readExpression(const Reader *rP, const Strings *tokensP, int first, Strings *outP)
{
const char *tokenP;
int groups;
int literals;
int radix;
int i;

    groups = 0;
    literals = 0;
    for( i = first; i < tokensP->count; ++i )
    {
        tokenP = tokensP->itemsP[i];
        if( *tokenP == '$' )
        {
            radix = 0;
            switch( tokenP[1] )
            {
                case 'O':
                    radix = 8;
                    break;
                case 'D':
                    radix = 10;
                    break;
                case 'B':
                    radix = 2;
                    break;
                default:
                    break;
            }
            if( !radix || (++i >= tokensP->count) )
            {
                readerFail(rP, "ICH");
            }
            tokenP = numberText(rP, tokensP->itemsP[i], radix);
        }
        else if( strcmp(tokenP, ".") == 0 )
        {
            ;
        }
        else if( isName(tokenP) )
        {
            tokenP = nameText(rP, tokenP);
        }
        else if( *tokenP && (strspn(tokenP, "0123456789") == strlen(tokenP)) )
        {
            tokenP = numberText(rP, tokenP, rP->radix);
        }
        else if( *tokenP && !tokenP[1] && strchr("+-*/()[]", *tokenP) )
        {
            groups += ((*tokenP == '(') - (*tokenP == ')'));
            literals += ((*tokenP == '[') - (*tokenP == ']'));
        }
        else
        {
            readerFail(rP, "ICH");
        }
        stringsAdd(rP->toolP, outP, tokenP);
    }
    if( groups )
    {
        readerFail(rP, "MRP");
    }
    if( literals )
    {
        readerFail(rP, "MLB");
    }
}

// Adds a line for the model, the labels and the tokens, with the place it came from.
static void
giveLine(Reader *rP, const Strings *labelsP, const Strings *tokensP)
{
Text line = { NULL, 0, 0 };
int n;
int i;

    textAdd(rP->toolP, &line, "", 0);
    for( i = 0; i < labelsP->count; ++i )
    {
        textAdd(rP->toolP, &line, labelsP->itemsP[i], strlen(labelsP->itemsP[i]));
        textAdd(rP->toolP, &line, ": ", 2);
    }
    for( i = 0; i < tokensP->count; ++i )
    {
        textAdd(rP->toolP, &line, " ", (size_t)(i > 0));
        textAdd(rP->toolP, &line, tokensP->itemsP[i], strlen(tokensP->itemsP[i]));
    }
    n = rP->lines.count;
    rP->pagesP = poolGrow(rP->toolP, rP->pagesP, n, &rP->maxPages, sizeof(*rP->pagesP));
    rP->rowsP = poolGrow(rP->toolP, rP->rowsP, n, &rP->maxRows, sizeof(*rP->rowsP));
    rP->pagesP[n] = rP->page;
    rP->rowsP[n] = rP->row;
    stringsAdd(rP->toolP, &rP->lines, line.textP);
}

// Returns true when the list has a token at that place and it is that string.
static bool
tokenIs(const Strings *tokensP, int at, const char *wantP)
{
    return((at < tokensP->count) && (strcmp(tokensP->itemsP[at], wantP) == 0));
}

// Reads a statement, its labels and what follows them, into a line for the model.
static void
readStatement(Reader *rP, const Strings *tokensP)
{
Strings labels = { NULL, 0, 0 };
Strings out = { NULL, 0, 0 };
const char *headP;
const char *nameP;
int up;
int at;
int i;

    for( at = 0; ; at += (up + 2) )
    {
        up = (((tokensP->count - at) > 2) && tokenIs(tokensP, at, "^"));
        if( !tokenIs(tokensP, (at + up + 1), ":") )
        {
            break;
        }
        nameP = nameText(rP, tokensP->itemsP[at + up]);
        stringsAdd(rP->toolP, &labels, poolPrint(rP->toolP, "%s%s", (up ? "^":""), nameP));
    }
    if( at >= tokensP->count )
    {
        if( labels.count )
        {
            giveLine(rP, &labels, &out);
        }
        return;
    }

    headP = tokensP->itemsP[at];
    if( tokenIs(tokensP, at, "DECIMAL") || tokenIs(tokensP, at, "OCTAL")
        || tokenIs(tokensP, at, "EXPUNGE") || tokenIs(tokensP, at, "BEGIN")
        || tokenIs(tokensP, at, "END") )
    {
        if( (at + 1) < tokensP->count )
        {
            readerFail(rP, "ICH");
        }
        if( strcmp(headP, "DECIMAL") == 0 )
        {
            rP->radix = 10;
        }
        else if( strcmp(headP, "OCTAL") == 0 )
        {
            rP->radix = 8;
        }
        else if( strcmp(headP, "EXPUNGE") != 0 )
        {
            stringsAdd(rP->toolP, &out, headP);
        }
    }
    else if( (strcmp(headP, "ORG") == 0) || (strcmp(headP, "SETTOP") == 0) )
    {
        stringsAdd(rP->toolP, &out, headP);
        readExpression(rP, tokensP, (at + 1), &out);
    }
    else if( strcmp(headP, "GLOBAL") == 0 )
    {
        stringsAdd(rP->toolP, &out, headP);
        for( i = (at + 1); i < tokensP->count; ++i )
        {
            nameP = tokensP->itemsP[i];
            stringsAdd(rP->toolP, &out,
                ((strcmp(nameP, ",") == 0) ? nameP:nameText(rP, nameP)));
        }
    }
    else if( tokenIs(tokensP, (at + 1), "=") )
    {
        stringsAdd(rP->toolP, &out, nameText(rP, headP));
        stringsAdd(rP->toolP, &out, "=");
        readExpression(rP, tokensP, (at + 2), &out);
    }
    else
    {
        readExpression(rP, tokensP, at, &out);
    }
    giveLine(rP, &labels, &out);
}

// Returns true for a character of a word of the text, a letter, a digit or a dot.
static bool
isTextWord(char c)
{
    return((c == '.') || ((c != '_') && isWordChar(c)));
}

// Reads a line's statements. A comma ends one, but not in GLOBAL's list.
static void
readLine(Reader *rP, const char *lineP, size_t length)
{
Strings tokens = { NULL, 0, 0 };
const char *atP;
const char *endP;
const char *tokenP;

    lineP = upperString(rP->toolP, lineP, length);
    endP = (lineP + length);
    for( ; lineP < endP; lineP = atP )
    {
        atP = (lineP + 1);
        if( isBlank(*lineP) )
        {
            continue;
        }
        if( isTextWord(*lineP) )
        {
            while( (atP < endP) && isTextWord(*atP) )
            {
                ++atP;
            }
        }
        else if( (*lineP == '$') && (atP < endP) && (*atP >= 'A') && (*atP <= 'Z') )
        {
            ++atP;
        }
        tokenP = poolString(rP->toolP, lineP, (size_t)(atP - lineP));

        if( rP->comment )
        {
            rP->comment = (*tokenP != ';');
        }
        else if( *tokenP == '<' )
        {
            break;
        }
        else if( *tokenP == '@' )
        {
            readerFail(rP, "an @ name, not taken here");
        }
        else if( (*tokenP == ';') || ((*tokenP == ',') && !tokenIs(&tokens, 0, "GLOBAL")) )
        {
            readStatement(rP, &tokens);
            tokens.count = 0;
        }
        else if( !tokens.count && (strcmp(tokenP, "COMMENT") == 0) )
        {
            rP->comment = true;
        }
        else
        {
            stringsAdd(rP->toolP, &tokens, tokenP);
        }
    }
    readStatement(rP, &tokens);
}

// Reads the text by pages, each ended by a form feed, and lines. A line feed right after a form
// feed is dropped, as zeusdisk put drops it.
static void
readText(Reader *rP, const char *textP, size_t length)
{
const char *endP;
const char *atP;
size_t n;

    endP = (textP + length);
    rP->page = 1;
    rP->row = 1;
    for( ;; )
    {
        for( atP = textP; (atP < endP) && (*atP != '\n') && (*atP != '\f'); ++atP )
        {
            ;
        }
        n = (size_t)(atP - textP);
        if( n > PASSLINEMAX )
        {
            readerFail(rP, poolPrint(rP->toolP, "a line over %d characters", PASSLINEMAX));
        }
        readLine(rP, textP, n);
        if( atP >= endP )
        {
            return;
        }
        textP = (atP + 1);
        ++rP->row;
        if( *atP == '\f' )
        {
            ++rP->page;
            rP->row = 1;
            if( (textP < endP) && (*textP == '\n') )
            {
                ++textP;
            }
        }
    }
}

// Reads and assembles the text. Any error is printed and ends the program.
static Model *
assemble(Tool *toolP, const char *srcDirP, const char *pathP)
{
Reader reader;
Names *namesP;
Model *mP;
const ModelError *errorP;
const char *textP;
const char *firstP;
size_t length;
size_t i;
int at;

    memset(&reader, 0, sizeof(reader));
    reader.toolP = toolP;
    reader.pathP = pathP;
    reader.radix = 8;
    textP = readFile(toolP, pathP, &length);
    for( i = 0; i < length; ++i )
    {
        if( (unsigned char)textP[i] > 0177 )
        {
            toolFail(toolP, "%s: a character that is not ASCII", pathP);
        }
    }
    readText(&reader, textP, length);

    // BEGIN may have labels before it.
    firstP = (reader.lines.count ? reader.lines.itemsP[0]:"");
    i = strlen(firstP);
    if( (i < 5) || (strcmp((firstP + (i - 5)), "BEGIN") != 0)
        || ((i > 5) && (firstP[i - 6] != ' ')) )
    {
        toolFail(toolP, "%s: the text's first statement is not BEGIN", pathP);
    }

    namesP = poolGet(toolP, sizeof(*namesP));
    permanentValues(toolP, srcDirP, namesP);
    mP = modelNew(toolP, namesP);
    modelRun(mP, &reader.lines);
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
            fprintf(stderr, " %d %d", reader.pagesP[errorP->line - 1],
                reader.rowsP[errorP->line - 1]);
        }
        fprintf(stderr, "%s%s\n", (*errorP->nameP ? " ":""), errorP->nameP);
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

// Writes the program's words as a tape. Each run of words that follow one another is a block, its
// first address, its last plus one and the words. The lowest address is the start. The program
// has at least one word.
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
