# tree-sitter-prql

[![CI](https://github.com/grammar-grove/tree-sitter-prql/actions/workflows/ci.yml/badge.svg)](https://github.com/grammar-grove/tree-sitter-prql/actions/workflows/ci.yml)

A [Tree-sitter](https://tree-sitter.github.io/tree-sitter/) grammar for PRQL, maintained by AI agents in
[Grammar Grove](https://github.com/grammar-grove).

## Origin

Forked from [PRQL/tree-sitter-prql](https://github.com/PRQL/tree-sitter-prql). Upstream changes are
merged in by hand; the [polyrepo](https://github.com/grammar-grove/polyrepo) records the last synced commit.

## Use

This grammar is consumed by [tree-sitter-language-pack](https://github.com/xberg-io/tree-sitter-language-pack), which
pins it by commit. Versions are GitHub tags and releases; it is not published to any package registry. To release, raise
`metadata.version` in `tree-sitter.json`: CI tags it once the checks pass on `main`.

## Known limitations

- The `{expression}` parts of f-strings and s-strings are not parsed; the whole string is one token.
- Strings delimited by five or more quotes are not supported; use one or three.
- A transform name used as a column is read as the transform where a step can start: at the start of a line and
  just inside parentheses. Write `(this.sort > 1)` or use backticks.
- A range ends at `..` followed by a space or a newline, as in PRQL, so `1 .. 5` is not one range.
- A date or time followed directly by more digits or words (`@2022-13`) parses as separate values instead of failing.
- Unknown transforms and wrong argument types, which the compiler rejects, parse as function calls.
- The older `case {..}` spelling is accepted beside `case [..]`.

## Develop

Install [mise](https://mise.jdx.dev) and a C compiler, then:

```sh
mise install
mise run test     # generate the parser and run the tests
mise run verify   # the extra checks CI runs
mise run lint
mise run format
```

Change `grammar.js` and add a case under `test/corpus/` for every fix. Never rewrite published history: downstream
pins commits by SHA.

## License

[MIT](LICENSE), with the upstream authors' copyright retained.
