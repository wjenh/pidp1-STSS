"""pass66 assembles 3dworld.txt, the 1966 Stanford flight simulator, on the host.

    python3 pass66.py 3dworld.txt

writes 3dworld.am1, the program's words as an am1 source file, and 3dworld.lst, the listing.
am1 makes the tape from 3dworld.am1.
The listing has the address, word, source line and statement of every word.
A statement a macro produced shows the line of the macro's call.
A variable, which has no word until the program runs, shows dots for its word.

pass66 is not a general PASS.
It knows the parts of the language that 3dworld uses, and its rules for macros, repeat, array and
integer are worked out from the way 3dworld uses them, because no manual describes them.
It exits 1, and writes nothing, when the source has an error.
"""

import sys

MASK = 0o777777
SIGN = 0o400000
BANK_TOP = 0o7717               # variables and literals fill core downward from here

# The PDP-1 instructions. A name here cannot be defined by the source.
INSTRUCTIONS = """
I=010000 AND=020000 IOR=040000 XOR=060000 XCT=100000 LCH=120000 DCH=140000 CAL=160000 JDA=170000
LAC=200000 LIO=220000 DAC=240000 DAP=260000 DIP=300000 DIO=320000 DZM=340000 ADD=400000 SUB=420000
IDX=440000 ISP=460000 SAD=500000 SAS=520000 MUL=540000 DIV=560000 JMP=600000 JSP=620000 LAW=700000
SKP=640000 SZF=640000 SZS=640000 SZA=640100 SPA=640200 SMA=640400 SZO=641000 SPI=642000 SNI=644000
RAL=661000 RIL=662000 RCL=663000 SAL=665000 SIL=666000 SCL=667000
RAR=671000 RIR=672000 RCR=673000 SAR=675000 SIR=676000 SCR=677000 IOT=720000
OPR=760000 NOP=760000 CLF=760000 STF=760010 LIA=760020 LAI=760040 SWP=760060 CLA=760200 LAP=760300
HLT=760400 CMA=761000 LAT=762200 CLI=764000 CMI=770000
"""
PERMANENT = {}
for item in INSTRUCTIONS.split():
    name, value = item.split("=")
    PERMANENT[name] = int(value, 8)

LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ·αδεπλ"
DIGITS = "0123456789"
RADIX = {"$O": 8, "$D": 10, "$B": 2}
STATEMENT_ENDS = ("\n", ";", ",")

# The kinds of token.
WORD, STRING, END, OTHER = "word", "string", "end", "other"


class Token:
    def __init__(self, kind, text, line):
        self.kind, self.text, self.line = kind, text, line


class Symbol:
    def __init__(self, name):
        self.name = name
        self.value = None
        self.macro = None               # (parameter names, body tokens)
        self.is_global = False          # passed to the enclosing block at END
        self.is_outer = False           # named by GLOBAL, so it belongs to an enclosing block
        self.uses = []                  # (address, sign, line) of each word waiting for the value
        self.line = 0


class Block:
    def __init__(self, parent):
        self.parent, self.symbols = parent, {}


def upper(text):
    # Upper case for the Latin letters only. The Greek letters have one case.
    return "".join(c.upper() if c.isascii() else c for c in text)


def philco(c):
    # The Philco console's 6-bit code for a character, as a string in the source gives it.
    if c in DIGITS:
        return 0o10 + int(c)
    if c.isascii() and c.isalpha():
        return 0o22 + ord(c.lower()) - ord("a")
    return {" ": 0, "-": 0o62, "+": 0o65, ",": 0o67, "·": 0o75}[c]


# -- one's complement arithmetic -------------------------------------------------------------

def negate(a):
    return a ^ MASK


def add(a, b):
    total = a + b
    if total > MASK:
        total = (total & MASK) + 1
    if total == MASK and not (a == MASK and b == MASK):
        return 0
    return total


def to_int(a):
    return -(a ^ MASK) if a & SIGN else a


def to_word(n):
    return negate(-n) if n < 0 else n


# -- the source as tokens --------------------------------------------------------------------

def tokenize(text):
    # A comment gives no token: < to the end of the line, or COMMENT to its semicolon.
    tokens, i, line = [], 0, 1
    fresh = True                        # at the start of a statement, where COMMENT counts
    while i < len(text):
        c = text[i]
        if c == "\n":
            tokens.append(Token(END, "\n", line))
            i, line, fresh = i + 1, line + 1, True
            if text.startswith("----- page ", i):
                i = text.index("\n", i)
        elif c in " \t":
            i += 1
        elif c == "<":
            i = text.index("\n", i)
        elif c == '"':
            tokens.append(Token(STRING, text[i + 1:i + 4], line))
            i, fresh = i + 4, False
        elif upper(c) in LETTERS or c in DIGITS or upper(text[i:i + 2]) in RADIX:
            j = i + 1
            while upper(text[j]) in LETTERS or text[j] in DIGITS:
                j += 1
            word = upper(text[i:j])
            if word == "COMMENT" and fresh:
                j = text.index(";", j) + 1
                line += text.count("\n", i, j)
                tokens.append(Token(END, ";", line))
            else:
                tokens.append(Token(WORD, word, line))
                fresh = word in ("BEGIN", "END")
            i = j
        else:
            tokens.append(Token(END if c in STATEMENT_ENDS else OTHER, c, line))
            i, fresh = i + 1, c in ";:≤‘"
    return tokens


class Assembler:
    def __init__(self, tokens):
        self.inputs = [[tokens, 0]]     # the source, and over it each macro or repeat being read
        self.block = None
        self.location = 0
        self.storage = BANK_TOP         # the next word for a variable or a literal
        self.core = {}
        self.listing = {}               # address: (line, text)
        self.literals = {}
        self.line = 0
        self.errors = []
        self.done = False

    def error(self, message):
        self.errors.append("line %d: %s" % (self.line, message))

    # -- reading tokens --

    def next(self):
        while self.inputs:
            tokens, at = self.inputs[-1]
            if at < len(tokens):
                self.inputs[-1][1] += 1
                return tokens[at]
            if len(self.inputs) == 1:
                return None
            self.inputs.pop()

    def peek(self):
        token = self.next()
        if token:
            self.inputs[-1][1] -= 1
        return token

    def next_is(self, text):
        token = self.peek()
        return token is not None and token.text == text

    def quoted(self, opening, closing):
        # The tokens up to the closing mark, whose opening mark has been read.
        depth, body = 1, []
        while True:
            token = self.next()
            if token is None:
                self.error("no closing " + closing)
                return body
            depth += (token.text == opening) - (token.text == closing)
            if depth == 0:
                return body
            body.append(token)

    # -- symbols --

    def symbol(self, word):
        # The symbol of that name in this block, or in the enclosing block GLOBAL gives it to.
        # A name counts to six characters.
        block, name = self.block, word[:6]
        while True:
            symbol = block.symbols.setdefault(name, Symbol(name))
            if not (symbol.is_outer and block.parent):
                return symbol
            block = block.parent

    def find(self, word, what):
        # The nearest symbol, from this block outward, that has a value or a macro.
        block = self.block
        while block:
            symbol = block.symbols.get(word[:6])
            if symbol:
                if getattr(symbol, what) is not None:
                    return symbol
                if what == "macro" and symbol.value is not None:
                    return None
            block = block.parent
        return None

    @staticmethod
    def is_name(word):
        return word[0] != "$" and any(c in LETTERS for c in word[:6])

    def define(self, word, value, is_global=False, once=False):
        if word in PERMANENT:
            self.error("%s is an instruction" % word)
            return
        symbol = self.symbol(word)
        if once and symbol.value is not None:
            self.error("%s is defined twice, first on line %d" % (word, symbol.line))
        symbol.value, symbol.macro, symbol.line = value, None, self.line
        symbol.is_global |= is_global

    # -- words of core --

    def put(self, address, value, text):
        # value is (number, [(symbol, sign)]), the symbols not defined yet.
        if address in self.core:
            self.error("%o is assembled twice" % address)
        self.core[address] = value[0]
        self.listing[address] = (self.line, text)
        for symbol, sign in value[1]:
            symbol.uses.append((address, sign, self.line))

    def variable(self, size, name):
        self.storage -= size
        first = self.storage + 1
        for address in range(first, first + size):
            self.listing[address] = (self.line, "variable " + name)
        return first

    def literal(self, value):
        # A literal given twice has one word.
        key = (value[0], tuple((id(symbol), sign) for symbol, sign in value[1]))
        if key not in self.literals:
            self.literals[key] = self.storage
            self.storage -= 1
            self.put(self.literals[key], value, "literal")
        return self.literals[key]

    # -- expressions --

    def known(self, value):
        # The number of a value that has to be known now.
        number, symbols = value
        for symbol, sign in symbols:
            found = self.find(symbol.name, "value")
            if found is None:
                self.error("%s has no value yet" % symbol.name)
                continue
            number = add(number, found.value if sign > 0 else negate(found.value))
        return number

    def evaluate(self, tokens):
        at = 0

        def text():
            return tokens[at].text if at < len(tokens) and tokens[at].kind != STRING else None

        def take():
            nonlocal at
            if at == len(tokens):
                self.error("the expression is not finished")
                return Token(WORD, "0", self.line)
            at += 1
            return tokens[at - 1]

        def number(digits, radix):
            try:
                return int(digits, radix) & MASK, []
            except ValueError:
                self.error("bad number " + digits)
                return 0, []

        def primary():
            token = take()
            word = token.text
            if token.kind == STRING:
                a, b, c = (philco(x) for x in word)
                return a << 12 | b << 6 | c, []
            if word == "(":
                value = logical()
                if take().text != ")":
                    self.error("no )")
                return value
            if word == "[":
                value = logical()
                if text() == "]":
                    take()
                return self.literal(value), []
            if word == "∃":
                is_global = text() == "↑"
                if is_global:
                    take()
                name = take().text
                symbol = self.symbol(name)
                if symbol.value is None:
                    symbol.value, symbol.line = self.variable(1, name), self.line
                symbol.is_global |= is_global
                return symbol.value, []
            if word == "·":
                return self.location, []
            if token.kind == WORD:
                if word[0] == "$":
                    return number(word[2:] or take().text, RADIX[word[:2]])
                if not self.is_name(word):
                    return number(word, 8)
                if word in PERMANENT:
                    return PERMANENT[word], []
                symbol = self.symbol(word)
                return (0, [(symbol, 1)]) if symbol.value is None else (symbol.value, [])
            self.error("%s is not expected here" % word)
            return 0, []

        def minus(value):
            return negate(value[0]), [(symbol, -sign) for symbol, sign in value[1]]

        def unary():
            if text() == "-":
                take()
                value = minus(unary())
                return (0, value[1]) if value[1] and value[0] == MASK else value
            return primary()

        def product():
            value = unary()
            while text() in ("×", "/"):
                operator = take().text
                a, b = to_int(self.known(value)), to_int(self.known(unary()))
                if operator == "×":
                    size = abs(a * b) & ~SIGN & MASK
                elif b == 0:
                    self.error("division by 0")
                    size = 0
                else:
                    size = abs(a) // abs(b)
                value = to_word(size if (a < 0) == (b < 0) else -size), []
            return value

        def total():
            # Two terms with nothing between them are added.
            value = product()
            while at < len(tokens):
                if text() in ("+", "-"):
                    term = minus(product()) if take().text == "-" else product()
                elif tokens[at].kind in (WORD, STRING) or text() in ("(", "[", "∃"):
                    term = product()
                else:
                    break
                value = add(value[0], term[0]), value[1] + term[1]
            return value

        def logical():
            value = total()
            while text() in ("∨", "∧"):
                operator = take().text
                a, b = self.known(value), self.known(total())
                value = (a | b if operator == "∨" else a & b), []
            return value

        value = logical()
        if at < len(tokens):
            self.error("%s is not expected here" % tokens[at].text)
        return value

    # -- macros --

    def expand(self, macro):
        # Reads a call's arguments, puts them in the body, and has the body read next.
        parameters, body = macro
        arguments, depth = [[]], 0
        while True:
            token = self.next()
            if token is None:
                self.error("no closing }")
                return
            if token.text == "}" and depth == 0:
                break
            depth += (token.text == "{") - (token.text == "}")
            if token.text == "," and depth == 0:
                arguments.append([])
            else:
                arguments[-1].append(token)
        if len(arguments) != len(parameters):
            self.error("the macro takes %d arguments" % len(parameters))
        given = dict(zip(parameters, arguments))
        result = []
        for token in body:
            for part in given.get(token.text, [token]) if token.kind == WORD else [token]:
                text = part.text
                if len(result) > 1 and result[-1].text == "&":
                    result.pop()
                    text = result.pop().text + text
                    result.append(Token(WORD, text, self.line))
                else:
                    result.append(Token(part.kind, text, self.line))
        self.inputs.append([result, 0])

    def gather(self):
        # The rest of the statement, its macro calls expanded.
        tokens = []
        while True:
            token = self.next()
            if token is None or token.kind == END:
                return tokens
            if token.kind == WORD and self.next_is("{"):
                found = self.find(token.text, "macro")
                if found:
                    self.next()
                    self.expand(found.macro)
                    continue
                self.error("%s is not a macro" % token.text)
            tokens.append(token)

    # -- statements --

    def assign(self, word, operator, is_global):
        if operator == "←" and self.peek().text in ("{", "≤"):
            parameters = []
            if self.next().text == "{":
                parameters = [t.text for t in self.quoted("{", "}") if t.text != ","]
                while self.next().text == "\n":
                    pass
            symbol = self.symbol(word)
            symbol.macro, symbol.value = (parameters, self.quoted("≤", "≥")), None
            symbol.line = self.line
        else:
            self.define(word, self.known(self.evaluate(self.gather())), is_global)

    def repeat(self):
        count = []
        while self.peek().kind != END:
            count.append(self.next())
        self.next()
        times = self.known(self.evaluate(count))
        if self.next_is("‘"):
            self.next()
            body = self.quoted("‘", "'")
        else:
            body = []
            while not self.next_is("\n"):
                body.append(self.next())
        end = Token(END, "\n", self.line)
        self.inputs.append([([end] + body) * times + [end], 0])

    def declare(self, what):
        # INTEGER and ARRAY give each name its words. GLOBAL gives a name to an outer block.
        tokens = []
        while self.peek() and self.peek().text not in ("\n", ";"):
            tokens.append(self.next())
        if what == "SYMSET":            # the size of PASS's symbol table, which nothing here needs
            return
        size = 1
        for i, token in enumerate(tokens):
            if token.text == "(":
                size = self.known(self.evaluate(tokens[i + 1:-1]))
                tokens = tokens[:i]
                break
        is_global = False
        for token in tokens:
            if token.text == "↑":
                is_global = True
            elif token.text != ",":
                if what == "GLOBAL":
                    self.block.symbols.setdefault(token.text[:6], Symbol(token.text[:6])) \
                        .is_outer = True
                else:
                    self.define(token.text, self.variable(size, token.text), is_global, True)
                is_global = False

    def end_block(self):
        # Fills in the words that waited for this block's symbols, and passes the rest outward.
        block = self.block
        self.block = block.parent
        for symbol in block.symbols.values():
            if symbol.is_outer:
                continue
            if symbol.value is not None:
                for address, sign, _line in symbol.uses:
                    self.core[address] = add(self.core[address], symbol.value if sign > 0
                                             else negate(symbol.value))
                if symbol.is_global and self.block:
                    outer = self.symbol(symbol.name)
                    if outer.value not in (None, symbol.value):
                        self.error("%s is defined twice" % symbol.name)
                    outer.value, outer.line = symbol.value, symbol.line
            elif symbol.uses and self.block:
                self.symbol(symbol.name).uses += symbol.uses
            else:
                for _address, _sign, line in symbol.uses:
                    self.errors.append("line %d: %s is not defined" % (line, symbol.name))
        self.done = self.block is None

    def statement(self):
        token = self.next()
        if token is None:
            self.error("the last END is missing")
            self.done = True
            return
        self.line, word = token.line, token.text
        if token.kind == END:
            return
        if word == "BEGIN":
            self.block = Block(self.block)
        elif word == "END":
            self.end_block()
        elif word in ("INTEGER", "ARRAY", "GLOBAL", "SYMSET"):
            self.declare(word)
        elif word == "REPEAT":
            self.repeat()
        elif word == "ORG":
            self.location = self.known(self.evaluate(self.gather()))
        else:
            is_global = word == "↑"
            if is_global:
                token = self.next()
                word = token.text
            if token.kind == WORD and self.next_is(":"):
                self.next()
                self.define(word, self.location, is_global, True)
                return
            if token.kind == WORD and (self.next_is("=") or self.next_is("←")):
                self.assign(word, self.next().text, is_global)
                return
            if token.kind == WORD and self.next_is("{"):
                found = self.find(word, "macro")
                if found:
                    self.next()
                    self.expand(found.macro)
                    return
            self.inputs[-1][1] -= 1
            tokens = self.gather()
            if tokens:
                text = " ".join('"' + t.text if t.kind == STRING else t.text for t in tokens)
                self.put(self.location, self.evaluate(tokens), text)
                self.location += 1

    def run(self):
        while not self.done:
            self.statement()


def main():
    if len(sys.argv) != 2 or not sys.argv[1].endswith(".txt"):
        sys.exit("usage: python3 pass66.py 3dworld.txt")
    source = sys.argv[1]
    base = source[:-len(".txt")]
    with open(source, encoding="utf-8") as f:
        assembler = Assembler(tokenize(f.read()))
    assembler.run()
    if assembler.errors:
        sys.exit("\n".join(assembler.errors))
    core, listing = assembler.core, assembler.listing
    with open(base + ".am1", "w", encoding="utf-8", newline="\n") as f:
        f.write("3dworld, made from %s by pass66.py\n" % source.replace("\\", "/").split("/")[-1])
        last = None
        for address in sorted(listing):
            if last is None or address != last + 1:
                f.write("%o/\n" % address)
            f.write("%06o\n" % core.get(address, 0))
            last = address
        f.write("start 0\n")
    with open(base + ".lst", "w", encoding="utf-8", newline="\n") as f:
        for address in sorted(listing):
            word = "%06o" % core[address] if address in core else "......"
            f.write("%04o %s  %4d  %s\n" % (address, word, *listing[address]))
    print("%d words, no errors" % len(core))


if __name__ == "__main__":
    main()
