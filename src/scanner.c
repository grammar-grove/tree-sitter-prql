#include "tree_sitter/parser.h"

#include <wctype.h>

enum TokenType { NEWLINE };

void *tree_sitter_prql_external_scanner_create(void) { return NULL; }
void tree_sitter_prql_external_scanner_destroy(void *payload) {}
unsigned tree_sitter_prql_external_scanner_serialize(void *payload, char *buffer) { return 0; }
void tree_sitter_prql_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {}

// A newline ends a call, unless the next line continues it: it closes a bracket, continues a list, starts with
// `|` (itself the separator) or with the `\` line continuation. Comment and blank lines in between are skipped.
bool tree_sitter_prql_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid_symbols) {
    if (!valid_symbols[NEWLINE]) {
        return false;
    }
    while (lexer->lookahead == ' ' || lexer->lookahead == '\t' || lexer->lookahead == '\r' ||
           lexer->lookahead == 0xFEFF) {
        lexer->advance(lexer, true);
    }
    if (lexer->lookahead != '\n') {
        return false;
    }
    lexer->advance(lexer, false);
    lexer->mark_end(lexer);

    for (;;) {
        if (iswspace(lexer->lookahead)) {
            lexer->advance(lexer, false);
        } else if (lexer->lookahead == '#') {
            while (!lexer->eof(lexer) && lexer->lookahead != '\n') {
                lexer->advance(lexer, false);
            }
        } else {
            break;
        }
    }

    switch (lexer->lookahead) {
    case ')':
    case ']':
    case '}':
    case ',':
    case '\\':
        return false;
    case '|':
        lexer->advance(lexer, false);
        if (lexer->lookahead != '|') {
            return false;
        }
        break;
    default:
        if (lexer->eof(lexer)) {
            return false;
        }
    }
    lexer->result_symbol = NEWLINE;
    return true;
}
