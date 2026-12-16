" A line is one level inside the bracket that holds it; a line that goes on
" from the one before has one level more.
if exists('b:did_indent')
  finish
endif
let b:did_indent = 1

setlocal indentexpr=SverdIndent()
setlocal indentkeys=0{,0},0),0],!^F,o,O
setlocal autoindent nosmartindent

let b:undo_indent = 'setlocal indentexpr< indentkeys< autoindent< smartindent<'

if exists('*SverdIndent')
  finish
endif

function! s:Code(lnum) abort
  return substitute(getline(a:lnum), '\s*//.*$', '', '')
endfunction

function! SverdIndent() abort
  let lnum = v:lnum
  call cursor(lnum, 1)
  let skip = 'synIDattr(synID(line("."), col("."), 1), "name") =~# '
        \ . '"Comment\\|String\\|Interp\\|Escape\\|Brace"'
  if synIDattr(synID(lnum, 1, 1), 'name') ==# 'sverdBlockComment'
        \ && getline(lnum - 1) !~# '\*/\s*$'
    return -1
  endif
  " The innermost bracket opened before this line and not closed.
  " Nothing is open across a brace closed in the first column.
  let [open, at] = [0, 0]
  let stop = max([1, search('^}', 'bnW'), lnum - 2000])
  for [b, e] in [['{', '}'], ['(', ')'], ['\[', '\]']]
    call cursor(lnum, 1)
    let [l, c] = searchpairpos(b, '', e, 'bnW', skip, stop)
    if l > open || (l == open && c > at)
      let [open, at] = [l, c]
    endif
  endfor
  if open == 0
    return 0
  endif
  if getline(lnum) =~# '^\s*[]})]'
    return indent(open)
  endif
  let level = indent(open) + shiftwidth()
  " The line before that has code, inside the same bracket.
  let prev = prevnonblank(lnum - 1)
  while prev > open && s:Code(prev) =~# '^\s*$'
    let prev = prevnonblank(prev - 1)
  endwhile
  if prev > open && getline(open)[at - 1] ==# '{'
        \ && s:Code(prev) !~# '[;{},]\s*$' && getline(lnum) !~# '^\s*//'
    return level + shiftwidth()
  endif
  return level
endfunction
