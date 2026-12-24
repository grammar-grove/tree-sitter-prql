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

Input that the PRQL compiler rejects is not always an error here:

- Unknown transforms and wrong argument types parse as function calls.
- `1 .. 5`, with a space before the dots, is not a range. As in the compiler's lexer, `..` binds only what touches it.
- A transform name followed by a blank and then `-`, `+` or `==` with no blank after it, as in `sort -age`, is the
  transform with that argument, not an operation on a column. Write `sort - age` or `sort-age` for the column.
- One-digit months and days (`@2024-1-5`) and short timezones (`+02`) are accepted.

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
