#include "tree_sitter/parser.h"

#include <wctype.h>

enum TokenType { NEWLINE, OPEN_RANGE };

void *tree_sitter_prql_external_scanner_create(void) { return NULL; }
void tree_sitter_prql_external_scanner_destroy(void *payload) {}
unsigned tree_sitter_prql_external_scanner_serialize(void *payload, char *buffer) { return 0; }
void tree_sitter_prql_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {}

// A newline ends a call, unless the next line continues it: it closes a bracket, continues a list, starts with
// `|` (itself the separator) or with the `\` line continuation. One token takes the whole run of blank lines. Before
// a comment there is no token: the newline after the last comment line decides, so each line is read once.
static bool scan_newline(TSLexer *lexer) {
    while (iswspace(lexer->lookahead)) {
        lexer->advance(lexer, false);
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
        lexer->advance(lexer, false);
        return lexer->lookahead == '|';
    default:
        return !lexer->eof(lexer);
    }
}

bool tree_sitter_prql_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid_symbols) {
    while (lexer->lookahead == ' ' || lexer->lookahead == '\t' || lexer->lookahead == '\r' ||
           lexer->lookahead == 0xFEFF) {
        lexer->advance(lexer, true);
    }

    if (lexer->lookahead == '\n' && valid_symbols[NEWLINE]) {
        if (!scan_newline(lexer)) {
            return false;
        }
    } else if (lexer->lookahead == '.' && valid_symbols[OPEN_RANGE]) {
        lexer->advance(lexer, false);
        if (lexer->lookahead != '.') {
            return false;
        }
        lexer->advance(lexer, false);
        if (lexer->lookahead != ' ' && lexer->lookahead != '\t') {
            return false;
        }
        lexer->mark_end(lexer);
        lexer->result_symbol = OPEN_RANGE;
        return true;
    } else {
        return false;
    }
    lexer->result_symbol = NEWLINE;
    return true;
}
