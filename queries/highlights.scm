[
  (keyword_from)
  (keyword_from_text)
  (keyword_derive)
  (keyword_filter)
  (keyword_select)
  (keyword_aggregate)
  (keyword_group)
  (keyword_sort)
  (keyword_take)
  (keyword_window)
  (keyword_join)
  (keyword_append)
  (keyword_remove)
  (keyword_intersect)
  (keyword_loop)
  (keyword_into)
  (keyword_prql)
  (keyword_let)
  (keyword_case)
  (keyword_type)
  (keyword_enum)
  (keyword_module)
  (keyword_import)
  (keyword_internal)
  (keyword_func)
] @keyword

(identifier) @variable

(field
  table: (identifier) @namespace)

(assignment
  alias: (identifier) @field)

(named_argument
  name: (identifier) @attribute)

(function_call
  name: (field
    name: (identifier) @function.call))

((function_call
  name: (field
    name: (identifier) @function.builtin))
  (#any-of? @function.builtin
    "average" "avg" "count" "count_distinct" "first" "lag" "last" "lead" "max" "min" "rank" "rank_dense" "round"
    "row_number" "stddev" "sum"))

(function_definition
  name: (identifier) @function)

(parameter
  (identifier) @parameter)

(variable
  name: (identifier) @constant)

(into
  name: (identifier) @constant)

(module_definition
  name: (identifier) @namespace)

[
  (type_definition
    name: (identifier) @type)
  (enum_definition
    name: (identifier) @type)
]

(type_annotation
  (field
    name: (identifier) @type))

(param) @parameter

[
  (literal_string)
  (f_string)
  (s_string)
  (r_string)
] @string

[
  (date)
  (time)
  (timestamp)
] @string.special

(integer) @number

(duration) @number

(decimal_number) @float

[
  (keyword_true)
  (keyword_false)
] @boolean

(keyword_null) @constant.builtin

[
  "+"
  "-"
  "*"
  "/"
  "//"
  "%"
  "**"
  "="
  "=="
  "!="
  "<"
  "<="
  ">"
  ">="
  "~="
  "??"
  "||"
  "&&"
  "!"
  ".."
] @operator

[
  "("
  ")"
  "["
  "]"
  "{"
  "}"
] @punctuation.bracket

[
  ","
  "."
  ":"
  (pipe)
  "->"
  "=>"
] @punctuation.delimiter

(comment) @comment @spell

(interpolation
  ["{" "}"] @punctuation.special)

(interpolation
  (field
    name: (identifier) @field))

(format_spec) @string.special
