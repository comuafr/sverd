" Vim syntax file for Sverd. The keywords are those of
" include/sverd/Lex/Token.h: editors/check.py compares them.
if exists('b:current_syntax')
  finish
endif

syn case match

syn keyword sverdKeyword let mut const struct enum impl concept requires where
syn keyword sverdKeyword pub extern as in type kernel fn
syn keyword sverdInclude import module
syn keyword sverdUnsafe unsafe
syn keyword sverdConditional if else match
syn keyword sverdRepeat for while parallel reduce step
syn keyword sverdStatement return break continue try
syn keyword sverdBoolean true false
syn keyword sverdType bool i8 i16 i32 i64 isize u8 u16 u32 u64 usize f32 f64

syn match sverdCall /\<\h\w*\ze\s*(/
syn match sverdCall /\<\h\w*\ze::</
syn match sverdTypeName /\<\u\w*\>/
syn match sverdFunction /\%(\<fn\s\+\)\@<=\h\w*/
syn match sverdOperatorDef /\<operator\ze\s*[^A-Za-z0-9_ (]/
syn match sverdNumber /\<\d[0-9_]*\%(\a\w*\)\?/
syn match sverdNumber /\<0[xX][0-9a-fA-F_]\+\%([iu]\w*\)\?/
syn match sverdNumber /\<0[bB][01_]\+\%([iu]\w*\)\?/
syn match sverdFloat /\<\d[0-9_]*\.\d[0-9_]*\%([eE][+-]\?\d\+\)\?\%(f\d\+\)\?/
syn match sverdFloat /\<\d[0-9_]*[eE][+-]\?\d\+\%(f\d\+\)\?/
syn match sverdFloat /\<\d[0-9_]*f\d\+/

syn match sverdAttribute /\[\[\s*\h\w*\%((.\{-})\)\?\s*\]\]/

syn match sverdEscape contained /\\\%(x\x\x\|.\)/
syn region sverdString start=/"/ skip=/\\./ end=/"/ end=/$/ contains=sverdEscape,@Spell oneline
syn match sverdBrace contained /{{\|}}/
syn region sverdHole contained matchgroup=sverdHoleEdge start=/{{\@!/ end=/}/ contains=TOP oneline
syn region sverdInterp start=/\$"/ skip=/\\./ end=/"/ end=/$/ contains=sverdEscape,sverdBrace,sverdHole,@Spell oneline

syn keyword sverdTodo contained TODO FIXME XXX NOTE
syn match sverdComment +//.*$+ contains=sverdTodo,@Spell
" Block comments nest.
syn region sverdBlockComment start=+/\*+ end=+\*/+ contains=sverdBlockComment,sverdTodo,@Spell fold

syn sync minlines=200

hi def link sverdKeyword Keyword
hi def link sverdInclude Include
hi def link sverdUnsafe Exception
hi def link sverdConditional Conditional
hi def link sverdRepeat Repeat
hi def link sverdStatement Statement
hi def link sverdBoolean Boolean
hi def link sverdType Type
hi def link sverdTypeName Type
hi def link sverdCall Function
hi def link sverdFunction Function
hi def link sverdOperatorDef Keyword
hi def link sverdNumber Number
hi def link sverdFloat Float
hi def link sverdAttribute PreProc
hi def link sverdEscape SpecialChar
hi def link sverdString String
hi def link sverdInterp String
hi def link sverdBrace SpecialChar
hi def link sverdHoleEdge Delimiter
hi def link sverdTodo Todo
hi def link sverdComment Comment
hi def link sverdBlockComment Comment

let b:current_syntax = 'sverd'
