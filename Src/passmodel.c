/*
 * passmodel is what passtape, tv2pass and am1pass share, as passmodel.h describes it.
 *
 * The model keeps PASS's symbol table by blocks, its forward references and its storage, as
 * zeuspass.am1's ref, dfn, kglb, bend and stw do, and counts the work they would make.
 * A word with forward references takes their values when the text has been read.
 */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "passmodel.h"

#define DEFINEDEPTH 100                 // defines within one another at most, to stop a circle
#define SHIFTMAX 40                     // more bits than a value has
#define IMAGERECORD 0260                // the words of a disk record, zeusdisk.h's ZDRWD
#define SIGNBIT 0400000                 // a word's sign
#define SYMBOLWORDS 4                   // the words PASS keeps for a symbol
#define REFWORDS 3                      // and for a forward reference
#define INDIRECT 010000                 // am1's i
#define UPMAX 4                         // directories above srcdir searched for Tools
#define INSTALLED "/opt/pidp1-mods"     // where pidp1-mods is installed
#define PERMSYMS "Tools/AM1/permsyms.def"

struct PoolBlock
{
    PoolBlock *nextP;
    max_align_t data[];
};

// A forward reference in an expression, added or taken away.
typedef struct Term
{
    Symbol *symbolP;
    int sign;
    struct Term *nextP;
} Term;

typedef struct
{
    Value value;
    Term *termsP;
} Operand;

// An expression's tokens and the place reached in them.
typedef struct
{
    const Strings *tokensP;
    int at;
} Cursor;

// A define's text being evaluated.
typedef struct
{
    Tool *toolP;
    const char *atP;
    const char *wholeP;
    const Defines *definesP;
    int depth;
} Eval;

static const char *keywords[] =
{
    "BEGIN", "END", "DECIMAL", "OCTAL", "COMMENT", "EXPUNGE", "ORG", "SETTOP", "GLOBAL",
    "ARRAY", "INTEGER", "SYMSET", "REPEAT",
};

static Value evalOr(Eval *evalP);
static Value evalText(Tool *toolP, const char *textP, const Defines *definesP, int depth);
static Operand logicOf(Model *mP, Cursor *cP, const char *stopP);

// Prints the program's name and a message to stderr, and ends the program with status 1.
void
toolFail(Tool *toolP, const char *formatP, ...)
{
va_list args;

    fprintf(stderr, "%s: ", toolP->programP);
    va_start(args, formatP);
    vfprintf(stderr, formatP, args);
    va_end(args);
    fprintf(stderr, "\n");
    exit(1);
}

// Frees everything allocated on the tool.
void
toolDone(Tool *toolP)
{
PoolBlock *blockP;

    while( (blockP = toolP->blocksP) )
    {
        toolP->blocksP = blockP->nextP;
        free(blockP);
    }
}

// Allocates size bytes on the tool, all zero.
// Never returns NULL.
void *
poolGet(Tool *toolP, size_t size)
{
PoolBlock *blockP;

    if( !(blockP = calloc(1, (sizeof(PoolBlock) + size))) )
    {
        toolFail(toolP, "out of memory");
    }
    blockP->nextP = toolP->blocksP;
    toolP->blocksP = blockP;
    return(blockP->data);
}

// Returns a copy on the tool of the first length characters of textP.
char *
poolString(Tool *toolP, const char *textP, size_t length)
{
char *copyP;

    copyP = poolGet(toolP, (length + 1));
    memcpy(copyP, textP, length);
    return(copyP);
}

// Returns a formatted string on the tool.
char *
poolPrint(Tool *toolP, const char *formatP, ...)
{
va_list args;
int length;
char *outP;

    va_start(args, formatP);
    length = vsnprintf(NULL, 0, formatP, args);
    va_end(args);
    if( length < 0 )
    {
        toolFail(toolP, "a message cannot be formatted");
    }
    outP = poolGet(toolP, ((size_t)length + 1));
    va_start(args, formatP);
    vsnprintf(outP, ((size_t)length + 1), formatP, args);
    va_end(args);
    return(outP);
}

// Returns a list with room for one item more than count, itemsP itself or a larger copy.
// *maxP is the items it has room for.
void *
poolGrow(Tool *toolP, void *itemsP, int count, int *maxP, size_t itemSize)
{
void *newP;

    if( count < *maxP )
    {
        return(itemsP);
    }
    *maxP = (*maxP ? (*maxP * 2):16);
    newP = poolGet(toolP, ((size_t)*maxP * itemSize));
    if( count )
    {
        memcpy(newP, itemsP, ((size_t)count * itemSize));
    }
    return(newP);
}

// Appends length characters to a text, and keeps it ended with a zero.
void
textAdd(Tool *toolP, Text *textP, const char *addP, size_t length)
{
char *newP;

    if( (textP->length + length + 1) > textP->max )
    {
        textP->max = (((textP->length + length) * 2) + 64);
        newP = poolGet(toolP, textP->max);
        if( textP->length )
        {
            memcpy(newP, textP->textP, textP->length);
        }
        textP->textP = newP;
    }
    memcpy((textP->textP + textP->length), addP, length);
    textP->length += length;
    textP->textP[textP->length] = 0;
}

// Appends a string to a list.
// The string is not copied.
void
stringsAdd(Tool *toolP, Strings *listP, const char *itemP)
{
    listP->itemsP = poolGrow(toolP, listP->itemsP, listP->count, &listP->max,
        sizeof(*listP->itemsP));
    listP->itemsP[listP->count++] = itemP;
}

// Returns true when the list holds the string.
bool
stringsHave(const Strings *listP, const char *itemP)
{
int i;

    for( i = 0; i < listP->count; ++i )
    {
        if( strcmp(listP->itemsP[i], itemP) == 0 )
        {
            return(true);
        }
    }
    return(false);
}

// Returns a name's place in the list, or -1.
static int
nameIndex(const Names *namesP, const char *nameP)
{
int i;

    for( i = 0; i < namesP->count; ++i )
    {
        if( strcmp(namesP->itemsP[i].nameP, nameP) == 0 )
        {
            return(i);
        }
    }
    return(-1);
}

// Gives a name's value in *valueP, which may be NULL.
// Returns false when the list lacks the name.
bool
namesGet(const Names *namesP, const char *nameP, Value *valueP)
{
int i;

    if( (i = nameIndex(namesP, nameP)) < 0 )
    {
        return(false);
    }
    if( valueP )
    {
        *valueP = namesP->itemsP[i].value;
    }
    return(true);
}

// Adds a name and its value.
// A name already there takes the value only when replace is set.
void
namesSet(Tool *toolP, Names *namesP, const char *nameP, Value value, bool replace)
{
int i;

    if( (i = nameIndex(namesP, nameP)) >= 0 )
    {
        if( replace )
        {
            namesP->itemsP[i].value = value;
        }
        return;
    }
    namesP->itemsP = poolGrow(toolP, namesP->itemsP, namesP->count, &namesP->max,
        sizeof(*namesP->itemsP));
    namesP->itemsP[namesP->count].nameP = nameP;
    namesP->itemsP[namesP->count].value = value;
    ++namesP->count;
}

// Returns a define's text, or NULL when there is no such define.
const char *
defineGet(const Defines *definesP, const char *nameP)
{
int i;

    for( i = 0; i < definesP->count; ++i )
    {
        if( strcmp(definesP->itemsP[i].nameP, nameP) == 0 )
        {
            return(definesP->itemsP[i].textP);
        }
    }
    return(NULL);
}

// Adds a define.
// One of the same name takes the new text.
void
defineSet(Tool *toolP, Defines *definesP, const char *nameP, const char *textP)
{
int i;

    for( i = 0; i < definesP->count; ++i )
    {
        if( strcmp(definesP->itemsP[i].nameP, nameP) == 0 )
        {
            definesP->itemsP[i].textP = textP;
            return;
        }
    }
    definesP->itemsP = poolGrow(toolP, definesP->itemsP, definesP->count, &definesP->max,
        sizeof(*definesP->itemsP));
    definesP->itemsP[definesP->count].nameP = nameP;
    definesP->itemsP[definesP->count].textP = textP;
    ++definesP->count;
}

// Returns true for ASCII's white space, the separators 034 to 037 among it.
bool
isBlank(char c)
{
    return((c == ' ') || ((c >= '\t') && (c <= '\r')) || ((c >= 034) && (c <= 037)));
}

static bool
isLetter(char c)
{
    return(((c >= 'A') && (c <= 'Z')) || ((c >= 'a') && (c <= 'z')));
}

static bool
isDigit(char c)
{
    return((c >= '0') && (c <= '9'));
}

static bool
isOctal(char c)
{
    return((c >= '0') && (c <= '7'));
}

// Returns true for a character of an am1 name, which is a letter, a digit or an underscore.
bool
isWordChar(char c)
{
    return(isLetter(c) || isDigit(c) || (c == '_'));
}

// Returns true for one of PASS's keywords, in upper case.
bool
isPassKeyword(const char *nameP)
{
size_t i;

    for( i = 0; i < (sizeof(keywords) / sizeof(keywords[0])); ++i )
    {
        if( strcmp(keywords[i], nameP) == 0 )
        {
            return(true);
        }
    }
    return(false);
}

// Returns the first place from atP that is not white space.
const char *
skipBlanks(const char *atP)
{
    while( isBlank(*atP) )
    {
        ++atP;
    }
    return(atP);
}

// Returns the first place from atP that is not a name's character.
const char *
skipWord(const char *atP)
{
    while( isWordChar(*atP) )
    {
        ++atP;
    }
    return(atP);
}

// Returns a copy in upper case.
char *
upperString(Tool *toolP, const char *textP, size_t length)
{
char *copyP;
size_t i;

    copyP = poolString(toolP, textP, length);
    for( i = 0; i < length; ++i )
    {
        if( (copyP[i] >= 'a') && (copyP[i] <= 'z') )
        {
            copyP[i] = (char)(copyP[i] - ('a' - 'A'));
        }
    }
    return(copyP);
}

// Returns a copy with no white space at either end.
char *
trimmed(Tool *toolP, const char *textP, size_t length)
{
    while( length && isBlank(textP[length - 1]) )
    {
        --length;
    }
    while( length && isBlank(*textP) )
    {
        ++textP;
        --length;
    }
    return(poolString(toolP, textP, length));
}

// Returns a file's contents, ended with a zero, and their length in *lengthP, which may be NULL.
char *
readFile(Tool *toolP, const char *pathP, size_t *lengthP)
{
FILE *fP;
Text text = { NULL, 0, 0 };
char buffer[4096];
size_t got;

    if( !(fP = fopen(pathP, "rb")) )
    {
        toolFail(toolP, "%s: %s", pathP, strerror(errno));
    }
    textAdd(toolP, &text, "", 0);
    while( (got = fread(buffer, 1, sizeof(buffer), fP)) )
    {
        textAdd(toolP, &text, buffer, got);
    }
    if( ferror(fP) )
    {
        toolFail(toolP, "%s: %s", pathP, strerror(errno));
    }
    fclose(fP);
    if( lengthP )
    {
        *lengthP = text.length;
    }
    return(text.textP);
}

// Returns the line at the cursor, its line feed made a zero, and moves the cursor past it.
// Returns NULL after the last line.
char *
nextLine(char **cursorPP)
{
char *lineP;
char *endP;

    if( !(lineP = *cursorPP) || !*lineP )
    {
        return(NULL);
    }
    if( (endP = strchr(lineP, '\n')) )
    {
        *endP++ = 0;
    }
    *cursorPP = endP;
    return(lineP);
}

// Reads a whole string of octal digits into *valueP.
// Returns false when it is anything else.
bool
octalValue(const char *textP, Value *valueP)
{
Value value;

    if( !*textP )
    {
        return(false);
    }
    for( value = 0; *textP; ++textP )
    {
        if( !isOctal(*textP) || (value > (INT64_MAX >> 3)) )
        {
            return(false);
        }
        value = ((value << 3) | (*textP - '0'));
    }
    *valueP = value;
    return(true);
}

// Adds the #defines of an am1 header, and of those it includes, to the list.
void
readDefines(Tool *toolP, const char *srcDirP, const char *nameP, Defines *definesP)
{
char *cursorP;
char *lineP;
const char *atP;
const char *endP;
const char *defineP;

    cursorP = readFile(toolP, poolPrint(toolP, "%s/%s", srcDirP, nameP), NULL);
    while( (lineP = nextLine(&cursorP)) )
    {
        if( (strncmp(lineP, "#include", 8) == 0) && isBlank(lineP[8]) )
        {
            atP = skipBlanks(lineP + 8);
            if( (*atP == '"') && (endP = strchr((atP + 1), '"')) && (endP > (atP + 1)) )
            {
                readDefines(toolP, srcDirP,
                    poolString(toolP, (atP + 1), (size_t)(endP - (atP + 1))), definesP);
            }
            continue;
        }
        if( (strncmp(lineP, "#define", 7) != 0) || !isBlank(lineP[7]) )
        {
            continue;
        }
        defineP = skipBlanks(lineP + 7);
        atP = skipWord(defineP);
        if( atP == defineP )
        {
            continue;
        }
        if( !(endP = strstr(atP, "//")) )
        {
            endP = (atP + strlen(atP));
        }
        defineSet(toolP, definesP, poolString(toolP, defineP, (size_t)(atP - defineP)),
            trimmed(toolP, atP, (size_t)(endP - atP)));
    }
}

static void
evalFail(Eval *evalP)
{
    toolFail(evalP->toolP, "the value \"%s\" cannot be read", evalP->wholeP);
}

// Takes the operator when it is next, past any blanks.
// Returns false when something else is.
static bool
evalTake(Eval *evalP, const char *operatorP)
{
size_t length;

    evalP->atP = skipBlanks(evalP->atP);
    length = strlen(operatorP);
    if( strncmp(evalP->atP, operatorP, length) != 0 )
    {
        return(false);
    }
    evalP->atP += length;
    return(true);
}

// Evaluates a number, a define, a group, or one of them after a sign or ~.
static Value
evalUnary(Eval *evalP)
{
const char *startP;
char *wordP;
const char *textP;
Value value;
bool decimal;

    if( evalTake(evalP, "-") )
    {
        return(-evalUnary(evalP));
    }
    if( evalTake(evalP, "+") )
    {
        return(evalUnary(evalP));
    }
    if( evalTake(evalP, "~") )
    {
        return(~evalUnary(evalP));
    }
    if( evalTake(evalP, "(") )
    {
        value = evalOr(evalP);
        if( !evalTake(evalP, ")") )
        {
            evalFail(evalP);
        }
        return(value);
    }

    startP = evalP->atP;
    evalP->atP = skipWord(startP);
    if( evalP->atP == startP )
    {
        evalFail(evalP);
    }
    wordP = poolString(evalP->toolP, startP, (size_t)(evalP->atP - startP));
    if( !isDigit(*wordP) )
    {
        if( !(textP = defineGet(evalP->definesP, wordP)) )
        {
            toolFail(evalP->toolP, "define %s is not known", wordP);
        }
        return(evalText(evalP->toolP, textP, evalP->definesP, (evalP->depth + 1)));
    }

    // am1's numbers are octal, or decimal after 0d.
    decimal = ((wordP[0] == '0') && ((wordP[1] == 'd') || (wordP[1] == 'D')));
    if( !decimal )
    {
        if( !octalValue(wordP, &value) )
        {
            evalFail(evalP);
        }
        return(value);
    }
    value = 0;
    for( textP = (wordP + 2); *textP; ++textP )
    {
        if( !isDigit(*textP) || (value > (INT64_MAX / 100)) )
        {
            evalFail(evalP);
        }
        value = ((value * 10) + (*textP - '0'));
    }
    if( !wordP[2] )
    {
        evalFail(evalP);
    }
    return(value);
}

static Value
evalProduct(Eval *evalP)
{
Value left;
Value right;

    left = evalUnary(evalP);
    for( ;; )
    {
        if( evalTake(evalP, "*") )
        {
            right = evalUnary(evalP);
            if( __builtin_mul_overflow(left, right, &left) )
            {
                evalFail(evalP);
            }
        }
        else if( evalTake(evalP, "/") )
        {
            if( !(right = evalUnary(evalP)) )
            {
                evalFail(evalP);
            }
            left /= right;
        }
        else
        {
            return(left);
        }
    }
}

static Value
evalSum(Eval *evalP)
{
Value left;
Value right;

    left = evalProduct(evalP);
    for( ;; )
    {
        if( evalTake(evalP, "+") )
        {
            right = evalProduct(evalP);
        }
        else if( evalTake(evalP, "-") )
        {
            right = -evalProduct(evalP);
        }
        else
        {
            return(left);
        }
        if( __builtin_add_overflow(left, right, &left) )
        {
            evalFail(evalP);
        }
    }
}

static Value
evalShift(Eval *evalP)
{
Value left;
Value count;
bool up;

    left = evalSum(evalP);
    while( (up = evalTake(evalP, "<<")) || evalTake(evalP, ">>") )
    {
        count = evalSum(evalP);
        if( (count < 0) || (count > SHIFTMAX) )
        {
            evalFail(evalP);
        }
        left = (up ? (Value)((uint64_t)left << count):(left >> count));
    }
    return(left);
}

static Value
evalAnd(Eval *evalP)
{
Value left;

    left = evalShift(evalP);
    while( evalTake(evalP, "&") )
    {
        left &= evalShift(evalP);
    }
    return(left);
}

static Value
evalOr(Eval *evalP)
{
Value left;

    left = evalAnd(evalP);
    while( evalTake(evalP, "|") )
    {
        left |= evalAnd(evalP);
    }
    return(left);
}

// Evaluates a whole expression, depth defines deep, to 18 bits.
static Value
evalText(Tool *toolP, const char *textP, const Defines *definesP, int depth)
{
Eval eval;
Value value;

    eval.toolP = toolP;
    eval.atP = textP;
    eval.wholeP = textP;
    eval.definesP = definesP;
    eval.depth = depth;
    if( depth > DEFINEDEPTH )
    {
        evalFail(&eval);
    }
    value = evalOr(&eval);
    if( *skipBlanks(eval.atP) )
    {
        evalFail(&eval);
    }
    return(value & WORDMASK);
}

// Returns the 18-bit value of a define's expression as am1 reads it, other defines by name.
Value
evalAm1(Tool *toolP, const char *textP, const Defines *definesP)
{
    return(evalText(toolP, textP, definesP, 0));
}

// Reads the comment that names an entry, from atP.
// Returns false when there is none.
static bool
scanEntryName(Tool *toolP, const char *atP, PassEntry *entryP)
{
const char *nameP;

    atP = skipBlanks(atP);
    if( (atP[0] != '/') || (atP[1] != '/') )
    {
        return(false);
    }
    nameP = skipBlanks(atP + 2);
    atP = skipWord(nameP);
    if( atP == nameP )
    {
        return(false);
    }
    entryP->nameP = upperString(toolP, nameP, (size_t)(atP - nameP));
    entryP->alone = !*skipBlanks(atP);
    return(true);
}

// Reads a line of PASS's table of calls, a PCAL whose last argument is the call's name in zeus.ah.
// Returns false when the line is not one.
bool
scanPassCall(Tool *toolP, const char *lineP, PassEntry *entryP)
{
const char *atP;
const char *closeP;

    atP = skipBlanks(lineP);
    if( (strncmp(atP, "PCAL(", 5) != 0) || !(closeP = strchr(atP, ')')) )
    {
        return(false);
    }
    for( atP = closeP; isWordChar(atP[-1]); --atP )
    {
        ;
    }
    if( (strncmp(atP, "ZC", 2) != 0) || ((closeP - atP) < 3) )
    {
        return(false);
    }
    entryP->valueP = poolString(toolP, atP, (size_t)(closeP - atP));
    entryP->words = 3;
    return(scanEntryName(toolP, (closeP + 1), entryP));
}

// Returns the place past a number of am1's from atP, a 0 and octal digits, or NULL.
static const char *
skipOctal(const char *atP)
{
    if( (atP[0] != '0') || !isOctal(atP[1]) )
    {
        return(NULL);
    }
    while( isOctal(*atP) )
    {
        ++atP;
    }
    return(atP);
}

// Reads a line of a table of names, one or two octal words and the value, each after the first past
// a semicolon, and the name as a comment.
// Returns false when the line is not one.
bool
scanPassEntry(Tool *toolP, const char *lineP, PassEntry *entryP)
{
const char *atP;
const char *endP;

    atP = skipBlanks(lineP);
    for( entryP->words = 1; (entryP->words < 3); ++entryP->words )
    {
        if( !(endP = skipOctal(atP)) || (*endP != ';') )
        {
            break;
        }
        atP = skipBlanks(endP + 1);
    }
    if( entryP->words < 2 )
    {
        return(false);
    }
    if( strncmp(atP, "ZC", 2) == 0 )
    {
        endP = skipWord(atP);
        if( (endP - atP) < 3 )
        {
            return(false);
        }
    }
    else if( !(endP = skipOctal(atP)) )
    {
        return(false);
    }
    entryP->valueP = poolString(toolP, atP, (size_t)(endP - atP));
    return(scanEntryName(toolP, endP, entryP));
}

// Reads PASS's permanent names from its tables, and which of them is the name of each call of
// zeus.ah.
void
readPassNames(Tool *toolP, const char *srcDirP, Strings *permanentsP, Defines *callsP)
{
PassEntry entry;
char *cursorP;
const char *lineP;

    cursorP = readFile(toolP, poolPrint(toolP, "%s/zeuspass.am1", srcDirP), NULL);
    while( (lineP = nextLine(&cursorP)) )
    {
        if( !scanPassCall(toolP, lineP, &entry) && !scanPassEntry(toolP, lineP, &entry) )
        {
            continue;
        }
        if( entry.valueP[0] == 'Z' )
        {
            defineSet(toolP, callsP, entry.valueP, entry.nameP);
        }
        if( !stringsHave(permanentsP, entry.nameP) )
        {
            stringsAdd(toolP, permanentsP, entry.nameP);
        }
    }
    cursorP = readFile(toolP, poolPrint(toolP, "%s/zeusrvts.am1", srcDirP), NULL);
    while( (lineP = nextLine(&cursorP)) )
    {
        if( scanPassEntry(toolP, lineP, &entry) && (entry.words == 2)
            && (entry.valueP[0] == '0') && !stringsHave(permanentsP, entry.nameP) )
        {
            stringsAdd(toolP, permanentsP, entry.nameP);
        }
    }
    if( permanentsP->count < PASSNAMESMIN )
    {
        toolFail(toolP, "only %d permanent names found in PASS's tables", permanentsP->count);
    }
}

// Gives each of memo 39's calls its value from zeus.ah's defines.
void
readCallValues(Tool *toolP, const Defines *callsP, const Defines *headerP, Names *valuesP)
{
const char *textP;
int i;

    for( i = 0; i < callsP->count; ++i )
    {
        if( !(textP = defineGet(headerP, callsP->itemsP[i].nameP)) )
        {
            toolFail(toolP, "%s is not in zeus.ah", callsP->itemsP[i].nameP);
        }
        namesSet(toolP, valuesP, callsP->itemsP[i].textP, evalAm1(toolP, textP, headerP), true);
    }
}

// Returns the path of am1's permanent symbols, in the nearest directory above the sources that
// has them, or else in the installed pidp1-mods.
static const char *
permSymsPath(Tool *toolP, const char *srcDirP)
{
const char *dirP;
const char *pathP;
int i;

    dirP = srcDirP;
    for( i = 0; i <= UPMAX; ++i )
    {
        pathP = poolPrint(toolP, "%s/%s", dirP, PERMSYMS);
        if( access(pathP, R_OK) == 0 )
        {
            return(pathP);
        }
        dirP = poolPrint(toolP, "%s/..", dirP);
    }
    pathP = (INSTALLED "/" PERMSYMS);
    if( access(pathP, R_OK) == 0 )
    {
        return(pathP);
    }
    toolFail(toolP, "no %s in a directory above %s or in %s", PERMSYMS, srcDirP, INSTALLED);
}

// Adds am1's mnemonics with their values, in upper case.
// A name already there keeps its value.
void
readMnemonics(Tool *toolP, const char *srcDirP, Names *valuesP)
{
Strings fields;
Value value;
char *cursorP;
const char *lineP;
const char *atP;
size_t length;

    cursorP = readFile(toolP, permSymsPath(toolP, srcDirP), NULL);
    while( (lineP = nextLine(&cursorP)) )
    {
        if( *lineP == '#' )
        {
            continue;
        }

        // A line is a name, sometimes in quotes, its kind and its value in octal.
        memset(&fields, 0, sizeof(fields));
        for( atP = skipBlanks(lineP); *atP; atP = skipBlanks(atP + length) )
        {
            for( length = 0; atP[length] && !isBlank(atP[length]); ++length )
            {
                ;
            }
            stringsAdd(toolP, &fields, upperString(toolP, atP, length));
        }
        if( (fields.count < 3) || !octalValue(fields.itemsP[2], &value) )
        {
            continue;
        }
        atP = (fields.itemsP[0] + strspn(fields.itemsP[0], "\""));
        length = strcspn(atP, "\"");
        namesSet(toolP, valuesP, poolString(toolP, atP, length), value, false);
    }
    namesSet(toolP, valuesP, "I", INDIRECT, true);
}

// Appends the tokens of a statement to the list.
// A token is a name with its dots, a number, $D, or any other character alone.
void
lexPass(Tool *toolP, const char *textP, size_t length, Strings *tokensP)
{
const char *endP;
const char *atP;

    endP = (textP + length);
    while( textP < endP )
    {
        if( isBlank(*textP) )
        {
            ++textP;
            continue;
        }
        atP = (textP + 1);
        if( isLetter(*textP) || (*textP == '_') || (*textP == '.') )
        {
            while( (atP < endP) && (isWordChar(*atP) || (*atP == '.')) )
            {
                ++atP;
            }
        }
        else if( isDigit(*textP) )
        {
            // am1's decimal number is one token, its 0d with its digits.
            if( (*textP == '0') && ((endP - textP) > 2) && ((*atP == 'd') || (*atP == 'D'))
                && isDigit(atP[1]) )
            {
                ++atP;
            }
            while( (atP < endP) && isDigit(*atP) )
            {
                ++atP;
            }
        }
        else if( (*textP == '$') && (atP < endP) && (*atP == 'D') )
        {
            ++atP;
        }
        stringsAdd(toolP, tokensP, poolString(toolP, textP, (size_t)(atP - textP)));
        textP = atP;
    }
}

// Adds two words as the machine does, in one's complement.
// A sum of -0 becomes 0.
Value
onesAdd(Value a, Value b)
{
Value sum;

    sum = (a + b);
    if( sum > WORDMASK )
    {
        sum = ((sum + 1) & WORDMASK);
    }
    return((sum == WORDMASK) ? 0:sum);
}

// Subtracts b from a as the machine does, in one's complement.
// The result is -0 only for -0 less 0.
static Value
onesSubtract(Value a, Value b)
{
    if( (a == WORDMASK) && !b )
    {
        return(WORDMASK);
    }
    return(onesAdd(a, (b ^ WORDMASK)));
}

// Returns a word's magnitude, 17 bits.
static Value
magnitudeOf(Value word)
{
    word &= WORDMASK;
    return((word & SIGNBIT) ? (word ^ WORDMASK):word);
}

// Multiplies two words as PASS does.
// The result is the low 18 bits of the product's magnitude, complemented when the product is
// negative.
// A product with a zero of either sign is 0.
static Value
onesMultiply(Value a, Value b)
{
Value product;
Value word;

    product = (magnitudeOf(a) * magnitudeOf(b));
    word = (product & WORDMASK);
    return((product && ((a ^ b) & SIGNBIT)) ? (word ^ WORDMASK):word);
}

// Divides a by b as PASS does, on their magnitudes, and complements the quotient when their signs
// differ, which makes a zero -0.
// The result is 0 when b is a zero of either sign.
static Value
onesDivide(Value a, Value b)
{
Value quotient;

    if( !magnitudeOf(b) )
    {
        return(0);
    }
    quotient = (magnitudeOf(a) / magnitudeOf(b));
    return(((a ^ b) & SIGNBIT) ? (quotient ^ WORDMASK):quotient);
}

static void
modelError(Model *mP, int line, const char *codeP, const char *nameP)
{
ModelError *errorP;

    mP->errorsP = poolGrow(mP->toolP, mP->errorsP, mP->nErrors, &mP->maxErrors,
        sizeof(*mP->errorsP));
    errorP = &mP->errorsP[mP->nErrors++];
    errorP->line = line;
    errorP->codeP = codeP;
    errorP->nameP = nameP;
}

// Keeps the most words the symbol table has needed, and where.
static void
notePeak(Model *mP)
{
int words;

    words = ((SYMBOLWORDS * mP->nTable) + (REFWORDS * mP->refs));
    if( words > mP->peakWords )
    {
        mP->peakWords = words;
        mP->peakSymbols = mP->nTable;
        mP->peakRefs = mP->refs;
        mP->peakLine = mP->line;
    }
}

// Returns the last symbol of that name in the table from first up to end, or NULL.
static Symbol *
lastSymbol(const Model *mP, int first, int end, const char *nameP)
{
int i;

    for( i = (end - 1); i >= first; --i )
    {
        if( strcmp(mP->tableP[i]->nameP, nameP) == 0 )
        {
            return(mP->tableP[i]);
        }
    }
    return(NULL);
}

// Returns the current block's symbol of that name, or NULL.
static Symbol *
findHere(const Model *mP, const char *nameP)
{
int i;

    for( i = (mP->nTable - 1); i >= 0; --i )
    {
        if( (mP->tableP[i]->level == mP->level) && (strcmp(mP->tableP[i]->nameP, nameP) == 0) )
        {
            return(mP->tableP[i]);
        }
    }
    return(NULL);
}

// Puts a symbol at the table's end.
static void
tableAdd(Model *mP, Symbol *symbolP)
{
    mP->tableP = poolGrow(mP->toolP, mP->tableP, mP->nTable, &mP->maxTable,
        sizeof(*mP->tableP));
    mP->tableP[mP->nTable++] = symbolP;
}

// Makes a symbol of the current block and returns it.
static Symbol *
enterSymbol(Model *mP, const char *nameP, bool defined, Value value)
{
Symbol *symbolP;

    symbolP = poolGet(mP->toolP, sizeof(*symbolP));
    symbolP->nameP = nameP;
    symbolP->defined = defined;
    symbolP->value = value;
    symbolP->level = mP->level;
    tableAdd(mP, symbolP);
    notePeak(mP);
    return(symbolP);
}

// Returns a name's value, with a term when it is a forward reference.
static Operand
referTo(Model *mP, const char *nameP)
{
Operand result = { 0, NULL };
Symbol *symbolP;

    if( (symbolP = findHere(mP, nameP)) )
    {
        if( symbolP->defined )
        {
            ++mP->lookHere;
            result.value = symbolP->value;
            return(result);
        }
        ++mP->lookForward;
    }
    else if( !lastSymbol(mP, 0, mP->nTable, nameP)
        && namesGet(mP->permP, nameP, &result.value) )
    {
        ++mP->lookPerm;
        return(result);
    }
    else
    {
        ++mP->lookNew;
        symbolP = enterSymbol(mP, nameP, false, 0);
    }
    result.termsP = poolGet(mP->toolP, sizeof(*result.termsP));
    result.termsP->symbolP = symbolP;
    result.termsP->sign = 1;
    return(result);
}

// Gives a value to every reference a symbol has waiting.
static void
resolveRefs(Model *mP, Symbol *symbolP, Value value)
{
Ref *refP;

    for( refP = symbolP->refsP; refP; refP = refP->nextP )
    {
        if( (refP->loc / IMAGERECORD) != mP->imageRecord )
        {
            ++mP->fixups;
        }
        --mP->refs;
        mP->fixes[refP->loc] = onesAdd(mP->fixes[refP->loc],
            ((refP->sign > 0) ? value:(value ^ WORDMASK)));
        mP->isFixed[refP->loc] = true;
    }
    symbolP->refsP = NULL;
}

// Defines a name in the current block. global is a ^ name's, and redefine an assignment's.
// A permanent name may only be given the value it has.
static void
defineName(Model *mP, const char *nameP, Value value, bool global, bool redefine)
{
Symbol *symbolP;
Value permanent;

    ++mP->lookDefine;
    if( namesGet(mP->permP, nameP, &permanent) )
    {
        if( permanent != value )
        {
            modelError(mP, mP->line, "MDS", nameP);
        }
        return;
    }
    if( !(symbolP = findHere(mP, nameP)) )
    {
        symbolP = enterSymbol(mP, nameP, true, value);
        symbolP->global = global;
        return;
    }
    if( symbolP->defined )
    {
        if( !redefine )
        {
            modelError(mP, mP->line, "MDS", nameP);
        }
        symbolP->value = value;
        return;
    }
    resolveRefs(mP, symbolP, value);
    symbolP->defined = true;
    symbolP->macroP = NULL;
    symbolP->value = value;
    symbolP->global = (symbolP->global || symbolP->declared || global);
    notePeak(mP);
}

// Does GLOBAL for one name.
// The name takes an enclosing block's value when one has it defined.
void
modelGlobal(Model *mP, const char *nameP)
{
Symbol *symbolP;
Symbol *outerP;
int i;

    ++mP->lookGlobal;
    if( (symbolP = findHere(mP, nameP)) )
    {
        if( !symbolP->defined )
        {
            symbolP->declared = true;
        }
        return;
    }
    outerP = NULL;
    for( i = 0; i < mP->nTable; ++i )
    {
        symbolP = mP->tableP[i];
        if( symbolP->defined && (symbolP->level < mP->level)
            && (strcmp(symbolP->nameP, nameP) == 0) )
        {
            outerP = symbolP;
        }
    }
    symbolP = enterSymbol(mP, nameP, (outerP != NULL), (outerP ? outerP->value:0));
    symbolP->declared = true;
}

// Notes where the next block's symbols begin.
static void
startsAdd(Model *mP)
{
    mP->startsP = poolGrow(mP->toolP, mP->startsP, mP->nStarts, &mP->maxStarts,
        sizeof(*mP->startsP));
    mP->startsP[mP->nStarts++] = mP->nTable;
}

void
modelBegin(Model *mP)
{
    ++mP->level;
    if( mP->level > mP->maxLevel )
    {
        mP->maxLevel = mP->level;
    }
    startsAdd(mP);
}

// Ends a block.
// Its names seen outside it, and its references with no value yet, go to the enclosing block.
// A macro stays in its block.
void
modelEnd(Model *mP)
{
Symbol *symbolP;
Symbol *outerP;
Ref **lastPP;
int start;
int end;
int outer;
int i;

    if( mP->nStarts < 2 )
    {
        modelError(mP, mP->line, "ICH", "END");
        return;
    }
    start = mP->startsP[--mP->nStarts];
    outer = mP->startsP[mP->nStarts - 1];
    end = mP->nTable;

    // The survivors move down over the block's symbols, never past the one being looked at.
    mP->nTable = start;
    for( i = start; i < end; ++i )
    {
        symbolP = mP->tableP[i];
        if( symbolP->defined ? !symbolP->global:!symbolP->refsP )
        {
            continue;
        }
        outerP = lastSymbol(mP, outer, start, symbolP->nameP);
        if( outerP && symbolP->defined )
        {
            if( outerP->defined )
            {
                modelError(mP, mP->line, "MDS", symbolP->nameP);
                continue;
            }
            resolveRefs(mP, outerP, symbolP->value);
            outerP->defined = true;
            outerP->value = symbolP->value;
            outerP->global = true;
            continue;
        }
        if( outerP )
        {
            if( outerP->defined )
            {
                resolveRefs(mP, symbolP, outerP->value);
                continue;
            }
            for( lastPP = &symbolP->refsP; *lastPP; lastPP = &(*lastPP)->nextP )
            {
                ;
            }
            *lastPP = outerP->refsP;
            outerP->refsP = symbolP->refsP;
            continue;
        }
        symbolP->level = (mP->level - 1);
        symbolP->macroP = NULL;
        tableAdd(mP, symbolP);
    }
    --mP->level;
    notePeak(mP);
}

// Stores a word and its forward references.
// lits is how many literals' addresses it holds, the last lits of lineLitsP.
static void
storeWord(Model *mP, Value loc, Operand word, int lits)
{
Term *termP;
Ref *refP;

    if( (loc > mP->storage) || (loc > BLOCKTOP) )
    {
        modelError(mP, mP->line, "CFL", poolPrint(mP->toolP, "%llo", (unsigned long long)loc));
        return;
    }
    if( (loc / IMAGERECORD) != mP->imageRecord )
    {
        ++mP->swaps;
        mP->imageRecord = (int)(loc / IMAGERECORD);
    }
    mP->have[loc] = true;
    mP->words[loc] = word.value;
    mP->nWordLits[loc] = lits;
    mP->wordLit[loc] = (lits ? mP->lineLitsP[mP->nLineLits - lits]:0);
    for( termP = word.termsP; termP; termP = termP->nextP )
    {
        refP = poolGet(mP->toolP, sizeof(*refP));
        refP->loc = (int)loc;
        refP->sign = termP->sign;
        refP->nextP = termP->symbolP->refsP;
        termP->symbolP->refsP = refP;
        ++mP->refs;
    }
    notePeak(mP);
}

// Places a literal, whose own literals are the last inner of lineLitsP, and returns its address.
// A storage pointer below the location is the error CFL, and gives 0.
static Operand
placeLiteral(Model *mP, Operand word, int inner)
{
Operand result = { 0, NULL };
bool known;
bool shared;
int i;

    ++mP->litSites;
    if( mP->storage < mP->dot )
    {
        modelError(mP, mP->line, "CFL", "");
        mP->nLineLits -= inner;
        return(result);
    }
    known = !word.termsP;
    if( known )
    {
        ++mP->litKnown;
    }

    // PASS never shares a literal of -0, which marks an unshared word in its table.
    shared = (known && (word.value != WORDMASK));
    i = mP->nPool;
    if( shared )
    {
        for( i = 0; (i < mP->nPool) && (mP->poolP[i].value != word.value); ++i )
        {
            ;
        }
    }
    if( i < mP->nPool )
    {
        ++mP->litPooled;
        result.value = mP->poolP[i].loc;
    }
    else
    {
        result.value = mP->storage;
        storeWord(mP, mP->storage, word, inner);
        mP->isLiteral[mP->storage] = true;
        if( mP->storage < mP->literalLow )
        {
            mP->literalLow = mP->storage;
        }
        --mP->storage;
        if( shared )
        {
            mP->poolP = poolGrow(mP->toolP, mP->poolP, mP->nPool, &mP->maxPool,
                sizeof(*mP->poolP));
            mP->poolP[mP->nPool].value = word.value;
            mP->poolP[mP->nPool].loc = (int)result.value;
            ++mP->nPool;
        }
    }
    mP->nLineLits -= inner;
    mP->lineLitsP = poolGrow(mP->toolP, mP->lineLitsP, mP->nLineLits, &mP->maxLineLits,
        sizeof(*mP->lineLitsP));
    mP->lineLitsP[mP->nLineLits++] = result.value;
    return(result);
}

// Returns the token at the cursor, or NULL at the end or at the stop token.
static const char *
tokenAt(const Cursor *cP, const char *stopP)
{
const char *tokenP;

    if( cP->at >= cP->tokensP->count )
    {
        return(NULL);
    }
    tokenP = cP->tokensP->itemsP[cP->at];
    return((stopP && (strcmp(tokenP, stopP) == 0)) ? NULL:tokenP);
}

// Returns true when a token is that one character.
static bool
isMark(const char *tokenP, char mark)
{
    return(tokenP && (tokenP[0] == mark) && !tokenP[1]);
}

// Changes the sign of an operand, by complement.
static Operand
negated(Operand operand)
{
Term *termP;

    operand.value ^= WORDMASK;
    for( termP = operand.termsP; termP; termP = termP->nextP )
    {
        termP->sign = -termP->sign;
    }
    return(operand);
}

// Reads the number after $D.
// One that is missing or is not a number is the error ICH, and 0.
static Value
decimalAt(Model *mP, Cursor *cP)
{
const char *tokenP;
Value value;

    tokenP = tokenAt(cP, NULL);
    if( !tokenP || !isDigit(*tokenP) )
    {
        modelError(mP, mP->line, "ICH", "");
        return(0);
    }
    ++cP->at;
    for( value = 0; *tokenP; ++tokenP )
    {
        if( !isDigit(*tokenP) || (value > (INT64_MAX / 100)) )
        {
            modelError(mP, mP->line, "ICH", "");
            return(0);
        }
        value = ((value * 10) + (*tokenP - '0'));
    }
    return(value);
}

// Defines the name of a variable as the storage pointer's word, unless its block has defined it,
// and returns the name's value.
static Operand
variableOf(Model *mP, const char *nameP, bool up)
{
Operand result = { 0, NULL };
Symbol *symbolP;

    if( (symbolP = findHere(mP, nameP)) && symbolP->defined )
    {
        return(referTo(mP, nameP));
    }
    if( mP->storage < mP->dot )
    {
        modelError(mP, mP->line, "CFL", nameP);
        return(result);
    }
    result.value = mP->storage;
    --mP->storage;
    defineName(mP, nameP, result.value, up, false);
    return(result);
}

// Evaluates one operand with the signs before it.
// A missing one is the error ICH, and 0.
static Operand
factorOf(Model *mP, Cursor *cP, const char *stopP)
{
Operand result = { 0, NULL };
const char *tokenP;
bool negative;
int first;

    negative = false;
    while( isMark((tokenP = tokenAt(cP, stopP)), '-') || isMark(tokenP, '+') )
    {
        negative = (negative != (*tokenP == '-'));
        ++cP->at;
    }
    if( !tokenP )
    {
        modelError(mP, mP->line, "ICH", "");
        return(result);
    }
    ++cP->at;
    if( isMark(tokenP, '(') )
    {
        result = logicOf(mP, cP, ")");
        ++cP->at;
    }
    else if( isMark(tokenP, '[') )
    {
        first = mP->nLineLits;
        result = logicOf(mP, cP, "]");
        ++cP->at;
        result = placeLiteral(mP, result, (mP->nLineLits - first));
    }
    else if( strcmp(tokenP, "$D") == 0 )
    {
        result.value = decimalAt(mP, cP);
    }
    else if( isMark(tokenP, '.') )
    {
        result.value = mP->dot;
    }
    else if( (strcmp(tokenP, TOKENVAR) == 0) || (strcmp(tokenP, TOKENUPVAR) == 0) )
    {
        // The caller gives a name after each of these.
        result = variableOf(mP, cP->tokensP->itemsP[cP->at++], (*tokenP == *TOKENUPVAR));
    }
    else if( isDigit(*tokenP) && (strspn(tokenP, "0123456789") == strlen(tokenP)) )
    {
        if( !octalValue(tokenP, &result.value) )
        {
            modelError(mP, mP->line, "ICH", "");
        }
    }
    else
    {
        result = referTo(mP, tokenP);
    }
    return(negative ? negated(result):result);
}

// Evaluates a product or a quotient.
// Their operands must be known.
// A division by 0 is the error ICH, and gives 0.
static Operand
productOf(Model *mP, Cursor *cP, const char *stopP)
{
Operand left;
Operand right;
const char *tokenP;

    left = factorOf(mP, cP, stopP);
    while( isMark((tokenP = tokenAt(cP, stopP)), '*') || isMark(tokenP, '/') )
    {
        ++cP->at;
        right = factorOf(mP, cP, stopP);
        if( left.termsP || right.termsP )
        {
            modelError(mP, mP->line, "IUS", "");
        }
        if( *tokenP == '*' )
        {
            left.value = onesMultiply(left.value, right.value);
        }
        else
        {
            if( !magnitudeOf(right.value) )
            {
                modelError(mP, mP->line, "ICH", "");
            }
            left.value = onesDivide(left.value, right.value);
        }
        left.termsP = NULL;
    }
    return(left);
}

// Evaluates a sum or a difference, up to an and, an or, or the stop token.
// A term with no operator before it is added.
static Operand
sumOf(Model *mP, Cursor *cP, const char *stopP)
{
Operand left;
Operand right;
Term **lastPP;
const char *tokenP;

    left = productOf(mP, cP, stopP);
    while( (tokenP = tokenAt(cP, stopP)) && !isMark(tokenP, *TOKENAND)
        && !isMark(tokenP, *TOKENOR) )
    {
        if( isMark(tokenP, '+') || isMark(tokenP, '-') )
        {
            ++cP->at;
        }
        right = productOf(mP, cP, stopP);
        if( isMark(tokenP, '-') )
        {
            left.value = onesSubtract(left.value, right.value);
            right = negated(right);
        }
        else
        {
            left.value = onesAdd(left.value, right.value);
        }
        for( lastPP = &left.termsP; *lastPP; lastPP = &(*lastPP)->nextP )
        {
            ;
        }
        *lastPP = right.termsP;
    }
    return(left);
}

// Evaluates an expression up to the stop token, or to the end when stopP is NULL.
// The operands of and and or must be known.
static Operand
logicOf(Model *mP, Cursor *cP, const char *stopP)
{
Operand left;
Operand right;
const char *tokenP;

    left = sumOf(mP, cP, stopP);
    while( (tokenP = tokenAt(cP, stopP)) )
    {
        ++cP->at;
        right = sumOf(mP, cP, stopP);
        if( left.termsP || right.termsP )
        {
            modelError(mP, mP->line, "IUS", "");
        }
        left.value = (isMark(tokenP, *TOKENAND) ? (left.value & right.value)
            :(left.value | right.value));
        left.termsP = NULL;
    }
    return(left);
}

// Evaluates a statement's expression, from its token first on.
static Operand
expressionFrom(Model *mP, const Strings *tokensP, int first)
{
Cursor cursor;

    cursor.tokensP = tokensP;
    cursor.at = first;
    return(logicOf(mP, &cursor, NULL));
}

// Evaluates an expression that must be known, from its token first on.
// A forward reference in it is the error IUS, printed with nameP.
static Value
knownFrom(Model *mP, const Strings *tokensP, int first, const char *nameP)
{
Operand word;

    word = expressionFrom(mP, tokensP, first);
    if( word.termsP )
    {
        modelError(mP, mP->line, "IUS", nameP);
    }
    return(word.value);
}

// Sets the location to an address.
static void
setLocation(Model *mP, Value value)
{
    mP->dot = (value & 07777);
}

// Sets the storage pointer.
// A value past the block's top is the error IPS.
static void
setStorage(Model *mP, Value value)
{
    if( value > BLOCKTOP )
    {
        modelError(mP, mP->line, "IPS", "");
        return;
    }
    mP->storage = value;

    // PASS shares only the literals placed since the last SETTOP.
    mP->nPool = 0;
}

// Defines a label at the location. up is a ^ label's.
void
modelLabel(Model *mP, const char *nameP, bool up)
{
    defineName(mP, nameP, mP->dot, up, false);
}

// Returns the value of an expression that must be known.
Value
modelKnown(Model *mP, const Strings *tokensP)
{
    return(knownFrom(mP, tokensP, 0, ""));
}

// Does ORG.
void
modelOrg(Model *mP, const Strings *tokensP)
{
    setLocation(mP, modelKnown(mP, tokensP));
}

// Does SETTOP.
void
modelSettop(Model *mP, const Strings *tokensP)
{
    setStorage(mP, modelKnown(mP, tokensP));
}

// Gives a name the value of an expression.
void
modelAssign(Model *mP, const char *nameP, bool up, const Strings *tokensP)
{
    defineName(mP, nameP, knownFrom(mP, tokensP, 0, nameP), up, true);
}

// Gives a name of INTEGER or ARRAY its words of the storage, its value the lowest one's address.
// No words is the error IPS, and words that would meet the program CFL.
void
modelStorage(Model *mP, const char *nameP, bool up, Value words)
{
    if( !words || (words & SIGNBIT) )
    {
        modelError(mP, mP->line, "IPS", nameP);
        return;
    }
    if( (mP->storage - words + 1) < mP->dot )
    {
        modelError(mP, mP->line, "CFL", nameP);
        return;
    }
    mP->storage -= words;
    defineName(mP, nameP, (mP->storage + 1), up, false);

    // The literals after an array share none placed before it, as after SETTOP.
    if( words > 1 )
    {
        mP->nPool = 0;
    }
}

// Puts an expression's word at the location, which moves on.
void
modelWord(Model *mP, const Strings *tokensP)
{
Operand word;

    mP->nLineLits = 0;
    word = expressionFrom(mP, tokensP, 0);
    storeWord(mP, mP->dot, word, mP->nLineLits);
    ++mP->dot;
}

// Makes a name of the current block a macro's, in place of a value or a macro it had.
// References to it that wait are kept.
// A permanent name is the error MDS.
void
modelMacro(Model *mP, const char *nameP, const void *macroP)
{
Symbol *symbolP;

    if( namesGet(mP->permP, nameP, NULL) )
    {
        modelError(mP, mP->line, "MDS", nameP);
        return;
    }
    if( !(symbolP = findHere(mP, nameP)) )
    {
        symbolP = enterSymbol(mP, nameP, false, 0);
    }
    symbolP->defined = false;
    symbolP->global = false;
    symbolP->declared = false;
    symbolP->macroP = macroP;
}

// Returns the macro of that name in the innermost block that has one, or NULL.
const void *
modelFindMacro(const Model *mP, const char *nameP)
{
int i;

    for( i = (mP->nTable - 1); i >= 0; --i )
    {
        if( mP->tableP[i]->macroP && (strcmp(mP->tableP[i]->nameP, nameP) == 0) )
        {
            return(mP->tableP[i]->macroP);
        }
    }
    return(NULL);
}

// Defines the labels a line begins with, each a name, a colon and a space, and returns the
// place after them.
static const char *
takeLabels(Model *mP, const char *lineP)
{
const char *nameP;
const char *atP;

    for( ;; )
    {
        nameP = (lineP + (*lineP == '^'));
        if( ((*nameP < 'A') || (*nameP > 'Z')) && (*nameP != '.') )
        {
            return(lineP);
        }
        atP = nameP;
        while( ((*atP >= 'A') && (*atP <= 'Z')) || isDigit(*atP) || (*atP == '.') )
        {
            ++atP;
        }
        if( (atP[0] != ':') || (atP[1] != ' ') )
        {
            return(lineP);
        }
        modelLabel(mP, poolString(mP->toolP, nameP, (size_t)(atP - nameP)), (nameP != lineP));
        lineP = (atP + 2);
    }
}

// Assembles one line, its labels and a statement.
static void
assembleLine(Model *mP, const char *lineP)
{
Strings tokens = { NULL, 0, 0 };
const char *headP;
int i;

    lineP = takeLabels(mP, lineP);
    lexPass(mP->toolP, lineP, strcspn(lineP, "<"), &tokens);
    if( !tokens.count )
    {
        return;
    }
    headP = tokens.itemsP[0];
    if( strcmp(headP, "BEGIN") == 0 )
    {
        modelBegin(mP);
    }
    else if( strcmp(headP, "END") == 0 )
    {
        modelEnd(mP);
    }
    else if( strcmp(headP, "GLOBAL") == 0 )
    {
        for( i = 1; i < tokens.count; ++i )
        {
            if( !isMark(tokens.itemsP[i], ',') )
            {
                modelGlobal(mP, tokens.itemsP[i]);
            }
        }
    }
    else if( strcmp(headP, "ORG") == 0 )
    {
        setLocation(mP, knownFrom(mP, &tokens, 1, ""));
    }
    else if( strcmp(headP, "SETTOP") == 0 )
    {
        setStorage(mP, knownFrom(mP, &tokens, 1, ""));
    }
    else if( (tokens.count > 1) && isMark(tokens.itemsP[1], '=') )
    {
        defineName(mP, headP, knownFrom(mP, &tokens, 2, headP), false, true);
    }
    else
    {
        modelWord(mP, &tokens);
    }
}

// Makes a model with PASS's permanent names, on the tool.
Model *
modelNew(Tool *toolP, const Names *permP)
{
Model *mP;

    mP = poolGet(toolP, sizeof(*mP));
    mP->toolP = toolP;
    mP->permP = permP;
    mP->storage = BLOCKTOP;
    mP->literalLow = BLOCKWORDS;
    mP->imageRecord = -1;
    startsAdd(mP);
    return(mP);
}

// Ends the text.
// The words are then in the model's have and words, and what was wrong in its errors.
void
modelFinish(Model *mP)
{
Symbol *symbolP;
int i;

    if( mP->level )
    {
        modelError(mP, mP->line, "EOF", "");
    }
    for( i = 0; i < mP->nTable; ++i )
    {
        symbolP = mP->tableP[i];
        if( !symbolP->defined && symbolP->refsP )
        {
            modelError(mP, 0, "UDS", symbolP->nameP);
        }
    }
    for( i = 0; i < BLOCKWORDS; ++i )
    {
        if( mP->have[i] && mP->isFixed[i] )
        {
            mP->words[i] = onesAdd(mP->words[i], mP->fixes[i]);
        }
    }
}

// Assembles a text of one statement a line, in the forms tv2pass and am1pass write, and ends it.
void
modelRun(Model *mP, const Strings *linesP)
{
int i;

    for( i = 0; i < linesP->count; ++i )
    {
        mP->line = (i + 1);
        assembleLine(mP, linesP->itemsP[i]);
    }
    modelFinish(mP);
}
