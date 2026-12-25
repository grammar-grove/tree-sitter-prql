// PRQL is a language of function calls: a pipeline is a list of calls separated by `|` or by newlines. The
// built-in transforms get their own nodes; every other call is a `function_call`.

const BINARY = [
  ["||", 1],
  ["&&", 2],
  ["??", 3],
  ["==", 4],
  ["!=", 4],
  ["<", 4],
  ["<=", 4],
  [">", 4],
  [">=", 4],
  ["~=", 4],
  ["+", 5],
  ["-", 5],
  ["*", 6],
  ["/", 6],
  ["//", 6],
  ["%", 6],
];
const PREC = { RANGE: 8, UNARY: 9 };

function interpolated($, start) {
  return seq(start, repeat(choice($._string_content, $.interpolation)), $._string_end);
}

// Statements, the last of which needs no separator.
function repeat1Statement(separated, closed, last) {
  const complete = choice(separated, closed);
  return choice(seq(repeat1(complete), optional(last)), last);
}

function commaList(item) {
  return seq(item, repeat(seq(",", item)), optional(","));
}

module.exports = grammar({
  name: "prql",

  word: ($) => $.identifier,

  // A newline ends a call. It is only a token where a call may end; elsewhere it is whitespace. A `..` followed
  // by a space has no upper bound. A transform name that no argument can follow is a column name, and so is a
  // reserved word that a `.` or a comparison touches.
  externals: ($) => [
    $._newline,
    $._range,
    $._open_range,
    $._column_name,
    $.literal_string,
    $._f_string_start,
    $._s_string_start,
    $._string_content,
    $._string_end,
    $._interpolation_start,
    $.date,
    $.time,
    $.timestamp,
    $._error_sentinel,
  ],

  reserved: {
    global: ($) => [
      "case",
      "enum",
      "false",
      "func",
      "import",
      "internal",
      "into",
      "let",
      "module",
      "null",
      "prql",
      "true",
      "type",
    ],
    // Inside `{..}` of an f-string or s-string every name is a column.
    none: (_) => [],
  },

  // A backslash starting a line continues the previous one.
  extras: ($) => [/[\s\uFEFF]/, $.comment, "\\"],

  conflicts: ($) => [
    // `let f = a b -> ..` against `let x = a b`
    [$.parameter, $._name],
    // `a - b` is a difference; `a (b)` is a call. The dynamic precedence of `unary_expression` decides.
    [$.function_call, $._expression],
  ],

  rules: {
    // Statements are separated by newlines. A pipeline that ends in a separator has already taken it.
    program: ($) => seq(optional($._newline), optional($._statements)),

    _statements: ($) =>
      repeat1Statement(
        seq($._statement, $._separators),
        alias($._closed_pipeline, $.pipeline),
        choice($._statement, alias($._open_pipeline, $.pipeline)),
      ),

    _statement: ($) =>
      choice(
        $.prql,
        $.variable,
        $.function_definition,
        $.module_definition,
        $.type_definition,
        $.enum_definition,
        $.import_statement,
        $.annotation,
      ),

    _separators: ($) => prec.right(repeat1(choice($._newline, $.pipe))),
    pipe: (_) => "|",

    prql: ($) => prec.right(seq($.keyword_prql, repeat($.named_argument))),

    annotation: ($) => seq("@", $._expression),

    module_definition: ($) =>
      seq($.keyword_module, field("name", $.identifier), "{", optional($._newline), optional($._statements), "}"),

    type_definition: ($) => seq($.keyword_type, field("name", $.identifier), "=", field("type", $._type)),

    enum_definition: ($) => seq($.keyword_enum, field("name", $.identifier), $.tuple),

    import_statement: ($) => seq($.keyword_import, optional(seq(field("alias", $._name), "=")), field("path", $.field)),

    variable: ($) =>
      prec.right(
        seq(
          $.keyword_let,
          field("name", $.identifier),
          optional($.type_annotation),
          optional(seq("=", field("value", choice($.from, $._call)))),
        ),
      ),

    // `let f = a b:1 -> body`; the `=` is optional in the older spelling.
    function_definition: ($) =>
      prec.right(
        seq(
          $.keyword_let,
          field("name", $.identifier),
          optional($.type_annotation),
          optional("="),
          optional($.keyword_func),
          repeat($.parameter),
          "->",
          optional(field("return_type", $.type_annotation)),
          field("logic", choice($.from, $._call)),
        ),
      ),

    // An anonymous function, which needs the `func` keyword.
    lambda: ($) =>
      prec.right(
        -1,
        seq(
          $.keyword_func,
          repeat($.parameter),
          "->",
          optional(field("return_type", $.type_annotation)),
          field("logic", choice($.from, $._call)),
        ),
      ),

    parameter: ($) =>
      prec.right(seq($.identifier, optional($.type_annotation), optional(seq(":", field("default", $._expression))))),

    type_annotation: ($) => seq("<", $._type, ">"),

    _type: ($) => prec.left(seq($._type_term, repeat(seq("||", $._type_term)))),

    _type_term: ($) => choice($.field, $.literal, $.tuple_type, $.array_type, $.function_type),

    tuple_type: ($) => seq("{", optional(commaList($._type_field)), "}"),

    _type_field: ($) =>
      choice(seq(optional(seq(field("name", $.identifier), "=")), choice($._type, "*")), seq("..", optional($._type))),

    array_type: ($) => seq("[", optional($._type), "]"),

    function_type: ($) => prec.right(seq($.keyword_func, optional(seq(repeat($._type_term), "->", $._type_term)))),

    // A pipeline: a first step, then more steps, each after `|` or a newline. `from` starts a new pipeline. The
    // two forms differ in whether the last separator belongs to the pipeline.
    _closed_pipeline: ($) =>
      prec.right(seq($._head, $._separators, optional(alias($._closed_transforms, $.transforms)))),
    _open_pipeline: ($) => seq($._head, optional(seq($._separators, alias($._open_transforms, $.transforms)))),
    _head: ($) => choice($.from, $._call),
    _closed_transforms: ($) => repeat1(seq($._step, $._separators)),
    _open_transforms: ($) => seq(optional($._closed_transforms), $._step),

    _step: ($) => choice($._call, $.into),

    // Everything that may stand where a call stands.
    _call: ($) => choice($._transform, $.function_call, $.lambda, $.assignment, $._expression),

    _transform: ($) =>
      choice(
        $.derives,
        $.filter,
        $.select,
        $.aggregate,
        $.group,
        $.sorts,
        $.takes,
        $.window,
        $.joins,
        $.append,
        $.loop,
        $.from_text,
      ),

    from: ($) => prec.right(seq($.keyword_from, repeat1($._argument))),
    derives: ($) => prec.right(seq($.keyword_derive, repeat1($._argument))),
    filter: ($) => prec.right(seq($.keyword_filter, repeat1($._argument))),
    select: ($) => prec.right(seq($.keyword_select, repeat1($._argument))),
    aggregate: ($) => prec.right(seq($.keyword_aggregate, repeat1($._argument))),
    group: ($) => prec.right(seq($.keyword_group, repeat1($._argument))),
    sorts: ($) => prec.right(seq($.keyword_sort, repeat1($._argument))),
    takes: ($) => prec.right(seq($.keyword_take, repeat1($._argument))),
    window: ($) => prec.right(seq($.keyword_window, repeat1($._argument))),
    joins: ($) => prec.right(seq($.keyword_join, repeat1($._argument))),
    append: ($) =>
      prec.right(seq(choice($.keyword_append, $.keyword_remove, $.keyword_intersect), repeat1($._argument))),
    loop: ($) => prec.right(seq($.keyword_loop, repeat1($._argument))),
    from_text: ($) => prec.right(seq($.keyword_from_text, repeat1($._argument))),
    into: ($) => seq($.keyword_into, field("name", $.identifier)),

    function_call: ($) =>
      prec.dynamic(1, prec.right(seq(field("name", choice($.field, $._parenthesized)), repeat1($._argument)))),

    _argument: ($) => choice($.named_argument, alias($._argument_assignment, $.assignment), $._expression),

    named_argument: ($) => seq(field("name", $._name), ":", field("value", $._expression)),

    _argument_assignment: ($) => seq(field("alias", $._name), "=", field("value", $._expression)),

    // An alias for a whole call, as in a tuple item `total = sum x`.
    assignment: ($) =>
      seq(field("alias", $._name), "=", field("value", choice($.function_call, $.lambda, $._expression))),

    _expression: ($) =>
      choice(
        $.field,
        $.literal,
        $.f_string,
        $.s_string,
        $.date,
        $.time,
        $.timestamp,
        $.param,
        $.tuple,
        $.array,
        $._parenthesized,
        $.case,
        $.internal,
        $.unary_expression,
        $.binary_expression,
        $.range,
      ),

    // One step in parentheses is grouping, several make a `nested_pipeline`. Both are nodes, so that a field holding
    // one never lands on a parenthesis.
    _parenthesized: ($) => choice($.parenthesized, alias($._nested_pipeline, $.nested_pipeline)),

    parenthesized: ($) => seq("(", choice($.from, $._step), optional($._separators), ")"),

    _nested_pipeline: ($) =>
      seq("(", choice($.from, $._step), repeat1(seq($._separators, $._step)), optional($._separators), ")"),

    tuple: ($) => seq("{", optional(commaList($._item)), "}"),

    array: ($) => seq("[", optional(commaList($._item)), "]"),

    // Transforms are not items, so that their names can be column names: `{sort, take}`.
    _item: ($) => choice($.function_call, $.lambda, $.assignment, $._expression),

    case: ($) => seq($.keyword_case, "[", optional(commaList($.case_condition)), "]"),

    case_condition: ($) =>
      seq(
        field("condition", choice($.function_call, $._expression)),
        "=>",
        field("result", choice($.function_call, $._expression)),
      ),

    internal: ($) => seq($.keyword_internal, $.field),

    unary_expression: ($) =>
      prec.dynamic(
        -2,
        prec(PREC.UNARY, seq(field("operator", choice("-", "+", "!", "==")), field("argument", $._expression))),
      ),

    binary_expression: ($) =>
      choice(
        prec.right(7, seq(field("left", $._expression), field("operator", "**"), field("right", $._expression))),
        ...BINARY.map(([operator, level]) =>
          prec.left(
            level,
            seq(field("left", $._expression), field("operator", operator), field("right", $._expression)),
          ),
        ),
      ),

    // Either bound may be missing.
    range: ($) =>
      choice(
        prec.right(
          PREC.RANGE,
          seq(
            field("from", $._expression),
            field("operator", alias($._range, "..")),
            optional(field("till", $._expression)),
          ),
        ),
        prec.right(PREC.RANGE, seq(field("from", $._expression), field("operator", alias($._open_range, "..")))),
        prec.right(PREC.RANGE, seq(field("operator", ".."), field("till", $._expression))),
      ),

    _name: ($) => choice($.identifier, alias($._column_name, $.identifier)),

    field: ($) =>
      prec.right(
        seq(
          repeat(seq(field("table", $._name), ".")),
          field("name", choice($._name, alias(token.immediate("*"), $.identifier))),
        ),
      ),

    literal: ($) =>
      choice(
        $.integer,
        $.decimal_number,
        $.duration,
        $.literal_string,
        $.r_string,
        $.keyword_true,
        $.keyword_false,
        $.keyword_null,
      ),

    integer: (_) => token(choice(/[0-9][0-9_]*/, /0x[0-9a-fA-F_]+/, /0o[0-7_]+/, /0b[01_]+/)),
    decimal_number: (_) => token(choice(/[0-9][0-9_]*\.[0-9][0-9_]*([eE][+-]?[0-9]+)?/, /[0-9][0-9_]*[eE][+-]?[0-9]+/)),
    duration: (_) => /[0-9][0-9_]*(microseconds|milliseconds|seconds|minutes|hours|days|weeks|months|years)/,

    f_string: ($) => interpolated($, $._f_string_start),
    s_string: ($) => interpolated($, $._s_string_start),

    _interpolated_field: ($) =>
      seq(repeat(seq(field("table", $._interpolated_name), token.immediate("."))), field("name", $._interpolated_name)),
    _interpolated_name: ($) => choice(reserved("none", $.identifier), alias($._column_name, $.identifier)),

    // `{name}` or `{table.column:format}`.
    interpolation: ($) =>
      seq(
        alias($._interpolation_start, "{"),
        alias($._interpolated_field, $.field),
        optional(seq(token.immediate(":"), optional(alias(token.immediate(/[^}"']+/), $.format_spec)))),
        token.immediate("}"),
      ),
    // A raw string has no escapes and ends on its own line.
    r_string: (_) => token(choice(/r"[^"\r\n]*"/, /r'[^'\r\n]*'/)),

    param: (_) => /\$[\p{L}\p{N}_.]+/,

    identifier: (_) => token(choice(/[\p{L}_][\p{L}\p{N}_]*/, /`[^`\n]*`/)),

    keyword_prql: (_) => "prql",
    keyword_let: (_) => "let",
    keyword_into: (_) => "into",
    keyword_case: (_) => "case",
    keyword_type: (_) => "type",
    keyword_enum: (_) => "enum",
    keyword_module: (_) => "module",
    keyword_import: (_) => "import",
    keyword_internal: (_) => "internal",
    keyword_func: (_) => "func",
    keyword_true: (_) => "true",
    keyword_false: (_) => "false",
    keyword_null: (_) => "null",
    keyword_from: (_) => "from",
    keyword_from_text: (_) => "from_text",
    keyword_derive: (_) => "derive",
    keyword_filter: (_) => "filter",
    keyword_select: (_) => "select",
    keyword_aggregate: (_) => "aggregate",
    keyword_group: (_) => "group",
    keyword_sort: (_) => "sort",
    keyword_take: (_) => "take",
    keyword_window: (_) => "window",
    keyword_join: (_) => "join",
    keyword_append: (_) => "append",
    keyword_remove: (_) => "remove",
    keyword_intersect: (_) => "intersect",
    keyword_loop: (_) => "loop",

    comment: (_) => token(seq("#", /.*/)),
  },
});
