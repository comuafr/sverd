;;; sverd-ts-mode.el --- Major mode for Sverd  -*- lexical-binding: t; -*-

;; Package-Requires: ((emacs "29.1"))
;; Version: 0.1.0
;; Keywords: languages

;;; Commentary:

;; Colours, indentation and navigation from the tree-sitter grammar of
;; Sverd.  Once, `M-x treesit-install-language-grammar RET sverd RET'
;; builds the grammar with the C compiler of the machine.

;;; Code:

(require 'treesit)

(defgroup sverd nil
  "The Sverd language."
  :group 'languages)

(defcustom sverd-ts-mode-indent-offset 4
  "Width of one level of indentation."
  :type 'integer
  :safe #'integerp)

(add-to-list 'treesit-language-source-alist
             '(sverd "https://github.com/comuafr/sverd" nil
                     "editors/tree-sitter-sverd/src"))

(defvar sverd-ts-mode--syntax-table
  (let ((table (make-syntax-table)))
    (modify-syntax-entry ?_ "_" table)
    (modify-syntax-entry ?/ ". 124b" table)
    (modify-syntax-entry ?* ". 23n" table)
    (modify-syntax-entry ?\n "> b" table)
    (modify-syntax-entry ?\" "\"" table)
    (modify-syntax-entry ?\\ "\\" table)
    (dolist (c '(?+ ?- ?= ?% ?< ?> ?& ?| ?^ ?! ?~ ??))
      (modify-syntax-entry c "." table))
    table))

(defconst sverd-ts-mode--keywords
  '("as" "break" "concept" "const" "continue" "else" "enum" "extern" "fn"
    "for" "if" "impl" "import" "in" "let" "match" "module" "mut" "parallel"
    "pub" "reduce" "requires" "return" "step" "struct" "try" "type" "unsafe"
    "where" "while" "operator" "sizeof" "is_copy"))

(defun sverd-ts-mode--font-lock ()
  "The rules of `treesit-font-lock-settings'."
  (treesit-font-lock-rules
   :language 'sverd :feature 'comment
   '([(line_comment) (block_comment)] @font-lock-comment-face)

   :language 'sverd :feature 'string
   '((string_literal) @font-lock-string-face
     (interpolated_string ["$\"" "\"" (string_content)] @font-lock-string-face)
     (format) @font-lock-string-face)

   :language 'sverd :feature 'escape :override t
   '((escape_sequence) @font-lock-escape-face
     (interpolation ["{" "}"] @font-lock-misc-punctuation-face))

   :language 'sverd :feature 'keyword
   `([,@sverd-ts-mode--keywords] @font-lock-keyword-face)

   :language 'sverd :feature 'attribute
   '((attribute name: (identifier) @font-lock-preprocessor-face))

   :language 'sverd :feature 'definition
   '((function_definition name: (_) @font-lock-function-name-face)
     (function_declaration name: (_) @font-lock-function-name-face)
     (struct_definition name: (identifier) @font-lock-type-face)
     (enum_definition name: (identifier) @font-lock-type-face)
     (concept_definition name: (identifier) @font-lock-type-face)
     (constant_definition name: (identifier) @font-lock-constant-face)
     (variant_declaration name: (identifier) @font-lock-constant-face)
     (parameter name: (identifier) @font-lock-variable-name-face)
     (let_statement name: (identifier) @font-lock-variable-name-face)
     (loop_range variable: (identifier) @font-lock-variable-name-face)
     (field_declaration name: (identifier) @font-lock-property-name-face))

   :language 'sverd :feature 'type
   '((_ type: (identifier) @font-lock-type-face)
     (_ return_type: (identifier) @font-lock-type-face)
     (_ bound: (identifier) @font-lock-type-face)
     (_ element: (identifier) @font-lock-type-face)
     (impl_block for: (identifier) @font-lock-type-face)
     (constraint parameter: (identifier) @font-lock-type-face)
     (type_parameter name: (identifier) @font-lock-type-face)
     (associated_type (identifier) @font-lock-type-face)
     (generic_type name: (identifier) @font-lock-type-face)
     (scoped_type (identifier) @font-lock-type-face)
     (type_arguments (identifier) @font-lock-type-face)
     (reference_type (identifier) @font-lock-type-face)
     (pointer_type (identifier) @font-lock-type-face)
     (function_type (identifier) @font-lock-type-face)
     (parenthesized_type (identifier) @font-lock-type-face)
     (variant_declaration (identifier) @font-lock-type-face)
     (type_query (identifier) @font-lock-type-face)
     (struct_literal name: (identifier) @font-lock-type-face)
     (scoped_identifier path: (identifier) @font-lock-type-face)
     (variant_pattern enum: (identifier) @font-lock-type-face)
     (variant_pattern variant: (identifier) @font-lock-constant-face))

   :language 'sverd :feature 'function
   '((call_expression function: (identifier) @font-lock-function-call-face)
     (call_expression
      function: (field_expression
                 field: (identifier) @font-lock-function-call-face))
     (call_expression
      function: (scoped_identifier
                 name: (identifier) @font-lock-function-call-face))
     (call_expression
      function: (turbofish
                 name: (identifier) @font-lock-function-call-face)))

   :language 'sverd :feature 'constant
   '([(boolean_literal) (wildcard)] @font-lock-constant-face)

   :language 'sverd :feature 'number
   '([(integer_literal) (float_literal) (width)] @font-lock-number-face)

   :language 'sverd :feature 'property
   '((field_expression field: (identifier) @font-lock-property-use-face)
     (field_initializer
      name: (identifier) @font-lock-property-use-face))))

(defvar sverd-ts-mode--indent-rules
  '((sverd
     ((parent-is "source_file") column-0 0)
     ((node-is "}") parent-bol 0)
     ((node-is ")") parent-bol 0)
     ((node-is "]") parent-bol 0)
     ((parent-is "block_comment") no-indent 0)
     ((parent-is "block") parent-bol sverd-ts-mode-indent-offset)
     (no-node parent-bol 0)
     (catch-all parent-bol sverd-ts-mode-indent-offset))))

(defun sverd-ts-mode--name (node)
  "The name of the definition NODE."
  (treesit-node-text
   (or (treesit-node-child-by-field-name node "name")
       (treesit-node-child-by-field-name node "type"))
   t))

;;;###autoload
(define-derived-mode sverd-ts-mode prog-mode "Sverd"
  "Major mode for Sverd, on tree-sitter."
  :syntax-table sverd-ts-mode--syntax-table
  (setq-local comment-start "// "
              comment-end ""
              comment-start-skip "\\(?://+\\|/\\*+\\)\\s-*"
              indent-tabs-mode nil)
  (when (treesit-ready-p 'sverd)
    (treesit-parser-create 'sverd)
    (setq-local treesit-font-lock-settings (sverd-ts-mode--font-lock)
                treesit-font-lock-feature-list
                '((comment definition)
                  (keyword string type attribute)
                  (constant number escape function)
                  (property))
                treesit-simple-indent-rules sverd-ts-mode--indent-rules
                treesit-defun-type-regexp
                (rx (or "function_definition" "struct_definition"
                        "enum_definition" "concept_definition" "impl_block"))
                treesit-defun-name-function #'sverd-ts-mode--name
                treesit-simple-imenu-settings
                '(("Function" "\\`function_definition\\'" nil nil)
                  ("Struct" "\\`struct_definition\\'" nil nil)
                  ("Enum" "\\`enum_definition\\'" nil nil)
                  ("Concept" "\\`concept_definition\\'" nil nil)))
    (treesit-major-mode-setup)))

;;;###autoload
(add-to-list 'auto-mode-alist '("\\.sverd\\'" . sverd-ts-mode))

(provide 'sverd-ts-mode)
;;; sverd-ts-mode.el ends here
