// Grammar of Sverd for editors. The reference is the compiler
// (lib/Parse/Parser.cpp): editors/check.py verifies that every file it
// reads is read here without an error.

const PREC = {
  assign: -1,
  ternary: 0,
  or: 1,
  and: 2,
  equality: 3,
  compare: 4,
  bitor: 5,
  bitxor: 6,
  bitand: 7,
  shift: 8,
  add: 9,
  multiply: 10,
  cast: 11,
  unary: 12,
  postfix: 13,
};

const list = rule => optional(seq(rule, repeat(seq(',', rule)), optional(',')));
const list1 = rule => seq(rule, repeat(seq(',', rule)));

module.exports = grammar({
  name: 'sverd',

  word: $ => $.identifier,
  externals: $ => [$.block_comment],
  extras: $ => [/[\s\f\v﻿]/, $.line_comment, $.block_comment],

  supertypes: $ => [$._expression, $._type, $._statement],

  conflicts: $ => [
    [$.array_type, $.array_literal],
    [$._type, $._expression],
    [$.scoped_type, $._path],
    [$._type, $._value],
    [$._expression, $.capture],
    [$.array_literal, $.lambda],
    [$._expression, $._path],
  ],

  rules: {
    source_file: $ => seq(optional($.module_declaration), repeat($._item)),

    line_comment: _ => token(seq('//', /[^\n]*/)),

    module_declaration: $ => seq('module', field('name', $.module_path), ';'),
    module_path: $ => seq($.identifier, repeat(seq('::', $.identifier))),

    // Items

    _item: $ => choice(
      $.import_declaration,
      $.function_definition,
      $.extern_block,
      $.struct_definition,
      $.enum_definition,
      $.concept_definition,
      $.impl_block,
      $.constant_definition,
    ),

    import_declaration: $ => seq(
      'import',
      choice(
        field('module', $.module_path),
        seq(field('language', $.identifier), field('header', $.string_literal)),
      ),
      ';',
    ),

    attribute: $ => seq(
      '[[',
      field('name', choice($.identifier, alias('kernel', $.identifier))),
      optional(seq('(', optional(choice($.string_literal, $.integer_literal,
                                        $.identifier)), ')')),
      ']',
      ']',
    ),

    _signature: $ => seq(
      'fn',
      field('name', choice($.identifier, $.operator_name)),
      field('type_parameters', optional($.type_parameters)),
      field('parameters', $.parameters),
      optional(seq('->', field('return_type', $._type))),
      optional($.where_clause),
    ),

    function_definition: $ => seq(
      repeat($.attribute),
      optional('pub'),
      optional(seq('extern', $.string_literal)),
      optional('const'),
      $._signature,
      field('body', $.block),
    ),

    function_declaration: $ => seq(
      repeat($.attribute),
      optional('const'),
      $._signature,
      ';',
    ),

    operator_name: _ => seq('operator', choice(
      '+', '-', '*', '/', '%', '&', '|', '^', '<<', '>>', '==', '!=', '<',
      '<=', '>', '>=', '!', '~', '+=', '-=', '*=', '/=', '%=', '&=', '|=',
      '^=', '<<=', '>>=', seq('[', ']'),
    )),

    extern_block: $ => seq('extern', $.string_literal, '{',
                           repeat($.function_declaration), '}'),

    parameters: $ => seq('(', list(choice($.parameter, $.variadic)), ')'),
    variadic: _ => '...',
    parameter: $ => seq(
      repeat($.attribute),
      field('name', $.identifier),
      ':',
      field('type', $._type),
    ),

    type_parameters: $ => seq('<', list($.type_parameter), '>'),
    type_parameter: $ => seq(
      field('name', $.identifier),
      optional(seq(':', field('type', $._type))),
    ),

    where_clause: $ => prec.right(seq('where',
                                      list1(choice($.constraint, $._expression)))),
    constraint: $ => seq(field('parameter', $.identifier), ':',
                         field('bound', $._type)),

    struct_definition: $ => seq(
      optional('pub'),
      'struct',
      field('name', $.identifier),
      optional($.type_parameters),
      optional($.where_clause),
      '{',
      optional(seq($.field_declaration,
                   repeat(seq(choice(',', ';'), $.field_declaration)),
                   optional(choice(',', ';')))),
      '}',
    ),
    field_declaration: $ => seq(
      optional('pub'),
      field('name', $.identifier),
      ':',
      field('type', $._type),
    ),

    enum_definition: $ => seq(
      optional('pub'),
      'enum',
      field('name', $.identifier),
      optional($.type_parameters),
      optional($.where_clause),
      '{', list($.variant_declaration), '}',
    ),
    variant_declaration: $ => seq(
      field('name', $.identifier),
      optional(seq('(', list($._type), ')')),
      optional(seq('=', optional('-'), $.integer_literal)),
    ),

    concept_definition: $ => seq(
      optional('pub'),
      'concept',
      field('name', $.identifier),
      $.type_parameters,
      optional(seq('requires', list1($._type))),
      '{', repeat(choice($.associated_type, $.function_declaration)), '}',
    ),
    associated_type: $ => seq(
      'type',
      field('name', $.identifier),
      optional(seq(':', list1($._type))),
      optional(seq('=', field('value', $._type))),
      ';',
    ),

    impl_block: $ => seq(
      'impl',
      optional($.type_parameters),
      field('type', $._type),
      optional(seq('for', field('for', $._type))),
      optional($.where_clause),
      '{', repeat(choice($.associated_type, $.function_definition)), '}',
    ),

    constant_definition: $ => seq(
      optional('pub'),
      'const',
      field('name', $.identifier),
      ':',
      field('type', $._type),
      '=',
      field('value', $._expression),
      ';',
    ),

    // Types

    _type: $ => choice(
      $.identifier,
      $.generic_type,
      $.scoped_type,
      $.reference_type,
      $.pointer_type,
      $.array_type,
      $.function_type,
      $.parenthesized_type,
    ),
    generic_type: $ => prec(1, seq(
      field('name', choice($.identifier, $.scoped_type)),
      $.type_arguments,
    )),
    scoped_type: $ => seq(
      field('path', choice($.identifier, $.scoped_type)),
      '::',
      field('name', $.identifier),
    ),
    reference_type: $ => seq(choice('&', '&&'), optional('mut'), $._type),
    pointer_type: $ => seq('*', optional('mut'), $._type),
    array_type: $ => seq('[', field('size', $._expression), ']',
                         field('element', $._type)),
    function_type: $ => prec.right(seq(
      'fn', '(', list($._type), ')',
      optional(seq('->', field('return_type', $._type))),
    )),
    parenthesized_type: $ => seq('(', $._type, ')'),

    type_arguments: $ => seq('<', list(choice(
      seq(optional('mut'), $._type),
      $._value,
    )), '>'),

    // The value of a generic argument: a comparison or a shift would end
    // the list.
    _value: $ => choice(
      $.identifier,
      $.integer_literal,
      $.boolean_literal,
      $.parenthesized_expression,
      alias($._value_unary, $.unary_expression),
      alias($._value_binary, $.binary_expression),
      alias($._value_call, $.call_expression),
    ),
    _value_unary: $ => prec(PREC.unary, seq(choice('-', '!'), $._value)),
    _value_binary: $ => choice(
      prec.left(PREC.add, seq($._value, choice('+', '-'), $._value)),
      prec.left(PREC.multiply, seq($._value, choice('*', '/', '%'), $._value)),
    ),
    _value_call: $ => prec(PREC.postfix,
                           seq(field('function', $.identifier), $.arguments)),

    // Statements

    block: $ => seq('{', repeat($._statement), '}'),

    _statement: $ => choice(
      $.block,
      $.let_statement,
      $.if_statement,
      $.while_statement,
      $.for_statement,
      $.where_statement,
      $.match_statement,
      $.return_statement,
      $.break_statement,
      $.continue_statement,
      $.unsafe_block,
      $.expression_statement,
    ),
    let_statement: $ => seq(
      'let',
      optional('mut'),
      field('name', $.identifier),
      optional(seq(':', field('type', $._type))),
      optional(seq('=', field('value', $._expression))),
      ';',
    ),
    if_statement: $ => seq(
      'if', field('condition', $._expression),
      field('consequence', $.block),
      optional(seq('else', field('alternative',
                                 choice($.block, $.if_statement)))),
    ),
    while_statement: $ => seq('while', field('condition', $._expression),
                              field('body', $.block)),
    where_statement: $ => seq(
      'where', field('mask', $._expression),
      field('consequence', $.block),
      optional(seq('else', field('alternative', $.block))),
    ),
    for_statement: $ => seq(
      optional('parallel'),
      repeat($.reduce_clause),
      'for', list1($.loop_range),
      field('body', $.block),
    ),
    reduce_clause: $ => seq(
      'reduce', '(',
      field('operator', choice('+', '*', '&', '|', '^', '&&', '||', 'min',
                               'max')),
      ':', list1($.identifier), ')',
    ),
    loop_range: $ => seq(
      field('variable', $.identifier),
      'in',
      field('from', $._expression),
      optional(seq(choice('..', '..='), field('to', $._expression),
                   optional(seq('step', field('step', $._expression))))),
    ),
    match_statement: $ => seq('match', field('value', $._expression),
                              '{', repeat($.match_arm), '}'),
    match_arm: $ => seq(field('pattern', $._pattern), '=>',
                        field('body', $.block), optional(',')),
    _pattern: $ => choice(
      $.wildcard,
      $.boolean_literal,
      alias($._negative, $.unary_expression),
      $.integer_literal,
      $.variant_pattern,
    ),
    wildcard: _ => '_',
    _negative: $ => seq('-', $.integer_literal),
    variant_pattern: $ => seq(
      field('enum', $.identifier), '::', field('variant', $.identifier),
      optional(seq('(', list(choice($.wildcard, $.identifier)), ')')),
    ),
    return_statement: $ => seq('return', optional($._expression), ';'),
    break_statement: _ => seq('break', ';'),
    continue_statement: _ => seq('continue', ';'),
    unsafe_block: $ => seq('unsafe', $.block),
    expression_statement: $ => seq($._expression, ';'),

    // Expressions

    _expression: $ => choice(
      $.identifier,
      $.integer_literal,
      $.float_literal,
      $.boolean_literal,
      $.string_literal,
      $.interpolated_string,
      $.scoped_identifier,
      $.turbofish,
      $.type_query,
      $.struct_literal,
      $.array_literal,
      $.lambda,
      $.parenthesized_expression,
      $.call_expression,
      $.index_expression,
      $.field_expression,
      $.unary_expression,
      $.cast_expression,
      $.binary_expression,
      $.ternary_expression,
      $.assignment_expression,
    ),

    _path: $ => choice($.identifier, $.scoped_identifier, $.turbofish),
    scoped_identifier: $ => seq(field('path', $._path), '::',
                                field('name', $.identifier)),
    turbofish: $ => seq(field('name', $._path), '::', $.type_arguments),
    type_query: $ => choice(
      seq('sizeof', '(', $._type, ')'),
      seq('is_copy', '<', $._type, '>'),
    ),

    struct_literal: $ => prec.dynamic(-1, seq(
      field('name', $._path),
      '{', list($.field_initializer), '}',
    )),
    field_initializer: $ => seq(field('name', $.identifier), ':',
                                field('value', $._expression)),

    array_literal: $ => seq('[', choice(
      list($._expression),
      seq(field('value', $._expression), ';', field('count', $._expression)),
    ), ']'),

    lambda: $ => prec.dynamic(1, seq(
      '[', list($.capture), ']',
      field('parameters', $.parameters),
      optional(seq('->', field('return_type', $._type))),
      field('body', $.block),
    )),
    capture: $ => seq(optional(seq('&', optional('mut'))), $.identifier),

    parenthesized_expression: $ => seq('(', $._expression, ')'),

    call_expression: $ => prec(PREC.postfix, seq(
      field('function', $._expression), $.arguments)),
    arguments: $ => seq('(', list($._expression), ')'),
    index_expression: $ => prec(PREC.postfix, seq(
      field('value', $._expression),
      '[', list(choice($._expression, $.range)), ']',
    )),
    range: $ => prec.right(seq(optional($._expression), '..',
                               optional($._expression))),
    field_expression: $ => prec(PREC.postfix, seq(
      field('value', $._expression), '.', field('field', $.identifier))),

    unary_expression: $ => prec(PREC.unary, seq(
      field('operator', choice('-', '!', '~', '*', 'try',
                               seq(choice('&', '&&'), optional('mut')))),
      $._expression,
    )),
    cast_expression: $ => prec.left(PREC.cast, seq(
      $._expression, 'as', field('type', $._type))),

    binary_expression: $ => choice(...[
      ['||', PREC.or],
      ['&&', PREC.and],
      ['==', PREC.equality],
      ['!=', PREC.equality],
      ['<', PREC.compare],
      ['<=', PREC.compare],
      ['>', PREC.compare],
      ['>=', PREC.compare],
      ['|', PREC.bitor],
      ['^', PREC.bitxor],
      ['&', PREC.bitand],
      ['<<', PREC.shift],
      ['>>', PREC.shift],
      ['+', PREC.add],
      ['-', PREC.add],
      ['*', PREC.multiply],
      ['/', PREC.multiply],
      ['%', PREC.multiply],
    ].map(([op, p]) => prec.left(p, seq(
      field('left', $._expression),
      field('operator', op),
      field('right', $._expression),
    )))),

    ternary_expression: $ => prec.right(PREC.ternary, seq(
      field('condition', $._expression), '?',
      field('consequence', $._expression), ':',
      field('alternative', $._expression),
    )),
    assignment_expression: $ => prec.right(PREC.assign, seq(
      field('left', $._expression),
      field('operator', choice('=', '+=', '-=', '*=', '/=', '%=', '&=', '|=',
                               '^=', '<<=', '>>=', '=>')),
      field('right', $._expression),
    )),

    // Tokens

    identifier: _ => /[A-Za-z_][A-Za-z0-9_]*/,
    boolean_literal: _ => choice('true', 'false'),
    // Any suffix is read, as by the lexer: the compiler names the wrong ones.
    integer_literal: _ => token(choice(
      /0[xX][0-9a-fA-F_]+([g-zG-Z][A-Za-z0-9_]*)?/,
      /0[bB][01_]+([A-Za-z][A-Za-z0-9_]*)?/,
      /[0-9][0-9_]*([A-Za-eg-zA-EG-Z][A-Za-z0-9_]*)?/,
    )),
    float_literal: _ => token(prec(1, choice(
      /[0-9][0-9_]*\.[0-9][0-9_]*([eE][+-]?[0-9]+)?([A-Za-z_][A-Za-z0-9_]*)?/,
      /[0-9][0-9_]*[eE][+-]?[0-9]+([A-Za-z_][A-Za-z0-9_]*)?/,
      /[0-9][0-9_]*f[A-Za-z0-9_]*/,
    ))),

    string_literal: $ => seq(
      '"',
      repeat(choice(
        alias(token.immediate(prec(1, /[^"\\\n]+/)), $.string_content),
        $.escape_sequence,
      )),
      token.immediate('"'),
    ),
    escape_sequence: _ => token.immediate(/\\(x[0-9a-fA-F]{2}|[^\n])/),

    interpolated_string: $ => seq(
      '$"',
      repeat(choice(
        alias(token.immediate(prec(1, /([^"\\\n{}]|\{\{|\}\})+/)),
              $.string_content),
        $.escape_sequence,
        $.interpolation,
      )),
      token.immediate('"'),
    ),
    interpolation: $ => seq(
      token.immediate('{'),
      $._expression,
      optional(seq(',', field('width', $.width))),
      optional(seq(':', field('format',
                              alias(token.immediate(/[^}"\n]+/), $.format)))),
      '}',
    ),
    width: _ => /-?[0-9]+/,
  },
});
