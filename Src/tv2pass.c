/*
 * tv2pass makes TVEDIT's source in memo 39's PASS forms from zeustv.am1, for Zeus's PASS to
 * assemble. The am1 source stays TVEDIT's source, and the text is made again at every build.
 *
 * Usage: tv2pass srcdir out.txt [--model] [--check am1dump]
 * where:
 * srcdir  - the directory of Zeus's am1 sources, zeustv.am1 among them. am1's permanent symbols
 *           are read from Tools/AM1/permsyms.def in a directory above it, or else in the
 *           installed pidp1-mods.
 * out.txt - the text to write. out.map is written beside it, each text line's am1 line.
 * --model - runs the model of PASS over the text, and prints its counts and its errors
 * --check - runs the model and compares its words with am1's -T dump of the same source
 *
 * The conversion:
 * - TV78's blocks are comment lines in the am1 source, a line "// BEGIN" or "// END" alone. A
 *   BEGIN right after a label line makes the label the block's name, in the enclosing block, as
 *   TV78's "C2: BEGIN". The whole program is one more block, its BEGIN and END the text's first
 *   and last lines.
 * - Each label is its innermost block's. A label used outside that block is written ^name, seen
 *   outside it. Each block opens with GLOBAL for the names it uses that an enclosing block has
 *   defined before the block begins. Their uses then take the value at once, and do not wait as
 *   references for the block's end.
 * - am1's forms become PASS's. "label," is "label:" and "n/" is "ORG n". "table n" is "ORG .+n",
 *   and "table n, f" is n words of f. 0dnnn is $D nnn, and an underscore in a name is a dot.
 * - The defines of zeustv.am1 are assignments, and the defines of zeus.ah are their values. Memo
 *   39's calls take memo 39's names, as PASS's tables in zeuspass.am1 give them.
 * - Instructions of one opcode written together, as sci iif, become their value with a comment,
 *   since PASS would add them.
 * - Comments, constants, assert and start are dropped. Memo 39 starts a program at its block's
 *   first word.
 * - The literals go from SVR down. SETTOP SVR-1 follows the assignments.
 * The text is ASCII, upper case, one statement a line, with no line over 120 characters. A name
 * PASS would refuse stops the conversion. It is one of memo 39's permanent names or keywords, or
 * one of two names alike in their first six characters, which are those PASS keeps.
 *
 * The exit status is 0 when the text was made and every check asked for passed, and 1 otherwise.
 *
 * Revision history:
 *
 * 24-Dec-2026 Claude initial version
 * 24-Dec-2026 Claude am1's permanent symbols found in the installed pidp1-mods too
 *
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "passmodel.h"

#define INDIRECT 010000                 // am1's i
#define OPSHIFT 12                      // a word's bits below its opcode
#define PROGRAM 0                       // the program's block
#define NOBLOCK (-1)
#define UPMAX 4                         // directories above srcdir searched for Tools
#define INSTALLED "/opt/pidp1-mods"     // where pidp1-mods is installed
#define PERMSYMS "Tools/AM1/permsyms.def"
#define SHOWNERRORS 20
#define SHOWNWORDS 10

typedef enum
{
    LINE_CODE,
    LINE_ORG,
    LINE_SKIP,                          // table n
    LINE_FILL,                          // table n, f
    LINE_ASSIGN,
    LINE_LABEL,
    LINE_BEGIN,
    LINE_END
} LineKind;

// A statement or a block mark of the am1 source.
typedef struct
{
    int am1Line;
    LineKind kind;
    const char *textP;                  // the statement, an address, a count or a name
    const char *valueP;                 // a fill's word or an assignment's value
} SourceLine;

typedef enum
{
    STMT_CODE,
    STMT_BEGIN,
    STMT_END
} StmtKind;

// A statement of the text.
typedef struct
{
    int am1Line;
    StmtKind kind;
    Strings tokens;
    Strings labels;                     // in PASS's form
    int block;                          // the block it is in
    int newBlock;                       // the block a BEGIN opens
    const char *noteP;                  // a comment after it, or ""
} Stmt;

typedef struct
{
    int parent;
    int beginStmt;                      // the statement that opens it
    Strings globals;                    // its GLOBAL list
} Block;

// A name the program defines.
typedef struct
{
    const char *nameP;
    int block;
    int am1Line;
    int definedAt;                      // the statement that defines it
    bool up;                            // used outside its block
} Home;

// The conversion's state, from the source's lines to the text's.
typedef struct
{
    Tool *toolP;
    const char *srcDirP;
    Defines header;                     // zeus.ah's defines
    Defines mine;                       // zeustv.am1's
    Defines calls;                      // memo 39's name for each call of zeus.ah
    Strings permanents;                 // PASS's permanent names
    Names values;                       // the permanent names' values, and am1's mnemonics'
    SourceLine *sourceP;
    int nSource;
    int maxSource;
    Stmt *stmtsP;
    int nStmts;
    int maxStmts;
    Block *blocksP;
    int nBlocks;
    int maxBlocks;
    Home *homesP;
    int nHomes;
    int maxHomes;
    Strings lines;                      // the text
    int *am1LinesP;                     // each text line's am1 line
    int nAm1Lines;
    int maxAm1Lines;
} Convert;

static void usage(void);
static void readPermanents(Convert *cP);
static void readValues(Convert *cP);
static void readSource(Convert *cP);
static void convertText(Convert *cP, const char *textP, Strings *outP);
static const char *combineOps(Convert *cP, Strings *tokensP);
static void buildStatements(Convert *cP);
static void findNames(Convert *cP);
static void checkNames(Convert *cP);
static void findUses(Convert *cP);
static void makeText(Convert *cP);
static void writeText(Convert *cP, const char *pathP);
static int modelText(Convert *cP, const char *dumpPathP);
static int checkWords(Convert *cP, const Model *mP, const char *dumpPathP);

int
main(int argc, char **argv)
{
Tool tool = { "tv2pass", NULL };
Convert convert;
const char *dumpPathP;
bool model;
int status;
int i;

    model = false;
    dumpPathP = NULL;
    for( i = 3; i < argc; ++i )
    {
        if( strcmp(argv[i], "--model") == 0 )
        {
            model = true;
        }
        else if( (strcmp(argv[i], "--check") == 0) && ((i + 1) < argc) )
        {
            dumpPathP = argv[++i];
        }
        else
        {
            break;
        }
    }
    if( (argc < 3) || (i < argc) )
    {
        usage();
        return(1);
    }

    memset(&convert, 0, sizeof(convert));
    convert.toolP = &tool;
    convert.srcDirP = argv[1];
    readDefines(&tool, argv[1], "zeus.ah", &convert.header);
    readPermanents(&convert);
    readValues(&convert);
    readSource(&convert);
    buildStatements(&convert);
    findNames(&convert);
    checkNames(&convert);
    findUses(&convert);
    makeText(&convert);
    writeText(&convert, argv[2]);
    status = ((model || dumpPathP) ? modelText(&convert, dumpPathP):0);
    toolDone(&tool);
    return(status);
}

// Prints the usage summary to stderr.
static void
usage(void)
{
    fprintf(stderr,
        "usage: tv2pass srcdir out.txt [--model] [--check am1dump]\n"
        "Makes TVEDIT's PASS text from zeustv.am1 in srcdir, the directory of Zeus's am1\n"
        "sources. out.map is written beside out.txt, each text line's am1 line.\n"
        "--model runs the model of PASS over the text and prints its counts.\n"
        "--check compares its words with am1's -T dump of zeustv.am1.\n");
}

// Reads PASS's permanent names, and which of them is each call's.
static void
readPermanents(Convert *cP)
{
PassEntry entry;
char *cursorP;
const char *lineP;

    cursorP = readFile(cP->toolP, poolPrint(cP->toolP, "%s/zeuspass.am1", cP->srcDirP), NULL);
    while( (lineP = nextLine(&cursorP)) )
    {
        if( !scanPassCall(cP->toolP, lineP, &entry) && !scanPassEntry(cP->toolP, lineP, &entry) )
        {
            continue;
        }
        if( entry.valueP[0] == 'Z' )
        {
            defineSet(cP->toolP, &cP->calls, entry.valueP, entry.nameP);
        }
        if( !stringsHave(&cP->permanents, entry.nameP) )
        {
            stringsAdd(cP->toolP, &cP->permanents, entry.nameP);
        }
    }
    cursorP = readFile(cP->toolP, poolPrint(cP->toolP, "%s/zeusrvts.am1", cP->srcDirP), NULL);
    while( (lineP = nextLine(&cursorP)) )
    {
        if( scanPassEntry(cP->toolP, lineP, &entry) && (entry.words == 2)
            && (entry.valueP[0] == '0') && !stringsHave(&cP->permanents, entry.nameP) )
        {
            stringsAdd(cP->toolP, &cP->permanents, entry.nameP);
        }
    }
    if( cP->permanents.count < PASSNAMESMIN )
    {
        toolFail(cP->toolP, "only %d permanent names found in PASS's tables",
            cP->permanents.count);
    }
}

// Returns the path of am1's permanent symbols, in the nearest directory above the sources that
// has them, or else in the installed pidp1-mods.
static const char *
permSymsPath(Convert *cP)
{
const char *dirP;
const char *pathP;
int i;

    dirP = cP->srcDirP;
    for( i = 0; i <= UPMAX; ++i )
    {
        pathP = poolPrint(cP->toolP, "%s/%s", dirP, PERMSYMS);
        if( access(pathP, R_OK) == 0 )
        {
            return(pathP);
        }
        dirP = poolPrint(cP->toolP, "%s/..", dirP);
    }
    pathP = (INSTALLED "/" PERMSYMS);
    if( access(pathP, R_OK) == 0 )
    {
        return(pathP);
    }
    toolFail(cP->toolP, "no %s in a directory above %s or in %s", PERMSYMS, cP->srcDirP, INSTALLED);
}

// Reads the values of the names the text can use, memo 39's calls and then am1's mnemonics.
static void
readValues(Convert *cP)
{
Strings fields;
Value value;
char *cursorP;
const char *lineP;
const char *atP;
const char *textP;
size_t length;
int i;

    for( i = 0; i < cP->calls.count; ++i )
    {
        if( !(textP = defineGet(&cP->header, cP->calls.itemsP[i].nameP)) )
        {
            toolFail(cP->toolP, "%s is not in zeus.ah", cP->calls.itemsP[i].nameP);
        }
        namesSet(cP->toolP, &cP->values, cP->calls.itemsP[i].textP,
            evalAm1(cP->toolP, textP, &cP->header), true);
    }
    cursorP = readFile(cP->toolP, permSymsPath(cP), NULL);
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
            stringsAdd(cP->toolP, &fields, upperString(cP->toolP, atP, length));
        }
        if( (fields.count < 3) || !octalValue(fields.itemsP[2], &value) )
        {
            continue;
        }
        atP = (fields.itemsP[0] + strspn(fields.itemsP[0], "\""));
        length = strcspn(atP, "\"");
        namesSet(cP->toolP, &cP->values, poolString(cP->toolP, atP, length), value, false);
    }
    namesSet(cP->toolP, &cP->values, "I", INDIRECT, true);
}

// Adds a line of the source.
static void
addSource(Convert *cP, int am1Line, LineKind kind, const char *textP, const char *valueP)
{
SourceLine *lineP;

    cP->sourceP = poolGrow(cP->toolP, cP->sourceP, cP->nSource, &cP->maxSource,
        sizeof(*cP->sourceP));
    lineP = &cP->sourceP[cP->nSource++];
    lineP->am1Line = am1Line;
    lineP->kind = kind;
    lineP->textP = textP;
    lineP->valueP = valueP;
}

// Returns true when the line's first word is that one.
static bool
firstWordIs(const char *lineP, const char *wordP)
{
size_t length;

    length = strlen(wordP);
    lineP = skipBlanks(lineP);
    return((strncmp(lineP, wordP, length) == 0) && (!lineP[length] || isBlank(lineP[length])));
}

// Reads a #define of the source into an assignment.
static void
sourceDefine(Convert *cP, int am1Line, const char *lineP)
{
const char *nameP;
const char *atP;
const char *valueP;

    nameP = skipBlanks(lineP + strlen("#define"));
    atP = skipWord(nameP);
    if( (atP == nameP) || !isBlank(*atP) )
    {
        toolFail(cP->toolP, "line %d: %s is not converted", am1Line, lineP);
    }
    nameP = poolString(cP->toolP, nameP, (size_t)(atP - nameP));
    valueP = skipBlanks(atP);
    defineSet(cP->toolP, &cP->mine, nameP, valueP);
    addSource(cP, am1Line, LINE_ASSIGN, nameP, valueP);
}

// Reads a table, whose count is alone or has the word that fills it after a comma.
static void
sourceTable(Convert *cP, int am1Line, const char *lineP)
{
const char *countP;
const char *fillP;
size_t length;

    countP = skipBlanks(skipBlanks(lineP) + strlen("table"));
    if( !*countP )
    {
        toolFail(cP->toolP, "line %d: a table with no count", am1Line);
    }
    length = strcspn(countP, ",");
    if( !countP[length] )
    {
        addSource(cP, am1Line, LINE_SKIP, trimmed(cP->toolP, countP, length), NULL);
        return;
    }
    fillP = (countP + length + 1);
    addSource(cP, am1Line, LINE_FILL, trimmed(cP->toolP, countP, length),
        trimmed(cP->toolP, fillP, strcspn(fillP, ",")));
}

// Reads zeustv.am1 as statements and block marks, in order. Its first line is the title.
static void
readSource(Convert *cP)
{
char *cursorP;
char *lineP;
const char *atP;
size_t length;
int am1Line;

    cursorP = readFile(cP->toolP, poolPrint(cP->toolP, "%s/zeustv.am1", cP->srcDirP), NULL);
    for( am1Line = 1; (lineP = nextLine(&cursorP)); ++am1Line )
    {
        if( am1Line == 1 )
        {
            continue;
        }
        for( length = strlen(lineP); length && isBlank(lineP[length - 1]); --length )
        {
            ;
        }
        lineP[length] = 0;
        if( strcmp(lineP, "// BEGIN") == 0 )
        {
            addSource(cP, am1Line, LINE_BEGIN, NULL, NULL);
            continue;
        }
        if( strcmp(lineP, "// END") == 0 )
        {
            addSource(cP, am1Line, LINE_END, NULL, NULL);
            continue;
        }

        if( (atP = strstr(lineP, "//")) )
        {
            length = (size_t)(atP - lineP);
        }
        while( length && isBlank(lineP[length - 1]) )
        {
            --length;
        }
        lineP[length] = 0;
        if( !*skipBlanks(lineP) || (strncmp(lineP, "#include", 8) == 0) )
        {
            continue;
        }
        if( (strncmp(lineP, "#define", 7) == 0) && isBlank(lineP[7]) )
        {
            sourceDefine(cP, am1Line, lineP);
            continue;
        }
        if( *lineP == '#' )
        {
            toolFail(cP->toolP, "line %d: %s is not converted", am1Line, lineP);
        }
        atP = skipWord(lineP);
        if( (atP > lineP) && ((*lineP < '0') || (*lineP > '9')) && (strcmp(atP, ",") == 0) )
        {
            addSource(cP, am1Line, LINE_LABEL, poolString(cP->toolP, lineP, (length - 1)), NULL);
            continue;
        }
        for( atP = lineP; *atP && !isBlank(*atP); ++atP )
        {
            ;
        }
        if( !*atP && (length > 1) && (lineP[length - 1] == '/') )
        {
            addSource(cP, am1Line, LINE_ORG, poolString(cP->toolP, lineP, (length - 1)), NULL);
            continue;
        }
        if( firstWordIs(lineP, "constants") || firstWordIs(lineP, "assert")
            || firstWordIs(lineP, "start") )
        {
            continue;
        }
        if( firstWordIs(lineP, "table") )
        {
            sourceTable(cP, am1Line, lineP);
            continue;
        }
        for( atP = lineP; *atP; atP += (length + (atP[length] == ';')) )
        {
            length = strcspn(atP, ";");
            if( *trimmed(cP->toolP, atP, length) )
            {
                addSource(cP, am1Line, LINE_CODE, trimmed(cP->toolP, atP, length), NULL);
            }
        }
    }
}

// Returns an am1 name in PASS's form, upper case with a dot for each underscore.
static const char *
passName(Tool *toolP, const char *nameP)
{
char *outP;
char *atP;

    outP = upperString(toolP, nameP, strlen(nameP));
    for( atP = outP; (atP = strchr(atP, '_')); )
    {
        *atP = '.';
    }
    return(outP);
}

// Appends an am1 name in PASS's forms, a call by memo 39's name and a define of zeus.ah as its
// value.
static void
convertName(Convert *cP, const char *nameP, Strings *outP)
{
const char *textP;

    if( (textP = defineGet(&cP->calls, nameP)) )
    {
        stringsAdd(cP->toolP, outP, textP);
        return;
    }
    if( (*nameP == 'Z') && !defineGet(&cP->mine, nameP)
        && (textP = defineGet(&cP->header, nameP)) )
    {
        if( nameP[1] == 'C' )
        {
            toolFail(cP->toolP, "%s is a call PASS's tables do not name", nameP);
        }
        stringsAdd(cP->toolP, outP,
            poolPrint(cP->toolP, "%o", (unsigned)evalAm1(cP->toolP, textP, &cP->header)));
        return;
    }
    stringsAdd(cP->toolP, outP, passName(cP->toolP, nameP));
}

// Appends the tokens of an am1 expression or statement in PASS's forms.
static void
convertText(Convert *cP, const char *textP, Strings *outP)
{
Strings tokens = { NULL, 0, 0 };
const char *tokenP;
int i;

    lexPass(cP->toolP, textP, strlen(textP), &tokens);
    for( i = 0; i < tokens.count; ++i )
    {
        tokenP = tokens.itemsP[i];
        if( (*tokenP < '0') || (*tokenP > '9') )
        {
            if( isWordChar(*tokenP) )
            {
                convertName(cP, tokenP, outP);
            }
            else
            {
                stringsAdd(cP->toolP, outP, tokenP);
            }
            continue;
        }
        if( (tokenP[1] == 'd') || (tokenP[1] == 'D') )
        {
            stringsAdd(cP->toolP, outP, "$D");
            stringsAdd(cP->toolP, outP, (tokenP + 2));
            continue;
        }
        if( strpbrk(tokenP, "89") )
        {
            toolFail(cP->toolP, "%s is not octal", tokenP);
        }
        while( (tokenP[0] == '0') && tokenP[1] )
        {
            ++tokenP;
        }
        stringsAdd(cP->toolP, outP, tokenP);
    }
}

// Makes instructions of one opcode written together their inclusive or, as am1 takes sci iif or
// cli swp. Memo 39's implied plus would add them, carrying (M39 p155). Returns a comment that
// names them, or "" when there are none.
static const char *
combineOps(Convert *cP, Strings *tokensP)
{
Strings out = { NULL, 0, 0 };
Text note;
const char *noteP;
Value value;
Value first;
Value all;
int i;
int j;
int k;

    noteP = "";
    for( i = 0; i < tokensP->count; i = j )
    {
        first = 0;
        all = 0;
        for( j = i; j < tokensP->count; ++j )
        {
            if( !namesGet(&cP->values, tokensP->itemsP[j], &value)
                || (strcmp(tokensP->itemsP[j], "I") == 0) )
            {
                break;
            }
            if( j == i )
            {
                first = value;
            }
            if( (value >> OPSHIFT) != (first >> OPSHIFT) )
            {
                break;
            }
            all |= value;
        }
        if( (j - i) < 2 )
        {
            stringsAdd(cP->toolP, &out, tokensP->itemsP[i]);
            j = (i + 1);
            continue;
        }
        stringsAdd(cP->toolP, &out, poolPrint(cP->toolP, "%llo", (unsigned long long)all));
        memset(&note, 0, sizeof(note));
        textAdd(cP->toolP, &note, " <", 2);
        for( k = i; k < j; ++k )
        {
            textAdd(cP->toolP, &note, " ", (size_t)(k > i));
            textAdd(cP->toolP, &note, tokensP->itemsP[k], strlen(tokensP->itemsP[k]));
        }
        noteP = note.textP;
    }
    *tokensP = out;
    return(noteP);
}

// Adds a statement to the text and returns it. It takes the labels waiting, and the list of them
// is then empty.
static Stmt *
addStmt(Convert *cP, int am1Line, StmtKind kind, int block, Strings *pendingP)
{
Stmt *stmtP;
int i;

    cP->stmtsP = poolGrow(cP->toolP, cP->stmtsP, cP->nStmts, &cP->maxStmts,
        sizeof(*cP->stmtsP));
    stmtP = &cP->stmtsP[cP->nStmts++];
    memset(stmtP, 0, sizeof(*stmtP));
    stmtP->am1Line = am1Line;
    stmtP->kind = kind;
    stmtP->block = block;
    stmtP->newBlock = NOBLOCK;
    stmtP->noteP = "";
    for( i = 0; i < pendingP->count; ++i )
    {
        stringsAdd(cP->toolP, &stmtP->labels, passName(cP->toolP, pendingP->itemsP[i]));
    }
    pendingP->count = 0;
    return(stmtP);
}

// Adds a block inside another, opened by the statement beginStmt, and returns its number.
static int
addBlock(Convert *cP, int parent, int beginStmt)
{
Block *blockP;

    cP->blocksP = poolGrow(cP->toolP, cP->blocksP, cP->nBlocks, &cP->maxBlocks,
        sizeof(*cP->blocksP));
    blockP = &cP->blocksP[cP->nBlocks];
    memset(blockP, 0, sizeof(*blockP));
    blockP->parent = parent;
    blockP->beginStmt = beginStmt;
    return(cP->nBlocks++);
}

// Returns names as a message lists them, ['A', 'B'].
static const char *
listed(Tool *toolP, const Strings *listP)
{
Text out = { NULL, 0, 0 };
const char *itemP;
int i;

    textAdd(toolP, &out, "[", 1);
    for( i = 0; i < listP->count; ++i )
    {
        itemP = poolPrint(toolP, "%s'%s'", (i ? ", ":""), listP->itemsP[i]);
        textAdd(toolP, &out, itemP, strlen(itemP));
    }
    textAdd(toolP, &out, "]", 1);
    return(out.textP);
}

// Makes the source's lines the text's statements, each in its block with its labels.
static void
buildStatements(Convert *cP)
{
Strings pending = { NULL, 0, 0 };
Strings fill;
const SourceLine *lineP;
Stmt *stmtP;
Value count;
int block;
int depth;
int i;

    depth = 1;
    block = addBlock(cP, NOBLOCK, 0);
    for( i = 0; i < cP->nSource; ++i )
    {
        lineP = &cP->sourceP[i];
        switch( lineP->kind )
        {
            case LINE_LABEL:
                stringsAdd(cP->toolP, &pending, lineP->textP);
                break;

            case LINE_BEGIN:
                stmtP = addStmt(cP, lineP->am1Line, STMT_BEGIN, block, &pending);
                block = addBlock(cP, block, (cP->nStmts - 1));
                stmtP->newBlock = block;
                ++depth;
                break;

            case LINE_END:
                if( depth == 1 )
                {
                    toolFail(cP->toolP, "line %d: END with no BEGIN", lineP->am1Line);
                }
                if( pending.count )
                {
                    toolFail(cP->toolP, "line %d: labels %s before END", lineP->am1Line,
                        listed(cP->toolP, &pending));
                }
                addStmt(cP, lineP->am1Line, STMT_END, block, &pending);
                block = cP->blocksP[block].parent;
                --depth;
                break;

            case LINE_ASSIGN:
                stmtP = addStmt(cP, lineP->am1Line, STMT_CODE, block, &pending);
                stringsAdd(cP->toolP, &stmtP->tokens, passName(cP->toolP, lineP->textP));
                stringsAdd(cP->toolP, &stmtP->tokens, "=");
                convertText(cP, lineP->valueP, &stmtP->tokens);
                break;

            case LINE_ORG:
            case LINE_SKIP:
                stmtP = addStmt(cP, lineP->am1Line, STMT_CODE, block, &pending);
                stringsAdd(cP->toolP, &stmtP->tokens, "ORG");
                if( lineP->kind == LINE_SKIP )
                {
                    stringsAdd(cP->toolP, &stmtP->tokens, ".");
                    stringsAdd(cP->toolP, &stmtP->tokens, "+");
                }
                convertText(cP, lineP->textP, &stmtP->tokens);
                break;

            case LINE_FILL:
                memset(&fill, 0, sizeof(fill));
                count = evalAm1(cP->toolP, lineP->textP, &cP->header);
                convertText(cP, lineP->valueP, &fill);
                for( ; count > 0; --count )
                {
                    stmtP = addStmt(cP, lineP->am1Line, STMT_CODE, block, &pending);
                    stmtP->tokens = fill;
                }
                pending.count = 0;
                break;

            case LINE_CODE:
                stmtP = addStmt(cP, lineP->am1Line, STMT_CODE, block, &pending);
                convertText(cP, lineP->textP, &stmtP->tokens);
                stmtP->noteP = combineOps(cP, &stmtP->tokens);
                break;
        }
    }
    if( depth != 1 )
    {
        toolFail(cP->toolP, "%d blocks not ended", (depth - 1));
    }
    if( pending.count )
    {
        toolFail(cP->toolP, "labels %s at the end", listed(cP->toolP, &pending));
    }
}

// Returns true when a block is another or is inside it.
static bool
isInside(const Convert *cP, int block, int outer)
{
    while( (block != NOBLOCK) && (block != outer) )
    {
        block = cP->blocksP[block].parent;
    }
    return(block == outer);
}

// Returns true when a statement is an assignment.
static bool
isAssignment(const Stmt *stmtP)
{
    return((stmtP->tokens.count > 1) && (strcmp(stmtP->tokens.itemsP[1], "=") == 0));
}

// Returns the program's name of that spelling, or NULL.
static Home *
findHome(const Convert *cP, const char *nameP)
{
int i;

    for( i = 0; i < cP->nHomes; ++i )
    {
        if( strcmp(cP->homesP[i].nameP, nameP) == 0 )
        {
            return(&cP->homesP[i]);
        }
    }
    return(NULL);
}

// Adds a name the program defines. A second definition ends the program.
static void
addHome(Convert *cP, const char *nameP, int stmt)
{
const Stmt *stmtP;
Home *homeP;

    stmtP = &cP->stmtsP[stmt];
    if( findHome(cP, nameP) )
    {
        toolFail(cP->toolP, "line %d: %s defined twice", stmtP->am1Line, nameP);
    }
    cP->homesP = poolGrow(cP->toolP, cP->homesP, cP->nHomes, &cP->maxHomes,
        sizeof(*cP->homesP));
    homeP = &cP->homesP[cP->nHomes++];
    homeP->nameP = nameP;
    homeP->block = stmtP->block;
    homeP->am1Line = stmtP->am1Line;
    homeP->definedAt = stmt;
    homeP->up = false;
}

// Finds each name the program defines, and the block it is in.
static void
findNames(Convert *cP)
{
const Stmt *stmtP;
int i;
int j;

    for( i = 0; i < cP->nStmts; ++i )
    {
        stmtP = &cP->stmtsP[i];
        for( j = 0; j < stmtP->labels.count; ++j )
        {
            addHome(cP, stmtP->labels.itemsP[j], i);
        }
        if( (stmtP->kind == STMT_CODE) && isAssignment(stmtP) )
        {
            addHome(cP, stmtP->tokens.itemsP[0], i);
        }
    }
}

// Stops on a name PASS would refuse.
static void
checkNames(Convert *cP)
{
const Home *homeP;
const Home *otherP;
char *shortP;
int i;
int j;

    for( i = 0; i < cP->nHomes; ++i )
    {
        homeP = &cP->homesP[i];
        shortP = poolString(cP->toolP, homeP->nameP, strnlen(homeP->nameP, PASSNAMEMAX));
        if( !strpbrk(shortP, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") )
        {
            toolFail(cP->toolP, "line %d: %s has no letter in its first six", homeP->am1Line,
                homeP->nameP);
        }
        if( stringsHave(&cP->permanents, shortP) || isPassKeyword(shortP) )
        {
            toolFail(cP->toolP, "line %d: %s is a permanent name or keyword to PASS",
                homeP->am1Line, homeP->nameP);
        }
        for( j = 0; j < i; ++j )
        {
            otherP = &cP->homesP[j];
            if( strncmp(otherP->nameP, homeP->nameP, PASSNAMEMAX) == 0 )
            {
                toolFail(cP->toolP, "lines %d and %d: %s and %s are one name to PASS",
                    otherP->am1Line, homeP->am1Line, otherP->nameP, homeP->nameP);
            }
        }
    }
}

// Returns true when a token is a name of the program's, not one of PASS's.
static bool
isProgramName(const Convert *cP, const char *tokenP)
{
const char *atP;

    if( ((*tokenP < 'A') || (*tokenP > 'Z')) && (*tokenP != '.') )
    {
        return(false);
    }
    for( atP = tokenP; *atP; ++atP )
    {
        if( ((*atP < 'A') || (*atP > 'Z')) && ((*atP < '0') || (*atP > '9')) && (*atP != '.') )
        {
            return(false);
        }
    }
    return((strcmp(tokenP, ".") != 0) && !stringsHave(&cP->permanents, tokenP)
        && !isPassKeyword(tokenP));
}

// Finds the names used outside their blocks, and each block's GLOBAL list, the names its
// statements use that an enclosing block defined before the block began.
static void
findUses(Convert *cP)
{
const Stmt *stmtP;
const char *nameP;
Block *blockP;
Home *homeP;
int i;
int j;

    for( i = 0; i < cP->nStmts; ++i )
    {
        stmtP = &cP->stmtsP[i];
        blockP = &cP->blocksP[stmtP->block];
        for( j = (isAssignment(stmtP) ? 2:0); j < stmtP->tokens.count; ++j )
        {
            nameP = stmtP->tokens.itemsP[j];
            if( !isProgramName(cP, nameP) )
            {
                continue;
            }
            if( !(homeP = findHome(cP, nameP)) )
            {
                toolFail(cP->toolP, "line %d: %s is not defined", stmtP->am1Line, nameP);
            }
            if( !isInside(cP, stmtP->block, homeP->block) )
            {
                homeP->up = true;
            }
            if( (stmtP->block != PROGRAM) && !isInside(cP, homeP->block, stmtP->block)
                && (homeP->definedAt < blockP->beginStmt)
                && !stringsHave(&blockP->globals, nameP) )
            {
                stringsAdd(cP->toolP, &blockP->globals, nameP);
            }
        }
    }
}

// Adds a line to the text, with its am1 line.
static void
addLine(Convert *cP, const char *textP, int am1Line)
{
    stringsAdd(cP->toolP, &cP->lines, textP);
    cP->am1LinesP = poolGrow(cP->toolP, cP->am1LinesP, cP->nAm1Lines, &cP->maxAm1Lines,
        sizeof(*cP->am1LinesP));
    cP->am1LinesP[cP->nAm1Lines++] = am1Line;
}

// Returns true for a character that would run into another of its kind.
static bool
isJoined(char c)
{
    return((c == '.') || ((c != '_') && isWordChar(c)));
}

// Returns a statement's line, its labels, its tokens and its comment. A space goes only between
// two words.
static const char *
statementLine(Convert *cP, const Stmt *stmtP)
{
Text line = { NULL, 0, 0 };
const Home *homeP;
const char *tokenP;
size_t start;
int i;

    textAdd(cP->toolP, &line, "", 0);
    for( i = 0; i < stmtP->labels.count; ++i )
    {
        homeP = findHome(cP, stmtP->labels.itemsP[i]);
        textAdd(cP->toolP, &line, "^", (size_t)(homeP->up ? 1:0));
        textAdd(cP->toolP, &line, homeP->nameP, strlen(homeP->nameP));
        textAdd(cP->toolP, &line, ": ", 2);
    }
    start = line.length;
    for( i = 0; i < stmtP->tokens.count; ++i )
    {
        tokenP = stmtP->tokens.itemsP[i];
        if( (line.length > start) && isJoined(line.textP[line.length - 1])
            && (isJoined(*tokenP) || (*tokenP == '$')) )
        {
            textAdd(cP->toolP, &line, " ", 1);
        }
        textAdd(cP->toolP, &line, tokenP, strlen(tokenP));
    }
    textAdd(cP->toolP, &line, stmtP->noteP, strlen(stmtP->noteP));
    return(line.textP);
}

// Adds a block's GLOBAL statements, as many as its list needs.
static void
addGlobals(Convert *cP, const Block *blockP, int am1Line)
{
const char *lineP;
const char *nameP;
int i;

    lineP = NULL;
    for( i = 0; i < blockP->globals.count; ++i )
    {
        nameP = blockP->globals.itemsP[i];
        if( lineP && ((strlen(lineP) + strlen(nameP) + 2) > PASSLINEMAX) )
        {
            addLine(cP, lineP, am1Line);
            lineP = NULL;
        }
        lineP = (lineP ? poolPrint(cP->toolP, "%s, %s", lineP, nameP)
            :poolPrint(cP->toolP, "GLOBAL %s", nameP));
    }
    if( lineP )
    {
        addLine(cP, lineP, am1Line);
    }
}

// Makes the text's lines. The program's first assignments come before SETTOP, which uses one.
static void
makeText(Convert *cP)
{
const Stmt *stmtP;
const char *lineP;
int i;
bool leading;

    addLine(cP, "BEGIN", 1);
    leading = true;
    for( i = 0; i < cP->nStmts; ++i )
    {
        stmtP = &cP->stmtsP[i];
        if( leading && !((stmtP->kind == STMT_CODE) && isAssignment(stmtP)
            && (stmtP->block == PROGRAM) && !stmtP->labels.count) )
        {
            addLine(cP, "SETTOP SVR-1", 1);
            leading = false;
        }
        lineP = statementLine(cP, stmtP);
        switch( stmtP->kind )
        {
            case STMT_BEGIN:
                addLine(cP, poolPrint(cP->toolP, "%sBEGIN", lineP), stmtP->am1Line);
                addGlobals(cP, &cP->blocksP[stmtP->newBlock], stmtP->am1Line);
                break;

            case STMT_END:
                addLine(cP, "END", stmtP->am1Line);
                break;

            case STMT_CODE:
                if( strlen(lineP) > PASSLINEMAX )
                {
                    toolFail(cP->toolP, "line %d makes a line over %d characters",
                        stmtP->am1Line, PASSLINEMAX);
                }
                addLine(cP, lineP, (leading ? 1:stmtP->am1Line));
                break;
        }
    }
    if( leading )
    {
        addLine(cP, "SETTOP SVR-1", 1);
    }
    addLine(cP, "END", cP->am1LinesP[cP->nAm1Lines - 1]);
}

// Opens a file to write, or ends the program.
static FILE *
openOut(Convert *cP, const char *pathP)
{
FILE *fP;

    if( !(fP = fopen(pathP, "wb")) )
    {
        toolFail(cP->toolP, "%s: %s", pathP, strerror(errno));
    }
    return(fP);
}

// Closes a file written, or ends the program when any of it was not.
static void
closeOut(Convert *cP, FILE *fP, const char *pathP)
{
bool failed;

    failed = (ferror(fP) != 0);
    if( (fclose(fP) != 0) || failed )
    {
        toolFail(cP->toolP, "%s: not written", pathP);
    }
}

// Writes the text and its map, and prints the text's counts.
static void
writeText(Convert *cP, const char *pathP)
{
FILE *fP;
const char *baseP;
const char *dotP;
const char *mapPathP;
size_t characters;
size_t length;
int globals;
int ups;
int i;

    characters = 0;
    fP = openOut(cP, pathP);
    for( i = 0; i < cP->lines.count; ++i )
    {
        fprintf(fP, "%s\n", cP->lines.itemsP[i]);
        characters += (strlen(cP->lines.itemsP[i]) + 1);
    }
    closeOut(cP, fP, pathP);

    // The map's name is the text's with .map for its extension, or with .map added.
    baseP = strrchr(pathP, '/');
    baseP = (baseP ? (baseP + 1):pathP);
    dotP = strrchr(baseP, '.');
    length = ((dotP && (dotP > (baseP + strspn(baseP, ".")))) ? (size_t)(dotP - pathP)
        :strlen(pathP));
    mapPathP = poolPrint(cP->toolP, "%.*s.map", (int)length, pathP);
    fP = openOut(cP, mapPathP);
    for( i = 0; i < cP->nAm1Lines; ++i )
    {
        fprintf(fP, "%d %d\n", (i + 1), cP->am1LinesP[i]);
    }
    closeOut(cP, fP, mapPathP);

    ups = 0;
    for( i = 0; i < cP->nHomes; ++i )
    {
        ups += (cP->homesP[i].up ? 1:0);
    }
    globals = 0;
    for( i = 0; i < cP->nBlocks; ++i )
    {
        globals += cP->blocksP[i].globals.count;
    }
    printf("tv2pass: %d lines, %zu characters, %d blocks, %d names, %d seen outside their "
        "block, %d GLOBAL\n", cP->lines.count, characters, cP->nBlocks, cP->nHomes, ups, globals);
}

// Runs the model over the text and prints its counts and errors, and the comparison with am1's
// dump when dumpPathP is not NULL. Returns 0 when nothing was wrong, else 1.
static int
modelText(Convert *cP, const char *dumpPathP)
{
const ModelError *errorP;
Model *mP;
int status;
int code;
int i;

    mP = modelNew(cP->toolP, &cP->values);
    modelRun(mP, &cP->lines);
    printf("model: peak %d words, %d symbols and %d references, at text line %d (am1 %d)\n",
        mP->peakWords, mP->peakSymbols, mP->peakRefs, mP->peakLine,
        (mP->peakLine ? cP->am1LinesP[mP->peakLine - 1]:0));
    printf("model: blocks deep %d; lookups {'perm': %d, 'here': %d, 'new': %d, 'fwd': %d, "
        "'def': %d, 'glob': %d}\n", mP->maxLevel, mP->lookPerm, mP->lookHere, mP->lookNew,
        mP->lookForward, mP->lookDefine, mP->lookGlobal);
    code = 0;
    for( i = 0; i < BLOCKWORDS; ++i )
    {
        if( mP->have[i] && !mP->isLiteral[i] )
        {
            code = i;
        }
    }
    printf("model: code to %o; literals %d sites, %d known, %d pooled; storage from %o\n",
        (unsigned)code, mP->litSites, mP->litKnown, mP->litPooled,
        (unsigned)(mP->storage + 1));
    printf("model: fixups %d, image record changes %d\n", mP->fixups, mP->swaps);
    for( i = 0; (i < mP->nErrors) && (i < SHOWNERRORS); ++i )
    {
        errorP = &mP->errorsP[i];
        printf("model: error %s line %d (am1 %d) %s\n", errorP->codeP, errorP->line,
            (errorP->line ? cP->am1LinesP[errorP->line - 1]:0), errorP->nameP);
    }
    status = (mP->nErrors ? 1:0);
    if( dumpPathP && checkWords(cP, mP, dumpPathP) )
    {
        status = 1;
    }
    return(status);
}

// Reads am1's -T dump, a line for each word, its address and its value, and a last line that is
// not a word. have tells which addresses of the block it gives.
static void
readDump(Convert *cP, const char *pathP, bool *haveP, Value *wordsP)
{
char *cursorP;
char *lineP;
char *nextP;
const char *atP;
const char *endP;
Value address;
Value word;

    cursorP = readFile(cP->toolP, pathP, NULL);
    lineP = nextLine(&cursorP);
    for( ; lineP; lineP = nextP )
    {
        // The last line is known by nothing but blanks after it.
        do
        {
            nextP = nextLine(&cursorP);
        }
        while( nextP && !*skipBlanks(nextP) );
        if( !nextP )
        {
            return;
        }
        atP = skipBlanks(lineP);
        endP = (atP + strspn(atP, "01234567"));
        if( !octalValue(poolString(cP->toolP, atP, (size_t)(endP - atP)), &address)
            || !isBlank(*endP) )
        {
            continue;
        }
        atP = skipBlanks(endP);
        endP = (atP + strspn(atP, "01234567"));
        if( !octalValue(poolString(cP->toolP, atP, (size_t)(endP - atP)), &word)
            || (*endP && !isBlank(*endP)) )
        {
            continue;
        }
        if( address < BLOCKWORDS )
        {
            haveP[address] = true;
            wordsP[address] = word;
        }
    }
}

// Compares the model's words with am1's dump, and prints those that differ and those the text
// lacks. Returns 0 when there are none, else 1.
// Notes:
// - The two assemblers put their literals in different places, so a word that holds a literal's
//   address differs. It matches when the rest of it is the same and the literals are equal.
// - am1's literals follow its code and PASS's end at SETTOP, so am1's are below PASS's in a
//   program short of it. Those so matched are not counted as words the text lacks.
static int
checkWords(Convert *cP, const Model *mP, const char *dumpPathP)
{
bool *haveP;
bool *literalP;
bool *badP;
bool *lackP;
Value *wordsP;
Value rest;
Value place;
Value mine;
int compared;
int nBad;
int nLack;
int shown;
int i;

    haveP = poolGet(cP->toolP, (BLOCKWORDS * sizeof(*haveP)));
    literalP = poolGet(cP->toolP, (BLOCKWORDS * sizeof(*literalP)));
    badP = poolGet(cP->toolP, (BLOCKWORDS * sizeof(*badP)));
    lackP = poolGet(cP->toolP, (BLOCKWORDS * sizeof(*lackP)));
    wordsP = poolGet(cP->toolP, (BLOCKWORDS * sizeof(*wordsP)));
    readDump(cP, dumpPathP, haveP, wordsP);

    compared = 0;
    nBad = 0;
    for( i = 0; i < BLOCKWORDS; ++i )
    {
        compared += (mP->have[i] ? 1:0);
        if( !mP->have[i] || mP->isLiteral[i] || (haveP[i] && (wordsP[i] == mP->words[i])) )
        {
            continue;
        }
        if( haveP[i] && (mP->nWordLits[i] == 1) )
        {
            mine = mP->wordLit[i];
            rest = ((mP->words[i] - mine) & WORDMASK);
            place = ((wordsP[i] - rest) & WORDMASK);
            if( (place < BLOCKWORDS) && haveP[place] && (mine >= 0) && (mine < BLOCKWORDS)
                && mP->have[mine] && (wordsP[place] == mP->words[mine]) )
            {
                literalP[place] = true;
                continue;
            }
        }
        badP[i] = true;
        ++nBad;
    }
    nLack = 0;
    for( i = 0; (i < BLOCKWORDS) && (i < mP->literalLow); ++i )
    {
        lackP[i] = (haveP[i] && !mP->have[i] && !literalP[i]);
        nLack += (lackP[i] ? 1:0);
    }

    printf("check: %d words compared, %d differ; %d of am1's words below the literals "
        "not in the text\n", compared, nBad, nLack);
    shown = 0;
    for( i = 0; (i < BLOCKWORDS) && (shown < SHOWNWORDS); ++i )
    {
        if( badP[i] )
        {
            printf("check: %o model %06o am1 %s\n", (unsigned)i, (unsigned)mP->words[i],
                (haveP[i] ? poolPrint(cP->toolP, "%06o", (unsigned)wordsP[i]):"None"));
            ++shown;
        }
    }
    shown = 0;
    for( i = 0; (i < BLOCKWORDS) && (shown < SHOWNWORDS); ++i )
    {
        if( lackP[i] )
        {
            printf("check: %o am1 %06o, not in the text\n", (unsigned)i, (unsigned)wordsP[i]);
            ++shown;
        }
    }
    return((nBad || nLack) ? 1:0);
}
