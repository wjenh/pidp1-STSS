/*
 * passmodel is what passtape, tv2pass and am1pass share.
 * It holds a model of PASS, Zeus's assembler, and the readers of the values the am1 sources define.
 * zeuspass.am1's header describes PASS's language.
 *
 * Every string and list is allocated on the Tool and freed together by toolDone.
 * A failure prints a message and ends the program with status 1.
 *
 * Revision history:
 *
 * 24-Dec-2026 Claude initial version
 * 25-Dec-2026 Claude the readers of PASS's names and am1's symbols moved here from tv2pass.c
 * 26-Dec-2026 Claude the comments cleaned for release
 * 27-Dec-2026 Claude and, or, variables, arrays and macros' names, each statement a separate
 *             call, and the errors for a missing operand, a division by 0 and a bad SETTOP
 *
 */
#ifndef PASSMODEL_H
#define PASSMODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WORDMASK 0777777
#define BLOCKTOP 07717                  // the last word of a binary's block, zeusdisk.h's ZDBTOP
#define BLOCKWORDS (BLOCKTOP + 1)
#define PASSLINEMAX 120                 // a text line's characters at most, zeusdisk.h's ZTLMX
#define PASSNAMEMAX 6                   // the characters of a name that count
#define PASSNAMESMIN 150                // PASS has more permanent names than this

// The model's tokens for PASS's characters that ASCII lacks.
// No ASCII text has them.
#define TOKENAND "\001"
#define TOKENOR "\002"
#define TOKENVAR "\003"                 // there exists, before the name of a variable
#define TOKENUPVAR "\004"               // the same, before one that is seen outside its block

typedef int64_t Value;

typedef struct PoolBlock PoolBlock;

// The running program, its name for messages and all its storage.
typedef struct
{
    const char *programP;
    PoolBlock *blocksP;
} Tool;

// A string that grows.
// textP is NULL while it is empty.
typedef struct
{
    char *textP;
    size_t length;
    size_t max;
} Text;

typedef struct
{
    const char **itemsP;
    int count;
    int max;
} Strings;

typedef struct
{
    const char *nameP;
    const char *textP;
} Define;

typedef struct
{
    Define *itemsP;
    int count;
    int max;
} Defines;

typedef struct
{
    const char *nameP;
    Value value;
} NameValue;

typedef struct
{
    NameValue *itemsP;
    int count;
    int max;
} Names;

// An entry of PASS's tables in the am1 sources, words and a value with the name as its comment.
typedef struct
{
    const char *valueP;                 // a number, or a call's name in zeus.ah
    const char *nameP;                  // the comment's first word, in upper case
    int words;                          // the entry's words, the value among them
    bool alone;                         // nothing follows the name
} PassEntry;

// A forward reference's place in the program, waiting for its symbol's value.
typedef struct Ref
{
    int loc;
    int sign;
    struct Ref *nextP;
} Ref;

typedef struct
{
    const char *nameP;
    bool defined;
    bool global;                        // defined with ^, or for an enclosing block
    bool declared;                      // named by GLOBAL
    Value value;
    int level;
    Ref *refsP;
    const void *macroP;                 // the caller's, when the name is a macro's, else NULL
} Symbol;

typedef struct
{
    int line;                           // the model's line at the error, or 0 when it has none
    const char *codeP;                  // memo 39's code, three letters
    const char *nameP;
} ModelError;

typedef struct
{
    Value value;
    int loc;
} Literal;

// PASS's symbol table, references and storage over a text, its words and the counts of its work.
typedef struct
{
    Tool *toolP;
    const Names *permP;
    Symbol **tableP;                    // the open blocks' symbols, the innermost block's last
    int nTable;
    int maxTable;
    int *startsP;                       // where each open block's symbols begin in the table
    int nStarts;
    int maxStarts;
    int level;
    Value dot;                          // the location
    Value storage;                      // the storage pointer, where the next literal goes
    int line;                           // the statement's place, a number of the caller's
    bool have[BLOCKWORDS];
    Value words[BLOCKWORDS];
    Value fixes[BLOCKWORDS];            // the sum of the forward references' values
    bool isFixed[BLOCKWORDS];           // set when fixes has a value, since a sum may be 0
    bool isLiteral[BLOCKWORDS];
    int nWordLits[BLOCKWORDS];          // the literals whose addresses a word holds
    Value wordLit[BLOCKWORDS];          // and the first of them
    Value literalLow;                   // the lowest literal, or BLOCKWORDS when there is none
    Literal *poolP;                     // the literals an equal one shares
    int nPool;
    int maxPool;
    Value *lineLitsP;                   // the literals met in the statement so far
    int nLineLits;
    int maxLineLits;
    ModelError *errorsP;
    int nErrors;
    int maxErrors;

    int refs;                           // the references waiting now
    int peakWords;                      // the symbol table's most words, and what it held then
    int peakSymbols;
    int peakRefs;
    int peakLine;
    int maxLevel;
    int lookPerm;                       // names looked up, by what was found
    int lookHere;
    int lookNew;
    int lookForward;
    int lookDefine;
    int lookGlobal;
    int litSites;
    int litKnown;
    int litPooled;
    int fixups;
    int imageRecord;                    // the image's record in core, or -1 before the first
    int swaps;
} Model;

void toolFail(Tool *toolP, const char *formatP, ...) __attribute__((noreturn, format(printf, 2, 3)));
void toolDone(Tool *toolP);
void *poolGet(Tool *toolP, size_t size);
char *poolString(Tool *toolP, const char *textP, size_t length);
char *poolPrint(Tool *toolP, const char *formatP, ...) __attribute__((format(printf, 2, 3)));
void *poolGrow(Tool *toolP, void *itemsP, int count, int *maxP, size_t itemSize);

void textAdd(Tool *toolP, Text *textP, const char *addP, size_t length);
void stringsAdd(Tool *toolP, Strings *listP, const char *itemP);
bool stringsHave(const Strings *listP, const char *itemP);
bool namesGet(const Names *namesP, const char *nameP, Value *valueP);
void namesSet(Tool *toolP, Names *namesP, const char *nameP, Value value, bool replace);
const char *defineGet(const Defines *definesP, const char *nameP);
void defineSet(Tool *toolP, Defines *definesP, const char *nameP, const char *textP);

bool isBlank(char c);
bool isWordChar(char c);
bool isPassKeyword(const char *nameP);
const char *skipBlanks(const char *atP);
const char *skipWord(const char *atP);
char *upperString(Tool *toolP, const char *textP, size_t length);
char *trimmed(Tool *toolP, const char *textP, size_t length);
char *readFile(Tool *toolP, const char *pathP, size_t *lengthP);
char *nextLine(char **cursorPP);
bool octalValue(const char *textP, Value *valueP);

void readDefines(Tool *toolP, const char *srcDirP, const char *nameP, Defines *definesP);
Value evalAm1(Tool *toolP, const char *textP, const Defines *definesP);
bool scanPassCall(Tool *toolP, const char *lineP, PassEntry *entryP);
bool scanPassEntry(Tool *toolP, const char *lineP, PassEntry *entryP);
void readPassNames(Tool *toolP, const char *srcDirP, Strings *permanentsP, Defines *callsP);
void readCallValues(Tool *toolP, const Defines *callsP, const Defines *headerP, Names *valuesP);
void readMnemonics(Tool *toolP, const char *srcDirP, Names *valuesP);
void lexPass(Tool *toolP, const char *textP, size_t length, Strings *tokensP);

Value onesAdd(Value a, Value b);
Model *modelNew(Tool *toolP, const Names *permP);
void modelRun(Model *mP, const Strings *linesP);

// A text's statements one at a time.
// An expression is a list of tokens, its numbers in octal.
void modelLabel(Model *mP, const char *nameP, bool up);
void modelBegin(Model *mP);
void modelEnd(Model *mP);
void modelGlobal(Model *mP, const char *nameP);
Value modelKnown(Model *mP, const Strings *tokensP);
void modelOrg(Model *mP, const Strings *tokensP);
void modelSettop(Model *mP, const Strings *tokensP);
void modelAssign(Model *mP, const char *nameP, bool up, const Strings *tokensP);
void modelStorage(Model *mP, const char *nameP, bool up, Value words);
void modelWord(Model *mP, const Strings *tokensP);
void modelMacro(Model *mP, const char *nameP, const void *macroP);
const void *modelFindMacro(const Model *mP, const char *nameP);
void modelFinish(Model *mP);

#endif
