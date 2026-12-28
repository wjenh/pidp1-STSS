/*
 * am1pass makes a PASS text from an am1 program of STSS, for Zeus's PASS to assemble.
 * The am1 source stays the program's source, and the text is made again at every build.
 *
 * Usage: am1pass srcdir am1base out.txt [-b bank] [-l lower] [--blocks]
 * where:
 * srcdir   - the directory of Zeus's am1 sources, whose zeuspass.am1, zeusrvts.am1 and zeus.ah give
 *            PASS's names and limits.
 *            am1's permanent symbols are read from Tools/AM1/permsyms.def in a directory above it,
 *            or else in the installed pidp1-mods.
 * am1base  - the path of the files am1 wrote for the program, without their extensions.
 *            It needs .cpp from am1 -k, .sym and .map from am1 -d, and .dmp from am1 -T.
 * out.txt  - the text to write.
 *            out.txt.map is written beside it, each text line's file and line.
 *            The name is never that of am1's map.
 * -b       - the bank to convert, in octal.
 *            It is 0 when not given.
 * -l       - how much lower than its place the program is assembled, in octal.
 *            PASS's block ends at 7717, and a program above it needs this.
 * --blocks - keeps each local scope as a block of PASS's
 *
 * am1 has done the includes, the macros and the conditions, so none of them is read here.
 * am1source.c places and evaluates every statement and compares it with am1's word.
 * The text is then assembled by the model of PASS and compared with am1's words too.
 * A text that differs, or in which PASS would find an error, is not written.
 *
 * The conversion:
 * - The text is one block, its BEGIN and END the first and last lines.
 *   The names of other banks come first, each an assignment of its address, and SETTOP follows
 *   them.
 * - When the program has more than one bank, a comment on the BEGIN gives the text's bank.
 *   Each name of another bank has six digits and a comment, the bank and the name in that bank's
 *   text, as ZX5G=026666<2 ZX5G.
 *   Zeus's program PATCH finds the address by these and puts it there.
 * - PASS keeps six characters of a name.
 *   Two names alike in them, and a name PASS has a meaning for, get a new one.
 *   A local name has a new one too when its bucket of PASS's table is fuller than others.
 * - With --blocks a local scope is a BEGIN and an END.
 *   A global defined in one is written ^name, and each block opens with GLOBAL for the names it
 *   uses that are already defined outside it.
 * - "label," is "label:" and "n/" is "ORG n".
 *   "table n" is "ORG .+n", and a table of zeros has only its first and last word.
 *   A string is its words.
 * - PASS adds terms where am1 takes their inclusive or, so the constants of a word are combined
 *   here.
 *   What cannot be said by a sum is written as its value.
 * - Literals stay literals, and SETTOP puts them where am1's pool ends.
 *   PASS makes a second literal for a value that is not known yet, so one used more than once
 *   before a name in it is defined is a labeled word in the pool's place.
 * - Comments and asserts are dropped.
 *
 * The exit status is 0 when the text was made, and 1 otherwise.
 *
 * Revision history:
 *
 * 25-Dec-2026 Claude initial version
 * 25-Dec-2026 Claude a text names its bank and where its imports come from, a word that joins an
 *             import and other bits keeps the import, and a bank of labels alone has a text
 * 26-Dec-2026 Claude the comments cleaned for release
 * 27-Dec-2026 Claude passmodel.c's arithmetic is signed, and gives 0 and -0 where PASS does
 * 27-Dec-2026 Claude INTEGER is a keyword of PASS's
 *
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "am1source.h"

#define BUCKETS 16                      // of PASS's symbol table, zeuspass.am1's PNBK
#define ATOMMAX 16                      // the names an expression holds at most
#define GLOBALSALINE 12
#define SHOWNWORDS 10                   // the errors listed at most
#define NEGATIVE ((WORDMASK >> 1) + 1)  // a word's sign bit
#define NONE (-1)
#define BASE 36                         // the letters and digits a made name is counted in

static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

// PASS's keywords longer than the six characters it keeps, as it keeps them.
static const char *cutKeywords[] = { "DECIMA", "EXPUNG", "COMMEN", "INTEGE" };

// What a name of the program is to the text.
typedef struct
{
    const char *textP;                  // its name in the text, or NULL when it has none
    bool isHere;                        // a label of this text
    bool isImport;                      // used here, a label of another bank
    bool everywhere;                    // no other block may use the same name
    bool defined;                       // its definition is above the line being written
    bool forward;                       // used above its definition
    int scope;                          // the block that has it where the text now is
} NameUse;

// A name or a literal in an expression.
typedef struct
{
    int sign;
    const char *textP;
    bool isLiteral;                     // one in brackets
    bool hasValue;                      // PASS's address for it is known here
    Value value;
    int name;                           // its place among the names, or NONE
    int literal;                        // its place among the literals with a label, or NONE
} Atom;

typedef struct
{
    Atom items[ATOMMAX];
    int count;
} Atoms;

// An expression as a constant and a sum of names.
typedef struct
{
    Value constant;
    Atoms atoms;
} Linear;

// A literal's value and the pool it is in.
typedef struct
{
    int pool;
    Value value;
    const char *labelP;                 // its name when it is a labeled word, or NULL
    int uses;
    bool early;                         // used before a name in it was defined
    bool defined;
    bool forward;
    const char *wordP;                  // the word waiting for the pool's place, or NULL
    Atoms atoms;                        // and what is in it
} LiteralUse;

typedef struct
{
    Tool *toolP;
    Program *pP;
    int bank;
    Value lower;
    bool blocks;
    Strings permanents;                 // PASS's names
    Names passValues;                   // those that have a value, with it
    Names shortValues;                  // the same by their first six characters, NONE for no value
    int bucketMax;                      // the names a bucket of PASS's holds
    int pairMax;                        // the pairs its reference stream holds
    NameUse *usesP;                     // by the program's name numbers
    int *importsP;
    int nImports;
    int buckets[BUCKETS];
    LiteralUse *literalsP;
    int nLiterals;
    int maxLiterals;
    int phase;
    Strings *globalsP;                  // each scope's GLOBAL list, from the phase before
    Strings *nextGlobalsP;
    Strings labels;                     // the labels waiting for a line
    Strings lines;
    Strings notes;                      // each line's comment, or ""
    Strings origins;                    // each line's file and line
    NameUse *theirsP[BANKS];            // the names of another bank's text, once they are needed
    int references;                     // the pairs of the text's forward references
    int numbers;                        // the words written as their values
    const char *numberAtP;              // the first of them
} Convert;

static const char *textOf(Convert *cP, const Stmt *stmtP, const Expr *exprP, Value want,
    Atoms *atomsP, bool *forwardP);
static bool linearOf(Convert *cP, const Stmt *stmtP, const Expr *exprP, Linear *outP);

// Prints the usage summary to stderr.
static void
usage(void)
{
    fprintf(stderr,
        "usage: am1pass srcdir am1base out.txt [-b bank] [-l lower] [--blocks]\n"
        "Makes a PASS text from an am1 program. srcdir is the directory of Zeus's am1 sources.\n"
        "am1base is the path of am1's output for the program, without an extension. Make it with\n"
        "am1 -T and then am1 -d -k. out.txt.map is written beside the text, each line's am1 line.\n"
        "-b is the bank to convert and -l how much lower to assemble it, both in octal.\n"
        "--blocks keeps each local scope as a block.\n");
}

// Reads PASS's names, their values and its limits from its source.
static void
readPass(Convert *cP, const char *srcDirP, Names *mnemonicsP)
{
Defines header = { NULL, 0, 0 };
Defines calls = { NULL, 0, 0 };
Defines limits = { NULL, 0, 0 };
Names values = { NULL, 0, 0 };
const char *bucketTextP;
const char *streamTextP;
const char *nameP;
Value value;
bool known;
int i;

    readDefines(cP->toolP, srcDirP, "zeus.ah", &header);
    readPassNames(cP->toolP, srcDirP, &cP->permanents, &calls);
    readMnemonics(cP->toolP, srcDirP, mnemonicsP);
    readCallValues(cP->toolP, &calls, &header, &values);
    readMnemonics(cP->toolP, srcDirP, &values);
    for( i = 0; i < cP->permanents.count; ++i )
    {
        nameP = cP->permanents.itemsP[i];
        known = namesGet(&values, nameP, &value);
        if( known )
        {
            namesSet(cP->toolP, &cP->passValues, nameP, value, true);
        }
        namesSet(cP->toolP, &cP->shortValues,
            poolString(cP->toolP, nameP, strnlen(nameP, PASSNAMEMAX)), (known ? value:NONE),
            true);
    }

    for( i = 0; i < (int)(sizeof(cutKeywords) / sizeof(cutKeywords[0])); ++i )
    {
        namesSet(cP->toolP, &cP->shortValues, cutKeywords[i], NONE, true);
    }

    readDefines(cP->toolP, srcDirP, "zeuspass.am1", &limits);
    bucketTextP = defineGet(&limits, "PBKE");
    streamTextP = defineGet(&limits, "PFXN");
    if( !bucketTextP || !streamTextP )
    {
        toolFail(cP->toolP, "zeuspass.am1 does not define PASS's limits, PBKE and PFXN");
    }
    cP->bucketMax = (int)evalAm1(cP->toolP, bucketTextP, &limits);

    // PFXN is one word more than the stream holds, two words a pair.
    cP->pairMax = (int)((evalAm1(cP->toolP, streamTextP, &limits) - 1) / 2);
}

// Returns a character's IO code without its case, as PASS keeps names.
static Value
nameCode(char c)
{
    if( c == '.' )
    {
        return(075);
    }
    return(((c >= '0') && (c <= '9')) ? (010 + (c - '0')):(022 + (c - 'A')));
}

static Value
rotateRight(Value word, int count)
{
    return(((word >> count) | (word << (18 - count))) & WORDMASK);
}

// Returns the bucket PASS keeps a name in, by zeuspass.am1's hsh on the name's two words.
static int
bucketOf(const char *nameP)
{
Value words[2] = { 0, 0 };
Value sum;
Value hash;
int i;

    for( i = 0; (i < PASSNAMEMAX) && nameP[i]; ++i )
    {
        words[i / 3] |= (nameCode(nameP[i]) << (12 - (6 * (i % 3))));
    }
    sum = addWords(words[0], words[1]);
    hash = (rotateRight(sum, 6) ^ sum);
    hash = (rotateRight(hash, 6) ^ sum);
    return((int)(hash & (BUCKETS - 1)));
}

// Returns the first bucket with the fewest names, or with the most.
static int
bucketWith(const Convert *cP, bool most)
{
int found;
int i;

    found = 0;
    for( i = 1; i < BUCKETS; ++i )
    {
        if( most ? (cP->buckets[i] > cP->buckets[found]):(cP->buckets[i] < cP->buckets[found]) )
        {
            found = i;
        }
    }
    return(found);
}

// Returns true for a name PASS has no meaning for and would take as a name.
static bool
isPassFree(const Convert *cP, const char *nameP)
{
Value value;

    return(strpbrk(nameP, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") && !isPassKeyword(nameP)
        && !namesGet(&cP->shortValues, nameP, &value));
}

// Returns true when a name of the text is that already, in any block.
static bool
isTaken(const Convert *cP, const char *nameP)
{
int i;

    for( i = 0; i < cP->pP->nNames; ++i )
    {
        if( cP->usesP[i].textP && (strcmp(cP->usesP[i].textP, nameP) == 0) )
        {
            return(true);
        }
    }
    for( i = 0; i < cP->nLiterals; ++i )
    {
        if( cP->literalsP[i].labelP && (strcmp(cP->literalsP[i].labelP, nameP) == 0) )
        {
            return(true);
        }
    }
    return(false);
}

// Returns true when a local could not have a name because another that has it could be seen from
// its block, or could see it.
static bool
isMetInBlocks(const Convert *cP, const Name *localP, const char *textP)
{
const Name *otherP;
int i;

    for( i = 0; i < cP->pP->nNames; ++i )
    {
        otherP = cP->pP->namesP[i];
        if( !cP->usesP[i].textP || (strcmp(cP->usesP[i].textP, textP) != 0) )
        {
            continue;
        }
        if( cP->usesP[i].everywhere || scopeInside(cP->pP, localP->owner, otherP->owner)
            || scopeInside(cP->pP, otherP->owner, localP->owner) )
        {
            return(true);
        }
    }
    return(false);
}

// Returns a free name that begins with a prefix and goes in a bucket.
// Two characters are added, or four once those are used up.
static const char *
madeName(Convert *cP, const char *prefixP, int bucket)
{
char name[PASSNAMEMAX + 1];
size_t length;
long number;
long rest;
int digits;

    length = strnlen(prefixP, 2);
    memcpy(name, prefixP, length);
    for( number = 0; number < ((long)BASE * BASE * BASE * BASE); ++number )
    {
        rest = number;
        for( digits = 0; digits < ((number < (BASE * BASE)) ? 2:4); ++digits )
        {
            name[length + (size_t)digits] = alphabet[rest % BASE];
            rest /= BASE;
        }
        name[length + (size_t)digits] = 0;
        if( (bucketOf(name) == bucket) && isPassFree(cP, name) && !isTaken(cP, name) )
        {
            return(poolString(cP->toolP, name, strlen(name)));
        }
    }
    toolFail(cP->toolP, "no name is left that begins with %s", prefixP);
}

// Returns a free name near a refused one, its first characters and two more, in the emptiest
// bucket there is one for.
static const char *
nearName(Convert *cP, const char *refusedP)
{
const char *bestP;
const char *nameP;
size_t keep;
int i;

    bestP = NULL;
    for( keep = 3; keep >= 2; --keep )
    {
        for( i = 0; i < (4 * BASE); ++i )
        {
            nameP = poolPrint(cP->toolP, "%.*s%c%c", (int)keep, refusedP, "QXZJ"[i / BASE],
                alphabet[i % BASE]);
            if( isPassFree(cP, nameP) && !isTaken(cP, nameP) && (!bestP
                || (cP->buckets[bucketOf(nameP)] < cP->buckets[bucketOf(bestP)])) )
            {
                bestP = nameP;
            }
        }
    }
    if( !bestP )
    {
        toolFail(cP->toolP, "no name is left near %s", refusedP);
    }
    return(bestP);
}

// Gives a name of the program its name in the text.
static void
nameOne(Convert *cP, const Name *nameP)
{
NameUse *useP;
char *shortP;
char *atP;
bool inBlock;

    useP = &cP->usesP[nameP->number];
    shortP = upperString(cP->toolP, nameP->nameP, strnlen(nameP->nameP, PASSNAMEMAX));
    for( atP = shortP; (atP = strchr(atP, '_')); )
    {
        *atP = '.';
    }
    inBlock = (cP->blocks && !nameP->global);
    if( isPassFree(cP, shortP)
        && !(inBlock ? isMetInBlocks(cP, nameP, shortP):isTaken(cP, shortP)) )
    {
        useP->textP = shortP;
        useP->everywhere = !inBlock;
    }
    else
    {
        useP->textP = nearName(cP, shortP);
        useP->everywhere = true;
    }
    ++cP->buckets[bucketOf(useP->textP)];
}

// Returns the first name of the text in a bucket, a local one, or any label when anyName is true.
// Returns NULL when there is none.
static Name *
nameInBucket(const Convert *cP, int bucket, bool anyName)
{
const Stmt *stmtP;
int i;

    for( i = 0; i < cP->pP->nStmts; ++i )
    {
        stmtP = &cP->pP->stmtsP[i];
        if( (stmtP->kind == STMT_LABEL) && (stmtP->bank == cP->bank)
            && (anyName || !stmtP->nameP->global)
            && (bucketOf(cP->usesP[stmtP->nameP->number].textP) == bucket) )
        {
            return(stmtP->nameP);
        }
    }
    return(NULL);
}

// Renames local names until the buckets are level.
// A global is renamed only when its bucket has more than PASS holds.
static void
levelBuckets(Convert *cP)
{
const Name *nameP;
NameUse *useP;
int full;
int empty;

    for( ; ; )
    {
        full = bucketWith(cP, true);
        empty = bucketWith(cP, false);
        if( (cP->buckets[full] - cP->buckets[empty]) <= 1 )
        {
            return;
        }
        if( !(nameP = nameInBucket(cP, full, false)) )
        {
            if( cP->buckets[full] <= cP->bucketMax )
            {
                return;
            }
            if( !(nameP = nameInBucket(cP, full, true)) )
            {
                toolFail(cP->toolP, "%d names of other banks are in one bucket of PASS's",
                    cP->buckets[full]);
            }
        }
        useP = &cP->usesP[nameP->number];
        useP->textP = madeName(cP, useP->textP, empty);
        --cP->buckets[full];
        ++cP->buckets[empty];
    }
}

// Notes the names an expression uses, those of other banks in the order they are met.
static void
noteUses(Convert *cP, const Expr *exprP)
{
NameUse *useP;

    for( ; exprP; exprP = exprP->nextP )
    {
        if( exprP->kind == EXPR_NAME )
        {
            useP = &cP->usesP[exprP->nameP->number];
            if( !useP->isHere && !useP->isImport )
            {
                useP->isImport = true;
                cP->importsP[cP->nImports++] = exprP->nameP->number;
            }
        }
        noteUses(cP, exprP->leftP);
        noteUses(cP, exprP->rightP);
    }
}

// Finds the names of the bank's text and names each for PASS, the globals first.
static void
nameAll(Convert *cP)
{
const Program *pP;
const Stmt *stmtP;
int locals;
int i;

    pP = cP->pP;
    cP->usesP = poolGet(cP->toolP, ((size_t)pP->nNames * sizeof(*cP->usesP)));
    cP->importsP = poolGet(cP->toolP, ((size_t)pP->nNames * sizeof(*cP->importsP)));
    for( i = 0; i < pP->nStmts; ++i )
    {
        stmtP = &pP->stmtsP[i];
        if( (stmtP->kind == STMT_LABEL) && (stmtP->bank == cP->bank) )
        {
            cP->usesP[stmtP->nameP->number].isHere = true;
        }
    }
    for( i = 0; i < pP->nStmts; ++i )
    {
        stmtP = &pP->stmtsP[i];
        if( stmtP->bank == cP->bank )
        {
            noteUses(cP, ((stmtP->kind == STMT_WORD) ? stmtP->exprP:NULL));
            noteUses(cP, stmtP->fillP);
        }
    }
    for( locals = 0; locals < 2; ++locals )
    {
        for( i = 0; i < pP->nStmts; ++i )
        {
            stmtP = &pP->stmtsP[i];
            if( (stmtP->kind == STMT_LABEL) && (stmtP->bank == cP->bank)
                && (stmtP->nameP->global == !locals) )
            {
                nameOne(cP, stmtP->nameP);
            }
        }
        for( i = 0; !locals && (i < cP->nImports); ++i )
        {
            nameOne(cP, pP->namesP[cP->importsP[i]]);
        }
    }
    if( !cP->blocks )
    {
        levelBuckets(cP);
    }
}

// Notes that a block uses a name an outer one has defined, for its GLOBAL list.
static void
noteGlobal(Convert *cP, const Stmt *stmtP, const char *textP, bool defined, int scope)
{
Strings *listP;

    if( !cP->blocks || (stmtP->scope == NOSCOPE) || !defined || (scope == stmtP->scope) )
    {
        return;
    }
    listP = &cP->nextGlobalsP[stmtP->scope];
    if( !stringsHave(listP, textP) )
    {
        stringsAdd(cP->toolP, listP, textP);
    }
}

// Adds an atom to an expression's sum.
static void
atomAdd(Convert *cP, const Stmt *stmtP, Atoms *atomsP, const Atom *atomP)
{
    if( atomsP->count == ATOMMAX )
    {
        toolFail(cP->toolP, "%s: more than %d names in a word", stmtOrigin(cP->pP, stmtP),
            ATOMMAX);
    }
    atomsP->items[atomsP->count++] = *atomP;
}

// Adds the atoms of one sum to another, with their signs changed when sign is -1.
static void
atomsJoin(Convert *cP, const Stmt *stmtP, Atoms *atomsP, const Atoms *moreP, int sign)
{
Atom atom;
int i;

    for( i = 0; i < moreP->count; ++i )
    {
        atom = moreP->items[i];
        atom.sign *= sign;
        atomAdd(cP, stmtP, atomsP, &atom);
    }
}

// Returns true when an atom is used above its definition.
// It then costs a pair of PASS's stream for itself, and is marked, since its definition costs one
// more.
static bool
isForward(Convert *cP, const Atom *atomP)
{
NameUse *useP;
LiteralUse *literalP;

    if( atomP->name != NONE )
    {
        useP = &cP->usesP[atomP->name];
        if( useP->isHere && !useP->defined )
        {
            useP->forward = true;
            return(true);
        }
    }
    if( atomP->literal != NONE )
    {
        literalP = &cP->literalsP[atomP->literal];
        if( !literalP->defined )
        {
            literalP->forward = true;
            return(true);
        }
    }
    return(false);
}

// Counts the pairs a word's names cost.
static void
countForwards(Convert *cP, const Atoms *atomsP)
{
int i;

    for( i = 0; i < atomsP->count; ++i )
    {
        cP->references += (isForward(cP, &atomsP->items[i]) ? 1:0);
    }
}

// Returns the place of a value among the literals of a pool, added when it is new.
static int
literalPlace(Convert *cP, int pool, Value value)
{
int i;

    for( i = 0; i < cP->nLiterals; ++i )
    {
        if( (cP->literalsP[i].pool == pool) && (cP->literalsP[i].value == value) )
        {
            return(i);
        }
    }
    cP->literalsP = poolGrow(cP->toolP, cP->literalsP, cP->nLiterals, &cP->maxLiterals,
        sizeof(*cP->literalsP));
    memset(&cP->literalsP[i], 0, sizeof(*cP->literalsP));
    cP->literalsP[i].pool = pool;
    cP->literalsP[i].value = value;
    return(cP->nLiterals++);
}

// Makes a literal's atom, its text in brackets or its label.
// The word of a labeled one waits for the pool's place.
static void
literalAtom(Convert *cP, const Stmt *stmtP, const Expr *exprP, Atom *atomP)
{
LiteralUse *literalP;
const char *textP;
Atoms atoms;
Value value;
bool forward;
int place;

    value = exprValue(cP->pP, stmtP, exprP->leftP);
    textP = textOf(cP, stmtP, exprP->leftP, value, &atoms, &forward);
    place = literalPlace(cP, poolAfter(cP->pP, stmtP), value);
    literalP = &cP->literalsP[place];
    if( literalP->labelP )
    {
        if( !literalP->wordP && !literalP->defined )
        {
            literalP->wordP = textP;
            literalP->atoms = atoms;
        }
        atomP->textP = literalP->labelP;
        atomP->literal = place;
        noteGlobal(cP, stmtP, literalP->labelP, literalP->defined, NOSCOPE);
        return;
    }
    if( cP->phase == 1 )
    {
        ++literalP->uses;
        literalP->early = (literalP->early || forward);
    }
    else
    {
        countForwards(cP, &atoms);
    }
    atomP->textP = poolPrint(cP->toolP, "[%s]", textP);
    atomP->isLiteral = true;
}

// Finds the value of a sum.
// Returns false when a literal is in it, whose address is PASS's to choose.
static bool
linearValue(const Linear *sumP, Value *valueP)
{
const Atom *atomP;
int i;

    *valueP = sumP->constant;
    for( i = 0; i < sumP->atoms.count; ++i )
    {
        atomP = &sumP->atoms.items[i];
        if( !atomP->hasValue )
        {
            return(false);
        }
        *valueP = addWords(*valueP,
            ((atomP->sign > 0) ? atomP->value:(atomP->value ^ WORDMASK)));
    }
    return(true);
}

// Joins to a sum another that am1 takes the inclusive or of with it.
// Notes:
// - A label with its bank taken away has a negative constant.
//   It shares bits with the other constant when the two values share none, and the or is then the
//   sum.
static void
linearJoin(Convert *cP, const Stmt *stmtP, Linear *outP, const Linear *moreP)
{
Value value;
Value more;

    if( (outP->constant & moreP->constant) && linearValue(outP, &value)
        && linearValue(moreP, &more) && !(value & more) )
    {
        outP->constant = addWords(outP->constant, moreP->constant);
    }
    else
    {
        outP->constant |= moreP->constant;
    }
    atomsJoin(cP, stmtP, &outP->atoms, &moreP->atoms, 1);
}

// Makes the sum of a list of terms am1 takes the inclusive or of, their constants combined.
// Returns false when a term is no sum.
static bool
linearTerms(Convert *cP, const Stmt *stmtP, const Expr *termP, Linear *outP)
{
Linear term;

    memset(outP, 0, sizeof(*outP));
    for( ; termP; termP = termP->nextP )
    {
        if( !linearOf(cP, stmtP, termP, &term) )
        {
            return(false);
        }
        linearJoin(cP, stmtP, outP, &term);
    }
    return(true);
}

// Makes the sum of a binary expression.
// Returns false when it is none.
static bool
linearBinary(Convert *cP, const Stmt *stmtP, const Expr *exprP, Linear *outP)
{
Linear right;
const Atom *atomP;
Value value;
Value bank;

    if( !linearOf(cP, stmtP, exprP->leftP, outP) || !linearOf(cP, stmtP, exprP->rightP, &right) )
    {
        return(false);
    }
    if( exprP->op == '|' )
    {
        linearJoin(cP, stmtP, outP, &right);
        return(true);
    }
    if( exprP->op == '+' )
    {
        outP->constant = addWords(outP->constant, right.constant);
        atomsJoin(cP, stmtP, &outP->atoms, &right.atoms, 1);
        return(true);
    }
    if( exprP->op == '-' )
    {
        if( right.constant )
        {
            outP->constant = addWords(outP->constant, (right.constant ^ WORDMASK));
        }
        atomsJoin(cP, stmtP, &outP->atoms, &right.atoms, -1);
        return(true);
    }

    // A label masked to its address in its bank is the label with the bank taken away.
    atomP = &outP->atoms.items[0];
    if( (exprP->op == '&') && !right.atoms.count && (right.constant == BANKMASK)
        && (outP->atoms.count == 1) && (atomP->sign > 0) && (atomP->name != NONE) )
    {
        value = addWords(outP->constant, atomP->value);
        bank = (value & ~(Value)BANKMASK & (CORETOP - 1));
        outP->constant = ((bank == outP->constant) ? 0
            :addWords(outP->constant, (bank ^ WORDMASK)));
        return(true);
    }
    if( outP->atoms.count || right.atoms.count )
    {
        return(false);
    }
    outP->constant = binaryWord(cP->toolP, exprP->op, outP->constant, right.constant);
    return(true);
}

// Makes an expression a constant and a sum of names.
// Returns false when it is not one.
static bool
linearOf(Convert *cP, const Stmt *stmtP, const Expr *exprP, Linear *outP)
{
Atom atom = { .sign = 1, .name = NONE, .literal = NONE };
Linear term;
const NameUse *useP;

    memset(outP, 0, sizeof(*outP));
    switch( exprP->kind )
    {
        case EXPR_NUMBER:
        case EXPR_MNEMONIC:
            outP->constant = exprP->value;
            return(true);

        case EXPR_DOT:
            atom.textP = ".";
            atom.hasValue = true;
            atom.value = (stmtP->at - cP->lower);
            outP->constant = cP->lower;
            break;

        case EXPR_NAME:
            useP = &cP->usesP[exprP->nameP->number];
            atom.textP = useP->textP;
            atom.name = exprP->nameP->number;
            atom.hasValue = true;
            atom.value = exprP->nameP->at;
            if( exprP->banked )
            {
                // The assignment of another bank's name gives it its bank.
                *((exprP->bank != cP->bank) ? &atom.value:&outP->constant)
                    |= ((Value)exprP->bank << BANKSHIFT);
            }
            noteGlobal(cP, stmtP, useP->textP, (useP->isImport || useP->defined), useP->scope);
            break;

        case EXPR_LITERAL:
            literalAtom(cP, stmtP, exprP, &atom);
            break;

        case EXPR_OR:
            return(linearTerms(cP, stmtP, exprP->leftP, outP));

        case EXPR_BINARY:
            return(linearBinary(cP, stmtP, exprP, outP));

        case EXPR_NEGATE:
            if( !linearOf(cP, stmtP, exprP->leftP, &term) )
            {
                return(false);
            }
            outP->constant = (term.constant ? (term.constant ^ WORDMASK):0);
            if( !term.constant && term.atoms.count )
            {
                outP->constant = MINUSZERO;
            }
            atomsJoin(cP, stmtP, &outP->atoms, &term.atoms, -1);
            return(true);

        case EXPR_NOT:
            if( !linearOf(cP, stmtP, exprP->leftP, outP) || outP->atoms.count )
            {
                return(false);
            }
            outP->constant ^= WORDMASK;
            return(true);

        case EXPR_BANKED:
            return(false);
    }
    atomAdd(cP, stmtP, &outP->atoms, &atom);
    return(true);
}

// Returns true when the sum PASS makes of an instruction, a constant and names is the word wanted.
// A literal's address is PASS's to choose, and only its being alone is asked.
static bool
isSumRight(const Linear *sumP, Value instruction, Value want)
{
Value value;

    if( !linearValue(sumP, &value) )
    {
        return(sumP->atoms.count == 1);
    }
    return((instruction ? addWords(instruction, value):value) == want);
}

// Returns a sum as PASS reads it, the names and then the constant.
static const char *
sumText(Convert *cP, const Linear *sumP, bool alone)
{
Text text = { NULL, 0, 0 };
const Atom *atomP;
const char *partP;
int i;

    textAdd(cP->toolP, &text, "", 0);
    for( i = 0; i < sumP->atoms.count; ++i )
    {
        atomP = &sumP->atoms.items[i];
        partP = poolPrint(cP->toolP, "%s%s", ((atomP->sign < 0) ? "-":(text.length ? "+":"")),
            atomP->textP);
        textAdd(cP->toolP, &text, partP, strlen(partP));
    }
    if( (sumP->constant >= NEGATIVE) && sumP->atoms.count )
    {
        partP = poolPrint(cP->toolP, "-%o", (unsigned)(sumP->constant ^ WORDMASK));
        textAdd(cP->toolP, &text, partP, strlen(partP));
    }
    else if( sumP->constant || (alone && !sumP->atoms.count) )
    {
        partP = poolPrint(cP->toolP, "%s%o", (text.length ? "+":""), (unsigned)sumP->constant);
        textAdd(cP->toolP, &text, partP, strlen(partP));
    }
    return(text.textP);
}

// Takes the instruction a word begins with, when PASS has it by the same name, and the i after it.
// Returns its value with its text in *headPP and the terms left in *restPP, or 0.
static Value
takeInstruction(Convert *cP, const Expr *termP, const char **headPP, const Expr **restPP)
{
const char *nameP;
Value value;
Value word;

    *headPP = "";
    *restPP = termP;
    if( termP->kind != EXPR_MNEMONIC )
    {
        return(0);
    }
    nameP = upperString(cP->toolP, termP->spellingP, strlen(termP->spellingP));
    if( (strcmp(nameP, "I") == 0) || !namesGet(&cP->shortValues,
        poolString(cP->toolP, nameP, strnlen(nameP, PASSNAMEMAX)), &value)
        || (value != termP->value) )
    {
        return(0);
    }
    word = value;
    for( termP = termP->nextP; termP && (termP->kind == EXPR_MNEMONIC)
        && (strcmp(termP->spellingP, "i") == 0); termP = termP->nextP )
    {
        if( !(word & termP->value) )
        {
            nameP = poolPrint(cP->toolP, "%s I", nameP);
            word |= termP->value;
        }
    }
    *headPP = nameP;
    *restPP = termP;
    return(word);
}

// Returns the PASS text of an expression am1 gives the value want, with its names and literals in
// *atomsP and whether any is used above its definition in *forwardP.
static const char *
textOf(Convert *cP, const Stmt *stmtP, const Expr *exprP, Value want, Atoms *atomsP,
    bool *forwardP)
{
const Expr *restP;
const char *headP;
const char *tailP;
Linear sum;
Value instruction;
bool hasLiteral;
int i;

    memset(atomsP, 0, sizeof(*atomsP));
    *forwardP = false;
    instruction = takeInstruction(cP, ((exprP->kind == EXPR_OR) ? exprP->leftP:exprP), &headP,
        &restP);
    if( linearTerms(cP, stmtP, restP, &sum) )
    {
        // PASS would add a constant that shares bits with the instruction, and am1 did not.
        if( (sum.constant & instruction) && ((sum.constant < NEGATIVE) || !sum.atoms.count) )
        {
            sum.constant |= instruction;
            instruction = 0;
            headP = "";
        }
        hasLiteral = ((sum.atoms.count == 1) && sum.atoms.items[0].isLiteral);
        if( isSumRight(&sum, instruction, want) )
        {
            if( cP->lower && hasLiteral )
            {
                sum.constant = addWords(sum.constant, cP->lower);
            }
            tailP = sumText(cP, &sum, !*headP);
            for( i = 0; i < sum.atoms.count; ++i )
            {
                *forwardP = (isForward(cP, &sum.atoms.items[i]) || *forwardP);
            }
            *atomsP = sum.atoms;
            return(poolPrint(cP->toolP, "%s%s%s", headP, ((*headP && *tailP) ? " ":""), tailP));
        }
    }
    ++cP->numbers;
    if( !cP->numberAtP )
    {
        cP->numberAtP = stmtOrigin(cP->pP, stmtP);
    }
    return(poolPrint(cP->toolP, "%o", (unsigned)want));
}

// Adds a line that is finished to the text, with no comment.
static void
addLine(Convert *cP, const char *lineP, const char *originP)
{
    stringsAdd(cP->toolP, &cP->lines, lineP);
    stringsAdd(cP->toolP, &cP->notes, "");
    stringsAdd(cP->toolP, &cP->origins, originP);
}

// Adds a line to the text with the labels waiting for one.
// In a text assembled lower, a label is an assignment, since its value is not where the text has
// it.
static void
putLine(Convert *cP, const Stmt *stmtP, const char *textP)
{
const char *lineP;
const char *originP;
int i;

    originP = stmtOrigin(cP->pP, stmtP);
    lineP = "";
    for( i = 0; i < cP->labels.count; ++i )
    {
        if( !cP->lower )
        {
            lineP = poolPrint(cP->toolP, "%s%s: ", lineP, cP->labels.itemsP[i]);
            continue;
        }
        addLine(cP, poolPrint(cP->toolP, "%s=.+%o", cP->labels.itemsP[i],
            (unsigned)cP->lower), originP);
    }
    cP->labels.count = 0;
    lineP = poolPrint(cP->toolP, "%s%s", lineP, textP);
    if( strlen(lineP) > PASSLINEMAX )
    {
        toolFail(cP->toolP, "%s: a line over %d characters, %s", originP, PASSLINEMAX, lineP);
    }
    addLine(cP, lineP, originP);
}

// Gives the last line a comment.
static void
putNote(Convert *cP, const char *noteP)
{
    cP->notes.itemsP[cP->notes.count - 1] = poolPrint(cP->toolP, "<%s", noteP);
}

// Adds a line that is a word and an octal number.
static void
putNumber(Convert *cP, const Stmt *stmtP, const char *wordP, Value value)
{
    putLine(cP, stmtP, poolPrint(cP->toolP, "%s%o", wordP, (unsigned)value));
}

// Adds a statement's word.
static void
putWord(Convert *cP, const Stmt *stmtP, const Expr *exprP)
{
Atoms atoms;
const char *textP;
bool forward;

    textP = textOf(cP, stmtP, exprP, stmtP->value, &atoms, &forward);
    countForwards(cP, &atoms);
    putLine(cP, stmtP, textP);
}

// Adds SETTOP for the literals of the code from a statement on.
// They end where the next pool of am1's does, or at the block's end when there is none.
static void
putSettop(Convert *cP, const Stmt *stmtP, int number)
{
const Pool *poolP;
Value top;
int i;

    top = BLOCKTOP;
    for( i = 0; i < cP->pP->nPools; ++i )
    {
        poolP = &cP->pP->poolsP[i];
        if( (poolP->bank == cP->bank) && (poolP->stmt > number) )
        {
            top = (((poolP->at + poolP->length) - 1) - cP->lower);
            break;
        }
    }
    putNumber(cP, stmtP, "SETTOP ", top);
}

// Adds a table.
// PASS clears what a text does not write, so a table of zeros needs only its ends, and what is past
// PASS's block is left out.
static void
putTable(Convert *cP, const Stmt *stmtP)
{
Value last;
int i;

    last = (((stmtP->at + stmtP->length) - 1) - cP->lower);
    if( !stmtP->fillP )
    {
        putNumber(cP, stmtP, "ORG .+", stmtP->length);
        return;
    }
    if( (stmtP->value == 0) && (stmtP->length > 2) )
    {
        putLine(cP, stmtP, "0");
        putNumber(cP, stmtP, "ORG .+", (stmtP->length - 2));
        if( last <= BLOCKTOP )
        {
            putLine(cP, stmtP, "0");
        }
        return;
    }
    for( i = 0; (i < stmtP->length) && ((stmtP->at - cP->lower) <= BLOCKTOP); ++i )
    {
        putWord(cP, stmtP, stmtP->fillP);
    }
}

// Adds the labeled literals of a pool, in its place, and SETTOP for the code after it.
static void
putPool(Convert *cP, const Stmt *stmtP)
{
LiteralUse *literalP;
int pool;
int i;

    if( !stmtP->length )
    {
        return;
    }
    for( pool = 0; cP->pP->poolsP[pool].stmt != stmtP->number; ++pool )
    {
        ;
    }
    for( i = 0; i < cP->nLiterals; ++i )
    {
        literalP = &cP->literalsP[i];
        if( (literalP->pool != pool) || !literalP->wordP )
        {
            continue;
        }
        stringsAdd(cP->toolP, &cP->labels, literalP->labelP);
        countForwards(cP, &literalP->atoms);
        literalP->defined = true;
        putLine(cP, stmtP, literalP->wordP);
        literalP->wordP = NULL;
    }
    putNumber(cP, stmtP, "ORG ", ((stmtP->at + stmtP->length) - cP->lower));
    putSettop(cP, stmtP, stmtP->number);
}

static int
compareNames(const void *aP, const void *bP)
{
    return(strcmp(*(const char *const *)aP, *(const char *const *)bP));
}

// Opens or closes a block.
// At its end, the globals defined in it become the outer block's.
static void
putScope(Convert *cP, const Stmt *stmtP)
{
Strings *listP;
const char *lineP;
int i;

    if( cP->labels.count )
    {
        putLine(cP, stmtP, "ORG .");
    }
    if( stmtP->kind == STMT_ENDSCOPE )
    {
        putLine(cP, stmtP, "END");
        for( i = 0; i < cP->pP->nNames; ++i )
        {
            if( cP->usesP[i].scope == stmtP->otherScope )
            {
                cP->usesP[i].scope = cP->pP->scopesP[stmtP->otherScope].parent;
            }
        }
        return;
    }
    putLine(cP, stmtP, "BEGIN");
    listP = &cP->globalsP[stmtP->otherScope];
    if( listP->count )
    {
        qsort(listP->itemsP, (size_t)listP->count, sizeof(*listP->itemsP), compareNames);
    }
    lineP = NULL;
    for( i = 0; i < listP->count; ++i )
    {
        lineP = ((i % GLOBALSALINE) ? poolPrint(cP->toolP, "%s, %s", lineP, listP->itemsP[i])
            :poolPrint(cP->toolP, "GLOBAL %s", listP->itemsP[i]));
        if( (((i + 1) % GLOBALSALINE) == 0) || ((i + 1) == listP->count) )
        {
            putLine(cP, stmtP, lineP);
        }
    }
}

// Defines a label, which waits for the next line.
static void
putLabel(Convert *cP, const Stmt *stmtP)
{
NameUse *useP;
bool up;

    useP = &cP->usesP[stmtP->nameP->number];
    useP->defined = true;
    useP->scope = stmtP->scope;
    up = (cP->blocks && stmtP->nameP->global && (stmtP->scope != NOSCOPE));
    stringsAdd(cP->toolP, &cP->labels,
        poolPrint(cP->toolP, "%s%s", (up ? "^":""), useP->textP));
}

// Adds a statement of the bank to the text.
static void
putStatement(Convert *cP, const Stmt *stmtP)
{
int i;

    switch( stmtP->kind )
    {
        case STMT_WORD:
            putWord(cP, stmtP, stmtP->exprP);
            break;

        case STMT_LABEL:
            putLabel(cP, stmtP);
            break;

        case STMT_ORG:
            putNumber(cP, stmtP, "ORG ", (stmtP->to - cP->lower));
            break;

        case STMT_TABLE:
            putTable(cP, stmtP);
            break;

        case STMT_ASCII:
            for( i = 0; i < stmtP->length; ++i )
            {
                putNumber(cP, stmtP, "", stmtP->asciiP[i]);
            }
            break;

        case STMT_SCOPE:
        case STMT_ENDSCOPE:
            if( cP->blocks )
            {
                putScope(cP, stmtP);
            }
            break;

        case STMT_POOL:
            putPool(cP, stmtP);
            break;
    }
}

// Clears what the phase before left of the text being made.
static void
startPhase(Convert *cP)
{
int i;

    cP->lines.count = 0;
    cP->notes.count = 0;
    cP->origins.count = 0;
    cP->labels.count = 0;
    cP->references = 0;
    cP->numbers = 0;
    cP->numberAtP = NULL;
    for( i = 0; i < cP->pP->nNames; ++i )
    {
        cP->usesP[i].defined = false;
        cP->usesP[i].forward = false;
        cP->usesP[i].scope = NOSCOPE;
    }
    for( i = 0; i < cP->nLiterals; ++i )
    {
        cP->literalsP[i].defined = false;
        cP->literalsP[i].forward = false;
        cP->literalsP[i].wordP = NULL;
    }
    cP->globalsP = cP->nextGlobalsP;
    cP->nextGlobalsP = poolGet(cP->toolP,
        ((size_t)cP->pP->nScopes * sizeof(*cP->nextGlobalsP)));
}

// Gives a label to each literal PASS would make more than once.
// It shares one only when the value is known, and minus zero never is.
static void
labelLiterals(Convert *cP)
{
LiteralUse *literalP;
int bucket;
int i;

    for( i = 0; i < cP->nLiterals; ++i )
    {
        literalP = &cP->literalsP[i];
        if( (literalP->uses > 1) && (literalP->early || (literalP->value == MINUSZERO)) )
        {
            bucket = bucketWith(cP, false);
            literalP->labelP = madeName(cP, "Q", bucket);
            ++cP->buckets[bucket];
        }
    }
}

// Returns true when am1 gave a bank a word or a label.
static bool
isBankUsed(const Program *pP, int bank)
{
int first;
int i;

    first = (bank << BANKSHIFT);
    for( i = first; i < (first + BANKWORDS); ++i )
    {
        if( pP->haveP[i] )
        {
            return(true);
        }
    }
    for( i = 0; i < pP->nStmts; ++i )
    {
        if( (pP->stmtsP[i].kind == STMT_LABEL) && (pP->stmtsP[i].bank == bank) )
        {
            return(true);
        }
    }
    return(false);
}

// Returns the first statement of the bank.
// A bank with no word and no label ends the program.
static const Stmt *
firstStatement(const Convert *cP)
{
const Program *pP;
int i;

    pP = cP->pP;
    if( isBankUsed(pP, cP->bank) )
    {
        for( i = 0; i < pP->nStmts; ++i )
        {
            if( pP->stmtsP[i].bank == cP->bank )
            {
                return(&pP->stmtsP[i]);
            }
        }
    }
    toolFail(cP->toolP, "bank %o has no words and no labels", (unsigned)cP->bank);
}

// Adds the first line.
// A comment gives the text's bank when the program has another.
static void
putFirst(Convert *cP, const Stmt *stmtP)
{
int i;

    putLine(cP, stmtP, "BEGIN");
    for( i = 0; i < BANKS; ++i )
    {
        if( (i != cP->bank) && isBankUsed(cP->pP, i) )
        {
            putNote(cP, poolPrint(cP->toolP, "BANK %o", (unsigned)cP->bank));
            return;
        }
    }
}

// Returns the name another bank's text has for a label of that bank, or NULL when the bank has no
// such label.
// The other text is taken to be converted with this one's options.
static const char *
nameThere(Convert *cP, const Name *nameP)
{
Convert other;
const NameUse *useP;

    if( !cP->theirsP[nameP->owner] )
    {
        other = *cP;
        other.bank = nameP->owner;
        other.nImports = 0;
        memset(other.buckets, 0, sizeof(other.buckets));
        nameAll(&other);
        cP->theirsP[nameP->owner] = other.usesP;
    }
    useP = &cP->theirsP[nameP->owner][nameP->number];
    return(useP->isHere ? useP->textP:NULL);
}

// Adds the assignment of a name this text does not define.
// That of another bank's label has a place for any address, and says where the address is found.
static void
putImport(Convert *cP, const Stmt *stmtP, const Name *nameP)
{
const char *textP;
const char *thereP;

    textP = cP->usesP[nameP->number].textP;
    thereP = NULL;
    if( nameP->global && (nameP->owner != cP->bank) )
    {
        thereP = nameThere(cP, nameP);
    }
    if( !thereP )
    {
        putNumber(cP, stmtP, poolPrint(cP->toolP, "%s=", textP), nameP->at);
        return;
    }
    putLine(cP, stmtP, poolPrint(cP->toolP, "%s=%06o", textP,
        (unsigned)(nameP->at | ((Value)nameP->owner << BANKSHIFT))));
    putNote(cP, poolPrint(cP->toolP, "%o %s", (unsigned)nameP->owner, thereP));
}

// Makes the text's lines.
// Notes:
// - The first phase finds which literals need a label, and its lines are not kept.
// - With blocks, the phase after that finds each block's GLOBAL list, which its first lines hold.
static void
makeText(Convert *cP)
{
const Program *pP;
const Stmt *firstP;
int phases;
int i;

    pP = cP->pP;
    firstP = firstStatement(cP);
    phases = (cP->blocks ? 3:2);
    cP->nextGlobalsP = poolGet(cP->toolP, ((size_t)pP->nScopes * sizeof(*cP->nextGlobalsP)));
    for( cP->phase = 1; cP->phase <= phases; ++cP->phase )
    {
        startPhase(cP);
        putFirst(cP, firstP);
        for( i = 0; i < cP->nImports; ++i )
        {
            putImport(cP, firstP, pP->namesP[cP->importsP[i]]);
        }
        putSettop(cP, firstP, NONE);
        for( i = 0; i < pP->nStmts; ++i )
        {
            if( pP->stmtsP[i].bank == cP->bank )
            {
                putStatement(cP, &pP->stmtsP[i]);
            }
        }
        if( cP->labels.count )
        {
            putLine(cP, firstP, "ORG .");
        }
        putLine(cP, firstP, "END");
        if( cP->phase == 1 )
        {
            labelLiterals(cP);
        }
    }
}

// Returns true when the model's word at an address is am1's, or differs only by a literal's address
// with the same literal there.
// PASS leaves out no word but one of zero past its block.
static bool
isWordRight(const Convert *cP, const Model *mP, const Stmt *stmtP, int at)
{
Value am1Word;
Value word;
Value place;

    am1Word = cP->pP->wordsP[(cP->bank << BANKSHIFT) + at];
    at -= (int)cP->lower;
    if( (at < 0) || (at >= BLOCKWORDS) || !mP->have[at] )
    {
        return(am1Word == 0);
    }
    word = mP->words[at];
    if( word == am1Word )
    {
        return(true);
    }
    if( stmtP->nLits != 1 )
    {
        return(false);
    }
    place = ((((word - stmtP->value) + stmtP->litAt) & BANKMASK) - cP->lower);
    return((place >= 0) && (place < BLOCKWORDS) && mP->have[place]
        && (mP->words[place] == stmtP->litValue));
}

// Assembles the text by the model of PASS and compares its words with am1's.
// An error or a word that differs ends the program.
static void
checkText(Convert *cP)
{
const ModelError *errorP;
const Stmt *stmtP;
Model *mP;
int bad;
int i;
int j;

    mP = modelNew(cP->toolP, &cP->passValues);
    modelRun(mP, &cP->lines);
    for( i = 0; (i < mP->nErrors) && (i < SHOWNWORDS); ++i )
    {
        errorP = &mP->errorsP[i];
        fprintf(stderr, "PASS would give %s %s, %s: %s\n", errorP->codeP, errorP->nameP,
            (errorP->line ? cP->origins.itemsP[errorP->line - 1]:"at the end"),
            (errorP->line ? cP->lines.itemsP[errorP->line - 1]:""));
    }
    bad = mP->nErrors;
    for( i = 0; i < cP->pP->nStmts; ++i )
    {
        stmtP = &cP->pP->stmtsP[i];
        if( (stmtP->bank != cP->bank) || (stmtP->kind == STMT_POOL)
            || ((stmtP->kind == STMT_TABLE) && !stmtP->fillP) )
        {
            continue;
        }
        for( j = stmtP->at; j < (stmtP->at + stmtP->length); ++j )
        {
            if( isWordRight(cP, mP, stmtP, j) )
            {
                continue;
            }
            if( ++bad <= SHOWNWORDS )
            {
                fprintf(stderr, "%s: %s: the text does not make am1's %06o at %o\n",
                    stmtOrigin(cP->pP, stmtP), stmtP->textP,
                    (unsigned)cP->pP->wordsP[(cP->bank << BANKSHIFT) + j], (unsigned)j);
            }
        }
    }
    if( bad )
    {
        toolFail(cP->toolP, "%d errors, and no text was written", bad);
    }
}

// Writes lines to a file, each with its comment, or after its number when there are no comments.
static void
writeLines(Convert *cP, const char *pathP, const Strings *linesP, const Strings *notesP)
{
FILE *fP;
bool failed;
int i;

    if( !(fP = fopen(pathP, "wb")) )
    {
        toolFail(cP->toolP, "%s: %s", pathP, strerror(errno));
    }
    for( i = 0; i < linesP->count; ++i )
    {
        if( notesP )
        {
            fprintf(fP, "%s%s\n", linesP->itemsP[i], notesP->itemsP[i]);
        }
        else
        {
            fprintf(fP, "%d %s\n", (i + 1), linesP->itemsP[i]);
        }
    }
    failed = (ferror(fP) != 0);
    if( (fclose(fP) != 0) || failed )
    {
        toolFail(cP->toolP, "%s: not written", pathP);
    }
}

// Prints the text's size, and what of PASS's limits it takes.
// Notes:
// - The pairs are the most there can be.
//   PASS itself makes the same number or a few less.
// - They are counted for a text of one block.
//   With blocks PASS joins the names of an inner block to the outer's, which this does not count.
static void
report(const Convert *cP)
{
size_t characters;
int names;
int pairs;
int i;

    characters = 0;
    for( i = 0; i < cP->lines.count; ++i )
    {
        characters += (strlen(cP->lines.itemsP[i]) + strlen(cP->notes.itemsP[i]) + 1);
    }
    names = 0;
    pairs = cP->references;
    for( i = 0; i < cP->pP->nNames; ++i )
    {
        names += (cP->usesP[i].textP ? 1:0);
        pairs += (cP->usesP[i].forward ? 1:0);
    }
    for( i = 0; i < cP->nLiterals; ++i )
    {
        names += (cP->literalsP[i].labelP ? 1:0);
        pairs += (cP->literalsP[i].forward ? 1:0);
    }
    printf("am1pass: %d lines, %zu characters, %d names", cP->lines.count, characters, names);
    if( cP->blocks )
    {
        printf(" in blocks\n");
    }
    else
    {
        i = cP->buckets[bucketWith(cP, true)];
        printf(", %d of %d in the fullest bucket, at most %d of %d pairs\n", i, cP->bucketMax, pairs,
            cP->pairMax);
        if( i > cP->bucketMax )
        {
            printf("am1pass: PASS will stop with STO, a bucket is too full\n");
        }
        if( pairs > cP->pairMax )
        {
            printf("am1pass: PASS may stop with SFO, for too many pairs\n");
        }
    }
    if( cP->numbers )
    {
        printf("am1pass: %d words are written as numbers, the first %s\n", cP->numbers,
            cP->numberAtP);
    }
}

// Reads an option's octal number.
// Returns false when it is missing, is not one or is too large.
static bool
octalOption(const char *textP, Value limit, Value *valueP)
{
    return(textP && octalValue(textP, valueP) && (*valueP < limit));
}

int
main(int argc, char **argv)
{
Tool tool = { "am1pass", NULL };
Convert convert;
Names mnemonics = { NULL, 0, 0 };
Value bank;
int i;

    memset(&convert, 0, sizeof(convert));
    bank = 0;
    for( i = 4; i < argc; ++i )
    {
        if( strcmp(argv[i], "--blocks") == 0 )
        {
            convert.blocks = true;
        }
        else if( (strcmp(argv[i], "-b") == 0) && octalOption(argv[i + 1], BANKS, &bank) )
        {
            ++i;
        }
        else if( (strcmp(argv[i], "-l") == 0)
            && octalOption(argv[i + 1], BANKWORDS, &convert.lower) )
        {
            ++i;
        }
        else
        {
            break;
        }
    }
    if( (argc < 4) || (i < argc) )
    {
        usage();
        return(1);
    }

    convert.toolP = &tool;
    convert.bank = (int)bank;
    readPass(&convert, argv[1], &mnemonics);
    convert.pP = programRead(&tool, argv[2], &mnemonics);
    nameAll(&convert);
    makeText(&convert);
    checkText(&convert);
    writeLines(&convert, argv[3], &convert.lines, &convert.notes);
    writeLines(&convert, poolPrint(&tool, "%s.map", argv[3]), &convert.origins, NULL);
    report(&convert);
    toolDone(&tool);
    return(0);
}
