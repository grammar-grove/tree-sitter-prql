; Top-level declarations: `let name = params -> body` defines a function and `let name = (pipeline)` a named
; relation; modules, types and enums are tagged by name.

(program
  (function_definition
    name: (identifier) @name) @definition.function)

(program
  (variable
    name: (identifier) @name) @definition.variable)

(module_definition
  name: (identifier) @name) @definition.module

(type_definition
  name: (identifier) @name) @definition.type

(enum_definition
  name: (identifier) @name) @definition.type
