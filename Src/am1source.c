/*
 * am1source reads an am1 program back from the files am1 wrote for it, as am1source.h describes.
 *
 * The source is read twice.
 * The first pass parses the statements and gives each its place, and a literal has no address yet.
 * The second evaluates every word, a literal's address taken from the pool am1 put it in.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "am1source.h"

#define SHOWNWORDS 10                   // the differing words listed at most
#define SHIFTTOP 40                     // a shift of more leaves nothing of a word
#define FIRSTFREE 4                     // where am1 starts a program that gives no address
#define BANKDOT (-1)                    // name:. is the statement's bank
#define BANKSTAR (-2)                   // name:* is the bank that has the name

// The place reached in a statement's text.
typedef struct
{
    Program *pP;
    const Stmt *stmtP;
    const char *atP;
} Parse;

// The state of reading the preprocessed source.
typedef struct
{
    Program *pP;
    const char *fileP;
    int line;
    int bank;
    int scope;
    bool titled;                        // the title line has passed
    bool inComment;
} Reader;

typedef struct
{
    const char *nameP;
    void (*readP)(Reader *rP, const char *restP);
} Directive;

static Expr *parseTerms(Parse *aP);
static Expr *parseUnary(Parse *aP);
static void readStatement(Reader *rP, const char *textP);

// Prints a statement's file, line and text with a message, and ends the program.
static void __attribute__((noreturn))
stmtFail(const Program *pP, const Stmt *stmtP, const char *messageP)
{
    toolFail(pP->toolP, "%s: %s: %s", stmtOrigin(pP, stmtP),
        (stmtP->textP ? stmtP->textP:""), messageP);
}

// Returns a statement's file and line, as file:line.
const char *
stmtOrigin(const Program *pP, const Stmt *stmtP)
{
    return(poolPrint(pP->toolP, "%s:%d", stmtP->fileP, stmtP->line));
}

// Adds two words in one's complement.
// The sum may be minus zero.
Value
addWords(Value a, Value b)
{
Value sum;

    sum = (a + b);
    if( sum > WORDMASK )
    {
        sum = ((sum + 1) & WORDMASK);
    }
    return(sum);
}

// Returns a word with minus zero made zero, as am1 leaves a sum.
static Value
noMinusZero(Value word)
{
    return((word == MINUSZERO) ? 0:word);
}

// Returns a one's complement word as a signed number.
static Value
signedValue(Value word)
{
    return((word <= (WORDMASK >> 1)) ? word:-(word ^ WORDMASK));
}

// Returns a signed number as a one's complement word.
static Value
wordOf(Value number)
{
    return((number >= 0) ? (number & WORDMASK):((-number & WORDMASK) ^ WORDMASK));
}

// Returns what am1 makes of two words and an operator, < and > being the shifts.
Value
binaryWord(Tool *toolP, char op, Value a, Value b)
{
    switch( op )
    {
        case '|':
            return(a | b);

        case '&':
            return(a & b);

        case '^':
            return(a ^ b);

        case '<':
            return((b > SHIFTTOP) ? 0:((a << b) & WORDMASK));

        case '>':
            return((b > SHIFTTOP) ? 0:(a >> b));

        case '+':
            return(noMinusZero(addWords(a, b)));

        case '-':
            return(noMinusZero(addWords(a, (b ^ WORDMASK))));

        case '*':
            return(wordOf(signedValue(a) * signedValue(b)));

        default:
            break;
    }
    if( signedValue(b) == 0 )
    {
        toolFail(toolP, "a division by 0");
    }
    return(wordOf((op == '/') ? (signedValue(a) / signedValue(b))
        :(signedValue(a) % signedValue(b))));
}

static bool
isDigitChar(char c)
{
    return((c >= '0') && (c <= '9'));
}

// Returns true for a character that can begin a name.
static bool
isNameStart(char c)
{
    return(isWordChar(c) && !isDigitChar(c));
}

// Returns an expression with nothing in it but its kind.
static Expr *
exprNew(Program *pP, ExprKind kind)
{
Expr *exprP;

    exprP = poolGet(pP->toolP, sizeof(*exprP));
    exprP->kind = kind;
    return(exprP);
}

// Takes a character when it is next after any blanks.
// Returns false when it is not.
static bool
parseTake(Parse *aP, char c)
{
    if( *skipBlanks(aP->atP) != c )
    {
        return(false);
    }
    aP->atP = (skipBlanks(aP->atP) + 1);
    return(true);
}

// Returns the value of a number am1 can read, octal unless it begins 0d, 0x or 0b.
static Value
numberValue(Parse *aP, const char *textP)
{
char *endP;
Value value;
int base;

    base = 8;
    if( (textP[0] == '0') && textP[1] && strchr("dxbo", textP[1]) )
    {
        base = ((textP[1] == 'd') ? 10:((textP[1] == 'x') ? 16:((textP[1] == 'b') ? 2:8)));
        textP += 2;
    }
    value = strtoll(textP, &endP, base);
    if( !*textP || *endP )
    {
        stmtFail(aP->pP, aP->stmtP, "a number am1 would not take");
    }
    return(value);
}

// Returns a character after a backslash as am1 gives it, moving past it.
// atP is at the character after the backslash.
static Value
escapedChar(Parse *aP)
{
static const char letters[] = "ntrbfe\\'\"";
static const char values[] = "\n\t\r\b\f\033\\'\"";
const char *foundP;
Value value;
int count;

    if( (*aP->atP >= '0') && (*aP->atP <= '7') )
    {
        value = 0;
        for( count = 0; (count < 3) && (*aP->atP >= '0') && (*aP->atP <= '7'); ++count )
        {
            value = ((value << 3) | (*aP->atP++ - '0'));
        }
        return(value);
    }
    if( (*aP->atP == '^') && aP->atP[1] )
    {
        aP->atP += 2;
        return(aP->atP[-1] & 037);
    }
    if( !*aP->atP || !(foundP = strchr(letters, *aP->atP)) )
    {
        stmtFail(aP->pP, aP->stmtP, "an escape that is not known");
    }
    ++aP->atP;
    return(values[foundP - letters]);
}

// Reads the character of a quoted one, 'c', whose first quote has been taken.
static Expr *
parseChar(Parse *aP)
{
Expr *exprP;

    exprP = exprNew(aP->pP, EXPR_NUMBER);
    if( *aP->atP == '\\' )
    {
        ++aP->atP;
        exprP->value = escapedChar(aP);
    }
    else if( *aP->atP )
    {
        exprP->value = *aP->atP++;
    }
    if( *aP->atP++ != '\'' )
    {
        stmtFail(aP->pP, aP->stmtP, "a quote with no end");
    }
    return(exprP);
}

// Reads the bank after a term, name:3, name:. or name:*, when there is one.
static Expr *
parseBank(Parse *aP, Expr *termP)
{
const char *atP;
Expr *exprP;
int bank;

    if( !parseTake(aP, ':') )
    {
        return(termP);
    }
    if( parseTake(aP, '.') )
    {
        bank = BANKDOT;
    }
    else if( parseTake(aP, '*') )
    {
        bank = BANKSTAR;
    }
    else
    {
        atP = skipBlanks(aP->atP);
        aP->atP = skipWord(atP);
        bank = (int)numberValue(aP, poolString(aP->pP->toolP, atP, (size_t)(aP->atP - atP)));
        if( bank >= BANKS )
        {
            stmtFail(aP->pP, aP->stmtP, "a bank there is not");
        }
    }
    exprP = termP;
    if( termP->kind != EXPR_NAME )
    {
        exprP = exprNew(aP->pP, EXPR_BANKED);
        exprP->leftP = termP;
    }
    exprP->banked = true;
    exprP->bank = bank;
    return(exprP);
}

// Reads a number, a name, the location, or an expression in parentheses or brackets.
static Expr *
parsePrimary(Parse *aP)
{
const char *atP;
const char *endP;
Expr *exprP;

    if( parseTake(aP, '(') )
    {
        exprP = parseTerms(aP);
        if( !parseTake(aP, ')') )
        {
            stmtFail(aP->pP, aP->stmtP, "a parenthesis with no end");
        }
        return(parseBank(aP, exprP));
    }
    if( parseTake(aP, '[') )
    {
        exprP = exprNew(aP->pP, EXPR_LITERAL);
        exprP->leftP = parseTerms(aP);
        if( !parseTake(aP, ']') && *skipBlanks(aP->atP) )
        {
            stmtFail(aP->pP, aP->stmtP, "a bracket with no end");
        }
        return(exprP);
    }
    if( parseTake(aP, '.') )
    {
        return(parseBank(aP, exprNew(aP->pP, EXPR_DOT)));
    }
    if( parseTake(aP, '\'') )
    {
        return(parseChar(aP));
    }

    // A word that begins with a digit is a number when digits alone or a base's letter follow.
    // Otherwise it is a name, as the shift count 3s is.
    atP = skipBlanks(aP->atP);
    endP = skipWord(atP);
    if( endP == atP )
    {
        stmtFail(aP->pP, aP->stmtP, "a form that is not known");
    }
    aP->atP = endP;
    if( isDigitChar(*atP) && ((atP + strspn(atP, "0123456789") == endP)
        || ((*atP == '0') && strchr("dxbo", atP[1]) && ((endP - atP) > 2))) )
    {
        exprP = exprNew(aP->pP, EXPR_NUMBER);
        exprP->value = (numberValue(aP, poolString(aP->pP->toolP, atP, (size_t)(endP - atP)))
            & WORDMASK);
    }
    else
    {
        exprP = exprNew(aP->pP, EXPR_NAME);
        exprP->spellingP = poolString(aP->pP->toolP, atP, (size_t)(endP - atP));
    }
    return(parseBank(aP, exprP));
}

// Reads a term with the signs before it.
static Expr *
parseUnary(Parse *aP)
{
Expr *exprP;

    if( parseTake(aP, '+') )
    {
        return(parseUnary(aP));
    }
    if( (*skipBlanks(aP->atP) != '-') && (*skipBlanks(aP->atP) != '~') )
    {
        return(parsePrimary(aP));
    }
    exprP = exprNew(aP->pP, ((*skipBlanks(aP->atP) == '-') ? EXPR_NEGATE:EXPR_NOT));
    aP->atP = (skipBlanks(aP->atP) + 1);
    exprP->leftP = parseUnary(aP);
    return(exprP);
}

// Returns the rank of the operator next in the text, the highest taken first, and its letter in
// *opP.
// Returns 0 when no operator is next.
static int
operatorRank(const Parse *aP, char *opP)
{
const char *atP;

    atP = skipBlanks(aP->atP);
    *opP = *atP;
    switch( *atP )
    {
        case '|':
            return(1);

        case '^':
            return(2);

        case '&':
            return(3);

        case '<':
        case '>':
            return((atP[1] == *atP) ? 4:0);

        case '+':
        case '-':
            return(5);

        case '*':
        case '/':
        case '%':
            return(6);

        default:
            break;
    }
    return(0);
}

// Reads a term and the operators after it of a rank or higher.
static Expr *
parseBinary(Parse *aP, int least)
{
Expr *exprP;
Expr *leftP;
char op;
int rank;

    leftP = parseUnary(aP);
    while( ((rank = operatorRank(aP, &op)) >= least) && rank )
    {
        aP->atP = (skipBlanks(aP->atP) + (((op == '<') || (op == '>')) ? 2:1));
        exprP = exprNew(aP->pP, EXPR_BINARY);
        exprP->op = op;
        exprP->leftP = leftP;
        exprP->rightP = parseBinary(aP, (rank + 1));
        leftP = exprP;
    }
    return(leftP);
}

// Reads an expression.
// Blanks between its terms are an inclusive or, below every operator.
static Expr *
parseTerms(Parse *aP)
{
Expr *exprP;
Expr *lastP;
char next;

    exprP = parseBinary(aP, 1);
    lastP = exprP;
    while( (next = *skipBlanks(aP->atP)) && (isWordChar(next) || strchr("'([~.-", next)) )
    {
        if( lastP == exprP )
        {
            exprP = exprNew(aP->pP, EXPR_OR);
            exprP->leftP = lastP;
        }
        lastP->nextP = parseBinary(aP, 1);
        lastP = lastP->nextP;
    }
    return(exprP);
}

// Returns the expression of a whole text, or ends the program.
static Expr *
parseText(Program *pP, const Stmt *stmtP, const char *textP)
{
Parse parse = { pP, stmtP, textP };
Expr *exprP;

    exprP = parseTerms(&parse);
    if( *skipBlanks(parse.atP) )
    {
        stmtFail(pP, stmtP, "more than an expression");
    }
    return(exprP);
}

// Adds a statement where the reader is.
static Stmt *
stmtAdd(Reader *rP, StmtKind kind, const char *textP)
{
Program *pP;
Stmt *stmtP;

    pP = rP->pP;
    pP->stmtsP = poolGrow(pP->toolP, pP->stmtsP, pP->nStmts, &pP->maxStmts,
        sizeof(*pP->stmtsP));
    stmtP = &pP->stmtsP[pP->nStmts];
    memset(stmtP, 0, sizeof(*stmtP));
    stmtP->kind = kind;
    stmtP->number = pP->nStmts++;
    stmtP->bank = rP->bank;
    stmtP->scope = rP->scope;
    stmtP->fileP = rP->fileP;
    stmtP->line = rP->line;
    stmtP->textP = textP;
    return(stmtP);
}

// Adds a scope inside another and returns its number.
static int
scopeAdd(Program *pP, int parent)
{
    pP->scopesP = poolGrow(pP->toolP, pP->scopesP, pP->nScopes, &pP->maxScopes,
        sizeof(*pP->scopesP));
    memset(&pP->scopesP[pP->nScopes], 0, sizeof(*pP->scopesP));
    pP->scopesP[pP->nScopes].parent = parent;
    return(pP->nScopes++);
}

// Declares the names of a list with commas in the scope the reader is in.
static void
declareNames(Reader *rP, const char *restP)
{
const char *nameP;
size_t length;

    for( ; *restP; restP += (length + (restP[length] == ',')) )
    {
        length = strcspn(restP, ",");
        nameP = trimmed(rP->pP->toolP, restP, length);
        if( *nameP )
        {
            stringsAdd(rP->pP->toolP, &rP->pP->scopesP[rP->scope].names, nameP);
        }
    }
}

static void
readLocal(Reader *rP, const char *restP)
{
Stmt *stmtP;

    rP->scope = scopeAdd(rP->pP, rP->scope);
    declareNames(rP, restP);
    stmtP = stmtAdd(rP, STMT_SCOPE, "local");
    stmtP->otherScope = rP->scope;
}

static void
readAddLocal(Reader *rP, const char *restP)
{
    if( rP->scope == NOSCOPE )
    {
        toolFail(rP->pP->toolP, "%s:%d: addlocal outside every local", rP->fileP, rP->line);
    }
    declareNames(rP, restP);
}

static void
readEndLocal(Reader *rP, const char *restP)
{
Stmt *stmtP;
int scope;

    (void)restP;
    if( rP->scope == NOSCOPE )
    {
        toolFail(rP->pP->toolP, "%s:%d: endlocal with no local", rP->fileP, rP->line);
    }
    scope = rP->scope;
    rP->scope = rP->pP->scopesP[scope].parent;
    stmtP = stmtAdd(rP, STMT_ENDSCOPE, "endlocal");
    stmtP->otherScope = scope;
}

static void
readBank(Reader *rP, const char *restP)
{
Stmt stmt = { .fileP = rP->fileP, .line = rP->line, .textP = restP };
Parse parse = { rP->pP, &stmt, restP };
Value bank;

    bank = numberValue(&parse, restP);
    if( bank >= BANKS )
    {
        stmtFail(rP->pP, &stmt, "a bank there is not");
    }
    rP->bank = (int)bank;
}

static void
readPool(Reader *rP, const char *restP)
{
    (void)restP;
    stmtAdd(rP, STMT_POOL, "constants");
}

// Drops a directive that makes no word.
// The converter's check does what an assert did.
static void
readNothing(Reader *rP, const char *restP)
{
    (void)rP;
    (void)restP;
}

static void
readTable(Reader *rP, const char *restP)
{
Stmt *stmtP;
size_t length;

    length = strcspn(restP, ",");
    stmtP = stmtAdd(rP, STMT_TABLE, restP);
    stmtP->exprP = parseText(rP->pP, stmtP, poolString(rP->pP->toolP, restP, length));
    if( restP[length] )
    {
        stmtP->fillP = parseText(rP->pP, stmtP, (restP + length + 1));
    }
}

// Reads a string into words of two characters, with one 0 after it and another to fill a word.
static void
readAscii(Reader *rP, const char *restP)
{
Parse parse;
Stmt *stmtP;
const char *endP;
Value c;
int count;

    stmtP = stmtAdd(rP, STMT_ASCII, restP);
    endP = strrchr(restP, '"');
    if( (*restP != '"') || (endP == restP) )
    {
        stmtFail(rP->pP, stmtP, "a string with no quotes");
    }
    stmtP->asciiP = poolGet(rP->pP->toolP, (((size_t)(endP - restP) / 2) + 1)
        * sizeof(*stmtP->asciiP));
    parse.pP = rP->pP;
    parse.stmtP = stmtP;
    parse.atP = (restP + 1);
    for( count = 0; parse.atP < endP; ++count )
    {
        c = *parse.atP++;
        if( c == '\\' )
        {
            c = escapedChar(&parse);
        }
        stmtP->asciiP[count / 2] |= ((count & 1) ? c:(c << 9));
    }
    stmtP->length = ((count / 2) + 1);
}

static const Directive directives[] =
{
    { "local", readLocal },
    { "loc", readLocal },
    { "addlocal", readAddLocal },
    { "addloc", readAddLocal },
    { "endlocal", readEndLocal },
    { "endloc", readEndLocal },
    { "bank", readBank },
    { "constants", readPool },
    { "start", readPool },
    { "stop", readPool },
    { "assert", readNothing },
    { "octal", readNothing },
    { "table", readTable },
    { "ascii", readAscii },
};

// The words am1 has a meaning for that nothing here reads.
static const char *refused[] =
{
    "text", "flexo", "char", "decimal", "var", "variables", "private", "priv", "export", "import",
};

// Returns the slash that ends a location assignment, or NULL when the text is a word.
// Notes:
// - The slash is the first with nothing but blanks or the end after it and no blank before it.
// - The address has no blank outside parentheses but beside an operator.
//   A blank there makes two terms, and the slash is a division.
static const char *
orgSlash(const char *textP)
{
const char *slashP;
const char *atP;
char before;
char after;
int depth;

    for( slashP = strchr(textP, '/'); slashP; slashP = strchr((slashP + 1), '/') )
    {
        if( (slashP > textP) && !isBlank(slashP[-1]) && (!slashP[1] || isBlank(slashP[1])) )
        {
            break;
        }
    }
    if( !slashP )
    {
        return(NULL);
    }
    depth = 0;
    before = ' ';
    for( atP = textP; atP < slashP; ++atP )
    {
        depth += ((*atP == '(') ? 1:0);
        depth -= ((*atP == ')') ? 1:0);
        if( (*atP == '[') || (depth < 0) )
        {
            return(NULL);
        }
        if( !isBlank(*atP) )
        {
            before = *atP;
            continue;
        }
        after = *skipBlanks(atP);
        if( !depth && !strchr("-+*|&", before) && !strchr("-+*|&", after) )
        {
            return(NULL);
        }
    }
    return(depth ? NULL:slashP);
}

// Reads a statement that begins with a name, when the name is a label or a directive's.
// Returns the text left after a label, "" after a directive, or NULL when it is neither.
static const char *
readNamed(Reader *rP, const char *textP)
{
const char *endP;
const char *wordP;
const char *restP;
size_t i;

    endP = skipWord(textP);
    if( !isNameStart(*textP) )
    {
        return(NULL);
    }
    wordP = poolString(rP->pP->toolP, textP, (size_t)(endP - textP));
    restP = skipBlanks(endP);
    if( *restP == ',' )
    {
        stmtAdd(rP, STMT_LABEL, wordP);
        return(skipBlanks(restP + 1));
    }
    for( i = 0; i < (sizeof(directives) / sizeof(directives[0])); ++i )
    {
        if( strcmp(wordP, directives[i].nameP) == 0 )
        {
            directives[i].readP(rP, restP);
            return("");
        }
    }
    for( i = 0; i < (sizeof(refused) / sizeof(refused[0])); ++i )
    {
        if( strcmp(wordP, refused[i]) == 0 )
        {
            toolFail(rP->pP->toolP, "%s:%d: %s is not converted", rP->fileP, rP->line, wordP);
        }
    }
    return(NULL);
}

// Reads a statement, the labels and the location assignment before its word among it.
static void
readStatement(Reader *rP, const char *textP)
{
const char *restP;
const char *slashP;
Stmt *stmtP;

    while( *textP )
    {
        if( (restP = readNamed(rP, textP)) )
        {
            textP = restP;
            continue;
        }
        if( (slashP = orgSlash(textP)) )
        {
            stmtP = stmtAdd(rP, STMT_ORG, poolString(rP->pP->toolP, textP,
                (size_t)(slashP - textP)));
            stmtP->exprP = parseText(rP->pP, stmtP, stmtP->textP);
            textP = skipBlanks(slashP + 1);
            continue;
        }
        stmtP = stmtAdd(rP, STMT_WORD, textP);
        stmtP->exprP = parseText(rP->pP, stmtP, textP);
        return;
    }
}

// Returns the length of a quoted string or character at atP, or 0 when none begins there.
static size_t
quotedLength(const char *atP)
{
const char *endP;

    if( *atP == '"' )
    {
        for( endP = (atP + 1); *endP && (*endP != '"'); ++endP )
        {
            endP += (((*endP == '\\') && endP[1]) ? 1:0);
        }
        return((size_t)(endP - atP) + (*endP == '"'));
    }
    if( (*atP != '\'') || !atP[1] )
    {
        return(0);
    }
    if( atP[1] != '\\' )
    {
        return((atP[2] == '\'') ? 3:0);
    }
    if( (atP[2] == '^') && atP[3] )
    {
        return((atP[4] == '\'') ? 5:0);
    }
    if( !atP[2] )
    {
        return(0);
    }
    endP = (atP + 3 + strspn((atP + 3), "01234567"));
    return((*endP == '\'') ? (size_t)((endP - atP) + 1):0);
}

// Reads a line's statements, those between semicolons, up to a comment.
static void
readStatements(Reader *rP, const char *lineP)
{
const char *atP;
size_t quoted;

    for( atP = lineP; ; ++atP )
    {
        if( (quoted = quotedLength(atP)) )
        {
            atP += (quoted - 1);
            continue;
        }
        if( *atP && (*atP != ';') && ((atP[0] != '/') || (atP[1] != '/')) )
        {
            continue;
        }
        readStatement(rP, trimmed(rP->pP->toolP, lineP, (size_t)(atP - lineP)));
        if( *atP != ';' )
        {
            return;
        }
        lineP = (atP + 1);
    }
}

// Takes a line the preprocessor put in, # line "file".
// Returns false when it is not one.
static bool
readMarker(Reader *rP, const char *lineP)
{
const char *nameP;
const char *endP;
const char *slashP;

    if( (lineP[0] != '#') || (lineP[1] != ' ') || !isDigitChar(lineP[2])
        || !(nameP = strchr(lineP, '"')) || !(endP = strchr((nameP + 1), '"')) )
    {
        return(false);
    }
    rP->line = atoi(lineP + 2);
    nameP = poolString(rP->pP->toolP, (nameP + 1), (size_t)(endP - (nameP + 1)));
    slashP = strrchr(nameP, '/');
    rP->fileP = (slashP ? (slashP + 1):nameP);
    return(true);
}

// Reads the preprocessed source into statements.
// The first line that is not a comment is the title.
static void
readSource(Program *pP, const char *pathP)
{
Reader reader = { .pP = pP, .fileP = "" };
char *cursorP;
const char *lineP;
const char *endP;

    cursorP = readFile(pP->toolP, pathP, NULL);
    while( (lineP = nextLine(&cursorP)) )
    {
        if( readMarker(&reader, lineP) )
        {
            continue;
        }
        if( reader.inComment || (strncmp(skipBlanks(lineP), "/*", 2) == 0) )
        {
            endP = strstr(lineP, "*/");
            reader.inComment = !endP;
            lineP = (endP ? (endP + 2):"");
        }
        if( reader.titled )
        {
            readStatements(&reader, lineP);
        }
        else if( *skipBlanks(lineP) && (strncmp(skipBlanks(lineP), "//", 2) != 0) )
        {
            reader.titled = true;
        }
        ++reader.line;
    }
    if( reader.scope != NOSCOPE )
    {
        toolFail(pP->toolP, "%s: a local with no endlocal", pathP);
    }
}

// Reads the two octal numbers a line begins with.
// Returns false when it does not have them.
static bool
twoOctals(Tool *toolP, const char *lineP, Value *firstP, Value *secondP)
{
const char *atP;
size_t length;

    atP = skipBlanks(lineP);
    length = strspn(atP, "01234567");
    if( !octalValue(poolString(toolP, atP, length), firstP) )
    {
        return(false);
    }
    atP = skipBlanks(atP + length);
    length = strspn(atP, "01234567");
    return(octalValue(poolString(toolP, atP, length), secondP));
}

// Reads am1's -T dump, each word's address and value.
// The last line is the start address.
static void
readWords(Program *pP, const char *pathP)
{
char *cursorP;
const char *lineP;
const char *nextP;
Value address;
Value word;
int count;

    cursorP = readFile(pP->toolP, pathP, NULL);
    count = 0;
    for( lineP = nextLine(&cursorP); lineP; lineP = nextP )
    {
        if( !(nextP = nextLine(&cursorP)) )
        {
            break;
        }
        if( !twoOctals(pP->toolP, lineP, &address, &word) || (address >= CORETOP)
            || (word > WORDMASK) )
        {
            toolFail(pP->toolP, "%s: %s is not a word of am1's -T dump", pathP, lineP);
        }
        pP->haveP[address] = true;
        pP->wordsP[address] = word;
        ++count;
    }
    if( !count )
    {
        toolFail(pP->toolP, "%s has no words", pathP);
    }
}

// Reads the addresses of am1's literals from its origin map, the lines P address.
static void
readPoolMap(Program *pP, const char *pathP)
{
char *cursorP;
const char *lineP;
Value address;

    cursorP = readFile(pP->toolP, pathP, NULL);
    while( (lineP = nextLine(&cursorP)) )
    {
        if( strncmp(lineP, "P ", 2) != 0 )
        {
            continue;
        }
        if( !octalValue(poolString(pP->toolP, (lineP + 2), strspn((lineP + 2), "01234567")),
            &address) || (address >= CORETOP) )
        {
            toolFail(pP->toolP, "%s: %s is not a literal's address", pathP, lineP);
        }
        pP->isPoolP[address] = true;
    }
}

// Returns the name of that spelling and owner, or NULL.
static Name *
nameFind(const Program *pP, bool global, int owner, const char *spellingP)
{
Name *nameP;
int i;

    for( i = 0; i < pP->nNames; ++i )
    {
        nameP = pP->namesP[i];
        if( (nameP->owner == owner) && (nameP->global == global)
            && (strcmp(nameP->nameP, spellingP) == 0) )
        {
            return(nameP);
        }
    }
    return(NULL);
}

// Returns the name of that spelling and owner, added when it is new.
static Name *
nameGet(Program *pP, bool global, int owner, const char *spellingP)
{
Name *nameP;

    if( (nameP = nameFind(pP, global, owner, spellingP)) )
    {
        return(nameP);
    }
    nameP = poolGet(pP->toolP, sizeof(*nameP));
    nameP->nameP = spellingP;
    nameP->global = global;
    nameP->owner = owner;
    nameP->number = pP->nNames;
    pP->namesP = poolGrow(pP->toolP, pP->namesP, pP->nNames, &pP->maxNames,
        sizeof(*pP->namesP));
    pP->namesP[pP->nNames++] = nameP;
    return(nameP);
}

// Reads am1's symbols, each a line of its address, its kind and its name.
// They are the globals, and each has the address it must be found at.
static void
readSymbols(Program *pP, const char *pathP)
{
char *cursorP;
const char *lineP;
const char *atP;
Value address;
Name *nameP;

    cursorP = readFile(pP->toolP, pathP, NULL);
    while( (lineP = nextLine(&cursorP)) )
    {
        atP = skipBlanks(lineP);
        if( (strspn(atP, "01234567") != 6) || (atP[6] != ' ') || !atP[7]
            || !strchr("GIX", atP[7]) || (atP[8] != ' ') )
        {
            continue;
        }
        octalValue(poolString(pP->toolP, atP, 6), &address);
        if( address >= CORETOP )
        {
            toolFail(pP->toolP, "%s: %s is past the last bank", pathP, lineP);
        }
        atP += 9;
        nameP = nameGet(pP, true, (int)(address >> BANKSHIFT),
            poolString(pP->toolP, atP, strcspn(atP, " ")));
        nameP->at = (address & BANKMASK);
    }
}

// Returns true when a scope is another or is inside it.
bool
scopeInside(const Program *pP, int scope, int outer)
{
    while( (scope != NOSCOPE) && (scope != outer) )
    {
        scope = pP->scopesP[scope].parent;
    }
    return(scope == outer);
}

// Returns the innermost scope around a statement that declares a name, or NOSCOPE.
static int
scopeOf(const Program *pP, int scope, const char *spellingP)
{
    while( (scope != NOSCOPE) && !stringsHave(&pP->scopesP[scope].names, spellingP) )
    {
        scope = pP->scopesP[scope].parent;
    }
    return(scope);
}

// Returns the label a name stands for in a statement, a local before a global of its bank.
static Name *
nameAt(Program *pP, const Stmt *stmtP, const char *spellingP)
{
int scope;

    if( (scope = scopeOf(pP, stmtP->scope, spellingP)) != NOSCOPE )
    {
        return(nameGet(pP, false, scope, spellingP));
    }
    return(nameGet(pP, true, stmtP->bank, spellingP));
}

// Returns a global's bank, the statement's own when it has the name there.
static int
bankWith(const Program *pP, const Stmt *stmtP, const char *spellingP)
{
int bank;

    if( nameFind(pP, true, stmtP->bank, spellingP) )
    {
        return(stmtP->bank);
    }
    for( bank = 0; bank < BANKS; ++bank )
    {
        if( nameFind(pP, true, bank, spellingP) )
        {
            return(bank);
        }
    }
    stmtFail(pP, stmtP, "a name no bank has");
}

// Gives a name in an expression its meaning, a label, a mnemonic or the statement's bank.
static void
resolveName(Program *pP, const Stmt *stmtP, Expr *exprP)
{
const char *spellingP;
Value value;

    spellingP = exprP->spellingP;
    if( exprP->banked )
    {
        if( exprP->bank == BANKDOT )
        {
            exprP->bank = stmtP->bank;
        }
        else if( exprP->bank == BANKSTAR )
        {
            exprP->bank = bankWith(pP, stmtP, spellingP);
        }
        exprP->nameP = nameGet(pP, true, exprP->bank, spellingP);
        return;
    }
    if( strcmp(spellingP, "thisbank") == 0 )
    {
        exprP->kind = EXPR_NUMBER;
        exprP->value = ((Value)stmtP->bank << BANKSHIFT);
        return;
    }

    // A program's name hides the mnemonic spelled the same.
    // The mnemonics are in lower case.
    if( (scopeOf(pP, stmtP->scope, spellingP) == NOSCOPE)
        && !nameFind(pP, true, stmtP->bank, spellingP)
        && !strpbrk(spellingP, "ABCDEFGHIJKLMNOPQRSTUVWXYZ")
        && namesGet(pP->mnemonicsP, upperString(pP->toolP, spellingP, strlen(spellingP)),
            &value) )
    {
        exprP->kind = EXPR_MNEMONIC;
        exprP->value = value;
        return;
    }
    exprP->nameP = nameAt(pP, stmtP, spellingP);
}

// Resolves every name of an expression.
static void
resolveNames(Program *pP, const Stmt *stmtP, Expr *exprP)
{
    for( ; exprP; exprP = exprP->nextP )
    {
        if( exprP->kind == EXPR_NAME )
        {
            resolveName(pP, stmtP, exprP);
            continue;
        }
        if( exprP->kind == EXPR_BANKED )
        {
            if( exprP->bank == BANKSTAR )
            {
                stmtFail(pP, stmtP, "a :* after what is not a name");
            }
            exprP->bank = ((exprP->bank == BANKDOT) ? stmtP->bank:exprP->bank);
        }
        resolveNames(pP, stmtP, exprP->leftP);
        resolveNames(pP, stmtP, exprP->rightP);
    }
}

// Returns the first pool after a statement in its bank, or -1 when there is none.
int
poolAfter(const Program *pP, const Stmt *stmtP)
{
int i;

    for( i = 0; i < pP->nPools; ++i )
    {
        if( (pP->poolsP[i].bank == stmtP->bank) && (pP->poolsP[i].stmt > stmtP->number) )
        {
            return(i);
        }
    }
    return(-1);
}

// Returns the address of a literal of a statement, in the first pool after it that has the value.
static Value
literalAddress(const Program *pP, const Stmt *stmtP, Value value)
{
const Pool *poolP;
int first;
int i;
int j;

    first = poolAfter(pP, stmtP);
    for( i = first; (i >= 0) && (i < pP->nPools); ++i )
    {
        poolP = &pP->poolsP[i];
        for( j = 0; (poolP->bank == stmtP->bank) && (j < poolP->length); ++j )
        {
            if( pP->wordsP[(poolP->bank << BANKSHIFT) + poolP->at + j] == value )
            {
                return(poolP->at + j);
            }
        }
    }
    stmtFail(pP, stmtP, "a literal am1's pools do not have");
}

// Returns an expression's value.
// litsP is a statement to count the literals in, or NULL, and a literal is 0 in the first pass,
// before the pools are known.
static Value
evaluate(const Program *pP, const Stmt *stmtP, const Expr *exprP, bool placing, Stmt *litsP)
{
const Expr *termP;
Value value;
Value left;

    switch( exprP->kind )
    {
        case EXPR_NUMBER:
        case EXPR_MNEMONIC:
            return(exprP->value);

        case EXPR_DOT:
            return(stmtP->at);

        case EXPR_NAME:
            if( !exprP->nameP->placed )
            {
                stmtFail(pP, stmtP, poolPrint(pP->toolP, "%s has no address %s",
                    exprP->spellingP, (placing ? "yet":"")));
            }
            return((exprP->banked ? ((Value)exprP->bank << BANKSHIFT):0) | exprP->nameP->at);

        case EXPR_BANKED:
            value = evaluate(pP, stmtP, exprP->leftP, placing, litsP);
            return(((Value)exprP->bank << BANKSHIFT) | (value & BANKMASK));

        case EXPR_OR:
            value = 0;
            for( termP = exprP->leftP; termP; termP = termP->nextP )
            {
                value |= evaluate(pP, stmtP, termP, placing, litsP);
            }
            return(value);

        case EXPR_NEGATE:
            return(noMinusZero(evaluate(pP, stmtP, exprP->leftP, placing, litsP) ^ WORDMASK));

        case EXPR_NOT:
            return(evaluate(pP, stmtP, exprP->leftP, placing, litsP) ^ WORDMASK);

        case EXPR_BINARY:
            left = evaluate(pP, stmtP, exprP->leftP, placing, litsP);
            value = evaluate(pP, stmtP, exprP->rightP, placing, litsP);
            return(binaryWord(pP->toolP, exprP->op, left, value));

        case EXPR_LITERAL:
            break;
    }
    value = evaluate(pP, stmtP, exprP->leftP, placing, litsP);
    left = (placing ? 0:literalAddress(pP, stmtP, value));
    if( litsP )
    {
        ++litsP->nLits;
        litsP->litValue = value;
        litsP->litAt = left;
    }
    return(left);
}

// Returns an expression's value in a statement of a program that has been read.
Value
exprValue(const Program *pP, const Stmt *stmtP, const Expr *exprP)
{
    return(evaluate(pP, stmtP, exprP, false, NULL));
}

// Adds the pool am1 placed at a statement, and gives the statement its length.
static void
poolAdd(Program *pP, Stmt *stmtP)
{
Pool *poolP;
int address;

    address = ((stmtP->bank << BANKSHIFT) + stmtP->at);
    while( ((address + stmtP->length) < CORETOP) && pP->isPoolP[address + stmtP->length] )
    {
        ++stmtP->length;
    }
    if( !stmtP->length )
    {
        return;
    }
    pP->poolsP = poolGrow(pP->toolP, pP->poolsP, pP->nPools, &pP->maxPools,
        sizeof(*pP->poolsP));
    poolP = &pP->poolsP[pP->nPools++];
    poolP->bank = stmtP->bank;
    poolP->stmt = stmtP->number;
    poolP->at = stmtP->at;
    poolP->length = stmtP->length;
}

// Gives each statement its address and each label its place.
// A global must be where am1 has it.
static void
placeStatements(Program *pP)
{
int at[BANKS] = { FIRSTFREE };
Name *nameP;
Stmt *stmtP;
Value value;
int i;

    for( i = 0; i < pP->nStmts; ++i )
    {
        stmtP = &pP->stmtsP[i];
        stmtP->at = at[stmtP->bank];
        switch( stmtP->kind )
        {
            case STMT_LABEL:
                nameP = nameAt(pP, stmtP, stmtP->textP);
                stmtP->nameP = nameP;
                if( nameP->placed || (nameP->global && (nameP->at != stmtP->at)) )
                {
                    stmtFail(pP, stmtP, poolPrint(pP->toolP,
                        "a label at %o, where am1 has it elsewhere", (unsigned)stmtP->at));
                }
                nameP->at = stmtP->at;
                nameP->placed = true;
                break;

            case STMT_ORG:
                value = evaluate(pP, stmtP, stmtP->exprP, true, NULL);
                stmtP->to = (int)(value & BANKMASK);
                at[stmtP->bank] = stmtP->to;
                break;

            case STMT_TABLE:
                value = evaluate(pP, stmtP, stmtP->exprP, true, NULL);
                if( value > BANKWORDS )
                {
                    stmtFail(pP, stmtP, "a table longer than a bank");
                }
                stmtP->length = (int)value;
                break;

            case STMT_WORD:
                stmtP->length = 1;
                break;

            case STMT_POOL:
                poolAdd(pP, stmtP);
                break;

            case STMT_ASCII:
            case STMT_SCOPE:
            case STMT_ENDSCOPE:
                break;
        }
        at[stmtP->bank] += stmtP->length;
        if( at[stmtP->bank] > BANKWORDS )
        {
            stmtFail(pP, stmtP, "past the end of its bank");
        }
    }
    for( i = 0; i < pP->nNames; ++i )
    {
        nameP = pP->namesP[i];
        if( !nameP->placed )
        {
            toolFail(pP->toolP, "%s of %s %o is no label of the source", nameP->nameP,
                (nameP->global ? "bank":"scope"), (unsigned)nameP->owner);
        }
    }
}

// Returns true when a word differs from am1's only by a literal am1 has twice, at the address am1
// uses here.
static bool
literalTwice(const Program *pP, const Stmt *stmtP, Value word, Value am1Word)
{
Value address;

    if( stmtP->nLits != 1 )
    {
        return(false);
    }
    address = (((am1Word - word) + stmtP->litAt) & BANKMASK);
    address |= ((Value)stmtP->bank << BANKSHIFT);
    return(pP->isPoolP[address] && (pP->wordsP[address] == stmtP->litValue));
}

// Evaluates every word and compares it with am1's.
// A word that differs, or a word of am1's that no statement gives, ends the program.
static void
checkWords(Program *pP)
{
bool *coveredP;
Stmt *stmtP;
Value word;
Value am1Word;
int address;
int bad;
int i;
int j;

    coveredP = poolGet(pP->toolP, (CORETOP * sizeof(*coveredP)));
    bad = 0;
    for( i = 0; i < pP->nStmts; ++i )
    {
        stmtP = &pP->stmtsP[i];
        if( (stmtP->kind == STMT_WORD) || ((stmtP->kind == STMT_TABLE) && stmtP->fillP) )
        {
            stmtP->value = evaluate(pP, stmtP,
                ((stmtP->kind == STMT_WORD) ? stmtP->exprP:stmtP->fillP), false, stmtP);
        }
        else if( stmtP->kind != STMT_ASCII )
        {
            continue;
        }
        for( j = 0; j < stmtP->length; ++j )
        {
            address = ((stmtP->bank << BANKSHIFT) + stmtP->at + j);
            word = (stmtP->asciiP ? stmtP->asciiP[j]:stmtP->value);
            am1Word = pP->wordsP[address];
            coveredP[address] = true;
            if( pP->haveP[address] && ((word == am1Word)
                || literalTwice(pP, stmtP, word, am1Word)) )
            {
                continue;
            }
            if( ++bad <= SHOWNWORDS )
            {
                fprintf(stderr, "%s: %s: read as %06o, and am1 has %s at %06o\n",
                    stmtOrigin(pP, stmtP), stmtP->textP, (unsigned)word, (pP->haveP[address]
                    ? poolPrint(pP->toolP, "%06o", (unsigned)am1Word):"nothing"),
                    (unsigned)address);
            }
        }
    }
    for( address = 0; address < CORETOP; ++address )
    {
        if( pP->haveP[address] && !coveredP[address] && !pP->isPoolP[address]
            && (++bad <= SHOWNWORDS) )
        {
            fprintf(stderr, "am1's word at %06o is in no statement\n", (unsigned)address);
        }
    }
    if( bad )
    {
        toolFail(pP->toolP, "%d words are not am1's", bad);
    }
}

// Reads a program from am1's files, basePathP with .cpp, .sym, .map and .dmp after it.
// mnemonicsP holds am1's permanent symbols in upper case, and must last as long as the program.
Program *
programRead(Tool *toolP, const char *basePathP, const Names *mnemonicsP)
{
Program *pP;
int i;

    pP = poolGet(toolP, sizeof(*pP));
    pP->toolP = toolP;
    pP->mnemonicsP = mnemonicsP;
    pP->wordsP = poolGet(toolP, (CORETOP * sizeof(*pP->wordsP)));
    pP->haveP = poolGet(toolP, (CORETOP * sizeof(*pP->haveP)));
    pP->isPoolP = poolGet(toolP, (CORETOP * sizeof(*pP->isPoolP)));
    scopeAdd(pP, NOSCOPE);
    readWords(pP, poolPrint(toolP, "%s.dmp", basePathP));
    readPoolMap(pP, poolPrint(toolP, "%s.map", basePathP));
    readSymbols(pP, poolPrint(toolP, "%s.sym", basePathP));
    readSource(pP, poolPrint(toolP, "%s.cpp", basePathP));
    for( i = 0; i < pP->nStmts; ++i )
    {
        resolveNames(pP, &pP->stmtsP[i], pP->stmtsP[i].exprP);
        resolveNames(pP, &pP->stmtsP[i], pP->stmtsP[i].fillP);
    }
    placeStatements(pP);
    checkWords(pP);
    return(pP);
}
