#include "tree_sitter/alloc.h"
#include "tree_sitter/parser.h"

#include <string.h>
#include <wctype.h>

enum TokenType {
    NEWLINE,
    RANGE,
    OPEN_RANGE,
    COLUMN_NAME,
    LITERAL_STRING,
    F_STRING_START,
    S_STRING_START,
    STRING_CONTENT,
    STRING_END,
    INTERPOLATION_START,
    DATE,
    TIME,
    TIMESTAMP,
    ERROR_SENTINEL,
};

// The delimiter of the f-string or s-string being read.
typedef struct {
    uint8_t quote;
    uint8_t count;
} Scanner;

// The longest run of quotes that delimits a string.
#define MAX_QUOTES 255
// The most characters or escapes of a string that one token takes during error recovery.
#define RECOVERY_CHUNK 256
// Longer than every word the scanner looks for.
#define WORD_SIZE 12

// Transform names, which are column names where no argument follows.
static const char *const TRANSFORMS[] = {"from",   "from_text", "derive", "filter", "select",
                                         "aggregate", "group",  "sort",   "take",   "window",
                                         "join",   "append",    "remove", "intersect", "loop"};
// Reserved words that are names where `.`, `==` or `!=` touches them, as the compiler's keywords end only at a blank,
// a closing bracket, `,`, `>` or `..`. `true` and `false` are literals.
static const char *const RESERVED[] = {"case",   "enum",   "func", "import", "internal", "into",
                                       "let",    "module", "null", "prql",   "type"};
// Words that start a statement, even on the line of the previous one.
static const char *const DECLARATIONS[] = {"let", "module", "type", "enum", "import"};

void *tree_sitter_prql_external_scanner_create(void) { return ts_calloc(1, sizeof(Scanner)); }

void tree_sitter_prql_external_scanner_destroy(void *payload) { ts_free(payload); }

unsigned tree_sitter_prql_external_scanner_serialize(void *payload, char *buffer) {
    Scanner *scanner = payload;
    buffer[0] = (char)scanner->quote;
    buffer[1] = (char)scanner->count;
    return 2;
}

void tree_sitter_prql_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {
    Scanner *scanner = payload;
    scanner->quote = length == 2 ? (uint8_t)buffer[0] : 0;
    scanner->count = length == 2 ? (uint8_t)buffer[1] : 0;
}

static void advance(TSLexer *lexer) { lexer->advance(lexer, false); }

static bool is_digit(int32_t c) { return c >= '0' && c <= '9'; }

static bool is_blank(int32_t c) { return c == ' ' || c == '\t' || c == '\r' || c == 0xFEFF; }

static bool emit(TSLexer *lexer, enum TokenType token) {
    lexer->result_symbol = token;
    return true;
}

// A newline ends a call, unless the next line continues it: it closes a bracket, continues a list, starts with
// `|` (itself the separator) or with the `\` line continuation. One token takes the whole run of blank lines. Before
// a comment there is no token: the newline after the last comment line decides, so each line is read once.
static bool scan_newline(TSLexer *lexer) {
    while (iswspace(lexer->lookahead)) {
        advance(lexer);
    }
    lexer->mark_end(lexer);

    switch (lexer->lookahead) {
    case '#':
    case ')':
    case ']':
    case '}':
    case ',':
    case '\\':
        return false;
    case '|':
        advance(lexer);
        return lexer->lookahead == '|' && emit(lexer, NEWLINE);
    default:
        return !lexer->eof(lexer) && emit(lexer, NEWLINE);
    }
}

// The content of an f-string or s-string: up to a lone brace or the closing quotes.
static bool scan_string_content(Scanner *scanner, TSLexer *lexer, bool recovering) {
    bool any = false;
    unsigned read = 0;
    // An even run of quotes is an empty string: the start took all of it.
    if (scanner->count == 0) {
        scanner->quote = 0;
        return emit(lexer, STRING_END);
    }
    for (;;) {
        lexer->mark_end(lexer);
        if (lexer->eof(lexer)) {
            break;
        }
        int32_t c = lexer->lookahead;
        if (c == scanner->quote) {
            unsigned run = 0;
            while (run < scanner->count && lexer->lookahead == scanner->quote) {
                advance(lexer);
                run++;
            }
            if (run == scanner->count) {
                if (!any) {
                    lexer->mark_end(lexer);
                    scanner->quote = 0;
                    scanner->count = 0;
                    return emit(lexer, STRING_END);
                }
                break;
            }
        } else if ((c == '{' || c == '}') && !recovering) {
            advance(lexer);
            if (lexer->lookahead != c) {
                if (any) {
                    break;
                }
                lexer->mark_end(lexer);
                // `{name}` takes no space after the brace. Any other lone brace is a token that no rule takes, which
                // confines the error to it and leaves the rest of the string a string.
                bool opens = c == '{' && !iswspace(lexer->lookahead);
                return emit(lexer, opens ? INTERPOLATION_START : ERROR_SENTINEL);
            }
            advance(lexer);
        } else {
            advance(lexer);
            if (c == '\\' && !lexer->eof(lexer)) {
                advance(lexer);
            }
        }
        any = true;
        // Each error in a string rereads it from there, so a long rest is read in pieces to keep that linear.
        if (recovering && ++read == RECOVERY_CHUNK) {
            lexer->mark_end(lexer);
            break;
        }
    }
    return any && emit(lexer, STRING_CONTENT);
}

// An odd number of quotes opens a string that the same number closes. An even number is an empty string.
static bool scan_literal_string(TSLexer *lexer) {
    int32_t quote = lexer->lookahead;
    unsigned open = 0;
    while (open < MAX_QUOTES && lexer->lookahead == quote) {
        advance(lexer);
        open++;
    }
    if (open % 2 == 0) {
        return emit(lexer, LITERAL_STRING);
    }
    unsigned run = 0;
    while (!lexer->eof(lexer)) {
        int32_t c = lexer->lookahead;
        advance(lexer);
        if (c == quote) {
            if (++run == open) {
                return emit(lexer, LITERAL_STRING);
            }
            continue;
        }
        run = 0;
        if (c == '\\' && !lexer->eof(lexer)) {
            advance(lexer);
        }
    }
    return false;
}

// The quotes after `f` or `s`. An even run is an empty string.
static bool scan_string_start(Scanner *scanner, TSLexer *lexer, enum TokenType token) {
    int32_t quote = lexer->lookahead;
    unsigned open = 0;
    while (open < MAX_QUOTES && lexer->lookahead == quote) {
        advance(lexer);
        open++;
    }
    lexer->mark_end(lexer);
    scanner->quote = (uint8_t)quote;
    scanner->count = open % 2 == 1 ? (uint8_t)open : 0;
    return emit(lexer, token);
}

static bool digits(TSLexer *lexer, unsigned min, unsigned max) {
    unsigned count = 0;
    while (count < max && is_digit(lexer->lookahead)) {
        advance(lexer);
        count++;
    }
    return count >= min;
}

// `hh[:mm[:ss[.ffffff]]][Z|(+|-)h[h][[:]mm]]`, after its first two digits. `TIME_BEFORE_RANGE` when two dots follow,
// of which the first has been read.
enum TimeResult { TIME_MALFORMED, TIME_READ, TIME_BEFORE_RANGE };

static enum TimeResult scan_time(TSLexer *lexer) {
    for (unsigned part = 0; part < 2 && lexer->lookahead == ':'; part++) {
        advance(lexer);
        if (!digits(lexer, 2, 2)) {
            return TIME_MALFORMED;
        }
    }
    if (lexer->lookahead == '.') {
        lexer->mark_end(lexer);
        advance(lexer);
        if (lexer->lookahead == '.') {
            return TIME_BEFORE_RANGE;
        }
        if (!digits(lexer, 1, 6)) {
            return TIME_MALFORMED;
        }
    }
    if (lexer->lookahead == 'Z') {
        advance(lexer);
    } else if (lexer->lookahead == '+' || lexer->lookahead == '-') {
        advance(lexer);
        if (!digits(lexer, 1, 2)) {
            return TIME_MALFORMED;
        }
        if (lexer->lookahead == ':') {
            advance(lexer);
            if (!digits(lexer, 2, 2)) {
                return TIME_MALFORMED;
            }
        } else if (is_digit(lexer->lookahead) && !digits(lexer, 2, 2)) {
            return TIME_MALFORMED;
        }
    }
    lexer->mark_end(lexer);
    return TIME_READ;
}

// A date or time ends where PRQL ends an expression; anything else makes it malformed.
static bool at_end(TSLexer *lexer) {
    if (lexer->eof(lexer) || iswspace(lexer->lookahead) || lexer->lookahead == ',' || lexer->lookahead == ')' ||
        lexer->lookahead == ']' || lexer->lookahead == '}' || lexer->lookahead == '>') {
        return true;
    }
    if (lexer->lookahead != '.') {
        return false;
    }
    advance(lexer);
    return lexer->lookahead == '.';
}

// A date, time or timestamp, after `@`.
static bool scan_datetime(TSLexer *lexer) {
    unsigned first = 0;
    while (first < 5 && is_digit(lexer->lookahead)) {
        advance(lexer);
        first++;
    }
    enum TokenType token = TIME;
    if (first == 4 && lexer->lookahead == '-') {
        advance(lexer);
        if (!digits(lexer, 1, 2) || lexer->lookahead != '-') {
            return false;
        }
        advance(lexer);
        if (!digits(lexer, 1, 2)) {
            return false;
        }
        token = DATE;
        lexer->mark_end(lexer);
        if (lexer->lookahead == 'T') {
            advance(lexer);
            if (!digits(lexer, 2, 2)) {
                return false;
            }
            token = TIMESTAMP;
            enum TimeResult result = scan_time(lexer);
            if (result != TIME_READ) {
                return result == TIME_BEFORE_RANGE && emit(lexer, token);
            }
        }
    } else if (first != 2) {
        return false;
    } else {
        lexer->mark_end(lexer);
        enum TimeResult result = scan_time(lexer);
        if (result != TIME_READ) {
            return result == TIME_BEFORE_RANGE && emit(lexer, token);
        }
    }
    return at_end(lexer) && emit(lexer, token);
}

// A field access or a comparison with no blank before it.
static bool touches_name(TSLexer *lexer) {
    switch (lexer->lookahead) {
    case '.':
        advance(lexer);
        return lexer->lookahead != '.';
    case '=':
    case '!':
        advance(lexer);
        return lexer->lookahead == '=';
    default:
        return false;
    }
}

// A binary operator, a closing bracket or the end of the line: nothing that could be an argument follows.
static bool follows_column(TSLexer *lexer) {
    bool spaced = false;
    while (is_blank(lexer->lookahead)) {
        advance(lexer);
        spaced = true;
    }
    int32_t c = lexer->lookahead;
    switch (c) {
    case ')':
    case ']':
    case '}':
    case ',':
    case '|':
    case '\n':
    case '#':
    case '*':
    case '/':
    case '%':
    case '<':
    case '>':
    case '~':
    case '&':
    case '?':
        return true;
    case '.':
        advance(lexer);
        return lexer->lookahead != '.';
    case '!':
        advance(lexer);
        return lexer->lookahead == '=';
    case '+':
    case '-':
        // `take-1` and `take - 1` are differences, `sort -age` sorts.
        advance(lexer);
        return !spaced || iswspace(lexer->lookahead);
    case '=':
        advance(lexer);
        if (lexer->lookahead != '=') {
            return true; // an alias
        }
        advance(lexer);
        return !spaced || iswspace(lexer->lookahead); // `take ==id` has an argument
    default:
        return lexer->eof(lexer);
    }
}

static bool contains(const char *const *words, size_t length, const char *word) {
    for (size_t i = 0; i < length; i++) {
        if (strcmp(words[i], word) == 0) {
            return true;
        }
    }
    return false;
}

#define CONTAINS(words, word) contains(words, sizeof(words) / sizeof((words)[0]), word)

static bool scan_word(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols, bool spaced) {
    // Before a declaration on the same line, an empty newline token stands for the missing newline. The space before
    // it keeps it from being read twice.
    lexer->mark_end(lexer);
    char word[WORD_SIZE] = {0};
    unsigned length = 0;
    while (iswalnum(lexer->lookahead) || lexer->lookahead == '_') {
        if (length < WORD_SIZE - 1) {
            word[length] = lexer->lookahead < 128 ? (char)lexer->lookahead : '?';
        }
        length++;
        advance(lexer);
    }
    if (length >= WORD_SIZE) {
        return false;
    }
    if (length == 1 && (lexer->lookahead == '"' || lexer->lookahead == '\'')) {
        if (word[0] == 'f' && valid_symbols[F_STRING_START]) {
            return scan_string_start(scanner, lexer, F_STRING_START);
        }
        if (word[0] == 's' && valid_symbols[S_STRING_START]) {
            return scan_string_start(scanner, lexer, S_STRING_START);
        }
        return false;
    }
    if (spaced && valid_symbols[NEWLINE] && is_blank(lexer->lookahead) && CONTAINS(DECLARATIONS, word)) {
        return emit(lexer, NEWLINE);
    }
    if (valid_symbols[COLUMN_NAME] && CONTAINS(RESERVED, word)) {
        lexer->mark_end(lexer);
        return touches_name(lexer) && emit(lexer, COLUMN_NAME);
    }
    if (valid_symbols[COLUMN_NAME] && CONTAINS(TRANSFORMS, word)) {
        lexer->mark_end(lexer);
        return follows_column(lexer) && emit(lexer, COLUMN_NAME);
    }
    return false;
}

bool tree_sitter_prql_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid_symbols) {
    Scanner *scanner = payload;
    // During error recovery every symbol is valid. Only strings are still read, so that their text is not parsed: the
    // rest of an open f-string or s-string, or a whole literal string.
    if (valid_symbols[ERROR_SENTINEL]) {
        if (scanner->quote != 0) {
            return scan_string_content(scanner, lexer, true);
        }
        while (iswspace(lexer->lookahead)) {
            lexer->advance(lexer, true);
        }
        return (lexer->lookahead == '"' || lexer->lookahead == '\'') && scan_literal_string(lexer);
    }
    if (valid_symbols[STRING_CONTENT] || valid_symbols[STRING_END]) {
        return scanner->quote != 0 && scan_string_content(scanner, lexer, false);
    }

    bool spaced = false;
    while (is_blank(lexer->lookahead)) {
        lexer->advance(lexer, true);
        spaced = true;
    }

    if (lexer->lookahead == '\n' && valid_symbols[NEWLINE]) {
        return scan_newline(lexer);
    }
    // Where no newline token is wanted, a newline is a space like any other: the token after it is still ours.
    while (iswspace(lexer->lookahead)) {
        lexer->advance(lexer, true);
        spaced = true;
    }

    int32_t c = lexer->lookahead;
    if (iswalpha(c)) {
        return scan_word(scanner, lexer, valid_symbols, spaced);
    }
    if (c == '.' && !spaced && (valid_symbols[RANGE] || valid_symbols[OPEN_RANGE])) {
        advance(lexer);
        if (lexer->lookahead != '.') {
            return false;
        }
        advance(lexer);
        lexer->mark_end(lexer);
        return emit(lexer, is_blank(lexer->lookahead) ? OPEN_RANGE : RANGE);
    }
    if ((c == '"' || c == '\'') && valid_symbols[LITERAL_STRING]) {
        return scan_literal_string(lexer);
    }
    if (c == '@' && (valid_symbols[DATE] || valid_symbols[TIME] || valid_symbols[TIMESTAMP])) {
        advance(lexer);
        return is_digit(lexer->lookahead) && scan_datetime(lexer);
    }
    return false;
}
