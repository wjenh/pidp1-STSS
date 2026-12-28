/*
 * am1source reads an am1 program back from what am1 wrote for it, for am1pass to convert.
 *
 * It takes the preprocessed source, base.cpp, so every include, macro and condition is done.
 * It places each statement and evaluates it, by the symbols in base.sym and the literal pools in
 * base.map, and compares every word with am1's word in base.dmp.
 * A program that comes out otherwise than am1 made it is refused.
 *
 * Everything is allocated on the Tool, as passmodel.h describes.
 *
 * Revision history:
 *
 * 25-Dec-2026 Claude initial version
 * 26-Dec-2026 Claude the comments cleaned for release
 *
 */
#ifndef AM1SOURCE_H
#define AM1SOURCE_H

#include "passmodel.h"

#define BANKSHIFT 12
#define BANKWORDS 010000
#define BANKMASK (BANKWORDS - 1)        // an address within its bank
#define BANKS 020
#define CORETOP (BANKS * BANKWORDS)
#define MINUSZERO WORDMASK
#define NOSCOPE 0                       // outside every local scope

typedef enum
{
    EXPR_NUMBER,
    EXPR_MNEMONIC,                      // one of am1's permanent symbols, with its value
    EXPR_NAME,
    EXPR_DOT,
    EXPR_BANKED,                        // a term that is not a name, moved to a bank
    EXPR_OR,                            // terms with only blanks between them
    EXPR_BINARY,
    EXPR_NEGATE,
    EXPR_NOT,
    EXPR_LITERAL
} ExprKind;

// A label, or a symbol am1 knows from outside the source.
typedef struct
{
    const char *nameP;
    bool global;
    int owner;                          // a global's bank, or a local's scope
    int number;                         // its place in the program's list
    bool placed;
    Value at;                           // its address in its bank
} Name;

typedef struct Expr
{
    ExprKind kind;
    Value value;                        // a number's or a mnemonic's
    const char *spellingP;              // a name's or a mnemonic's
    char op;                            // a binary's operator, < and > the shifts
    bool banked;                        // a name written with its bank
    int bank;                           // the bank of a banked name or term
    Name *nameP;
    struct Expr *leftP;                 // an operand, or the first term of an EXPR_OR
    struct Expr *rightP;
    struct Expr *nextP;                 // the next term of the EXPR_OR this is in
} Expr;

typedef enum
{
    STMT_WORD,
    STMT_LABEL,
    STMT_ORG,
    STMT_TABLE,
    STMT_ASCII,
    STMT_SCOPE,                         // local
    STMT_ENDSCOPE,                      // endlocal
    STMT_POOL                           // constants, or the program's end
} StmtKind;

typedef struct
{
    StmtKind kind;
    int number;                         // its place in the program's list
    int bank;
    int scope;                          // the local scope it is in
    const char *fileP;
    int line;
    const char *textP;
    Expr *exprP;                        // a word, an address or a table's count
    Expr *fillP;                        // a table's word, or NULL
    Name *nameP;                        // a label's
    int otherScope;                     // the scope that begins or ends
    Value *asciiP;                      // the words of a string, length of them
    int at;                             // its address in its bank
    int length;                         // the words it takes
    int to;                             // where an STMT_ORG goes
    Value value;                        // its word's
    int nLits;                          // the literals its word holds, and the last of them
    Value litValue;
    Value litAt;
} Stmt;

// A literal pool am1 placed.
typedef struct
{
    int bank;
    int stmt;                           // the statement it stands at
    int at;
    int length;
} Pool;

typedef struct
{
    int parent;
    Strings names;                      // the names declared in it
} Scope;

typedef struct
{
    Tool *toolP;
    const Names *mnemonicsP;
    Stmt *stmtsP;
    int nStmts;
    int maxStmts;
    Scope *scopesP;                     // the first is NOSCOPE
    int nScopes;
    int maxScopes;
    Name **namesP;
    int nNames;
    int maxNames;
    Pool *poolsP;
    int nPools;
    int maxPools;
    Value *wordsP;                      // am1's words, by address with the bank
    bool *haveP;                        // the addresses am1 gave a word
    bool *isPoolP;                      // and those that are literals
} Program;

Program *programRead(Tool *toolP, const char *basePathP, const Names *mnemonicsP);
Value addWords(Value a, Value b);
Value binaryWord(Tool *toolP, char op, Value a, Value b);
Value exprValue(const Program *pP, const Stmt *stmtP, const Expr *exprP);
int poolAfter(const Program *pP, const Stmt *stmtP);
bool scopeInside(const Program *pP, int scope, int outer);
const char *stmtOrigin(const Program *pP, const Stmt *stmtP);

#endif
