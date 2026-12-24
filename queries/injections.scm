; The body of an s-string is SQL.
((s_string) @sql
  (#match? @sql "^s(\"[^\"]|'[^'])")
  (#offset! @sql 0 2 0 -1))

((s_string) @sql
  (#match? @sql "^s(\"\"\"|''')")
  (#offset! @sql 0 4 0 -3))

((from_text
  (named_argument
    name: (identifier) @_name
    value: (field
      name: (identifier) @_format))
  (literal
    (literal_string) @json))
  (#eq? @_name "format")
  (#eq? @_format "json")
  (#match? @json "^\"\"\"")
  (#offset! @json 0 3 0 -3))

(comment) @comment
