; The last pattern that matches a node wins (tree-sitter highlight, Neovim).

(identifier) @variable

; Types
(type_parameter name: (identifier) @type)
(constraint parameter: (identifier) @type)
(struct_definition name: (identifier) @type)
(enum_definition name: (identifier) @type)
(concept_definition name: (identifier) @type)
(associated_type name: (identifier) @type)
(concept_definition (identifier) @type)
(reference_type (identifier) @type)
(pointer_type (identifier) @type)
(array_type element: (identifier) @type)
(parenthesized_type (identifier) @type)
(function_type (identifier) @type)
(type_arguments (identifier) @type)
(generic_type name: (identifier) @type)
(scoped_type name: (identifier) @type)
(scoped_type path: (identifier) @type)
(variant_declaration (identifier) @type)
(type_query (identifier) @type)
(cast_expression type: (identifier) @type)
(parameter type: (identifier) @type)
(field_declaration type: (identifier) @type)
(let_statement type: (identifier) @type)
(constant_definition type: (identifier) @type)
(constraint bound: (identifier) @type)
(type_parameter type: (identifier) @type)
(impl_block type: (identifier) @type)
(impl_block for: (identifier) @type)
(associated_type (identifier) @type)
(function_definition return_type: (identifier) @type)
(function_declaration return_type: (identifier) @type)
(lambda return_type: (identifier) @type)
(struct_literal name: (identifier) @type)
(struct_literal name: (turbofish name: (identifier) @type))
(turbofish name: (identifier) @type)
(scoped_identifier path: (identifier) @type)

((identifier) @type.builtin
 (#match? @type.builtin "^(bool|[iu](8|16|32|64|size)|f(32|64))$"))

; Names
(constant_definition name: (identifier) @constant)
(variant_declaration name: (identifier) @constant)
(variant_pattern enum: (identifier) @type)
(variant_pattern variant: (identifier) @constant)
(parameter name: (identifier) @variable.parameter)
(field_declaration name: (identifier) @property)
(field_initializer name: (identifier) @property)
(field_expression field: (identifier) @property)
(module_path (identifier) @module)
(attribute name: (identifier) @attribute)

; Functions
(function_definition name: (identifier) @function)
(function_declaration name: (identifier) @function)
(operator_name) @function
(call_expression function: (identifier) @function)
(call_expression function: (field_expression field: (identifier) @function))
(call_expression function: (scoped_identifier name: (identifier) @function))
(call_expression function: (turbofish name: (identifier) @function))
(call_expression
 function: (turbofish name: (scoped_identifier name: (identifier) @function)))

; Literals
(integer_literal) @number
(float_literal) @number
(boolean_literal) @constant.builtin
(string_literal) @string
(interpolated_string) @string
(escape_sequence) @string.escape
(interpolation ["{" "}"] @punctuation.special)
(width) @number
(format) @string.special
(wildcard) @constant.builtin
(line_comment) @comment
(block_comment) @comment

; Keywords
[
  "as" "break" "concept" "const" "continue" "else" "enum" "extern" "fn" "for"
  "if" "impl" "import" "in" "let" "match" "module" "mut" "parallel" "pub"
  "reduce" "requires" "return" "step" "struct" "try" "type" "unsafe" "where"
  "while" "operator" "sizeof" "is_copy"
] @keyword

[
  "+" "-" "*" "/" "%" "&" "|" "^" "~" "!" "<<" ">>" "&&" "||" "==" "!=" "<="
  ">=" "=" "+=" "-=" "*=" "/=" "%=" "&=" "|=" "^=" "<<=" ">>=" "=>" "->" ".."
  "..=" "?"
] @operator
(binary_expression operator: ["<" ">"] @operator)

["(" ")" "[" "]" "[[" "{" "}"] @punctuation.bracket
["," ";" ":" "::" "."] @punctuation.delimiter
