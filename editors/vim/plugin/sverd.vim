" The language server of Sverd, sverd-lsp: errors, completion, the arguments
" of a call, navigation, through vim-lsp
" (https://github.com/prabirshrestha/vim-lsp) when it is there.
"
" In a Sverd file, unless they are mapped already:
"   K       what the name under the cursor is
"   gd      where it is declared (CTRL-] too, and CTRL-T comes back)
"   gr      where it is used
"   <leader>rn  gives it another name, in every file of the program
"   <leader>ef  (what is selected) makes a function of the statements or of
"               the expression
"
"   g:sverd_lsp       the server (default: the one built in the repository
"                     this directory belongs to, else the one in $PATH)
"   g:sverd_lsp_args  its arguments, as ['-I', 'lib']
"   g:sverd_lsp = ''  no server
if exists('g:loaded_sverd')
  finish
endif
let g:loaded_sverd = 1

" editors/vim/plugin/sverd.vim, links resolved: the repository is above.
let s:root = fnamemodify(resolve(expand('<sfile>:p:h:h')), ':h:h')

function! SverdServer() abort
  if exists('g:sverd_lsp')
    return g:sverd_lsp
  endif
  " Built in the repository, or installed: this directory is then
  " share/sverd/editors/vim, next to bin.
  for l:server in [s:root . '/build/sverd-lsp', s:root . '/../../bin/sverd-lsp']
    if executable(l:server)
      return resolve(l:server)
    endif
  endfor
  return exepath('sverd-lsp')
endfunction

" The files that may use what the current one declares: the repository it is
" in, else its directory.
function! s:program() abort
  let l:file = expand('%:p:h')
  let l:git = finddir('.git', l:file . ';')
  return empty(l:git) ? l:file : fnamemodify(l:git, ':p:h:h')
endfunction

function! s:register() abort
  let l:server = SverdServer()
  if empty(l:server)
    return
  endif
  call lsp#register_server({
        \ 'name': 'sverd-lsp',
        \ 'cmd': [l:server] + get(g:, 'sverd_lsp_args', []),
        \ 'allowlist': ['sverd'],
        \ 'root_uri': {_ -> lsp#utils#path_to_uri(s:program())},
        \ })
endfunction

function! s:enabled() abort
  if &filetype !=# 'sverd'
    return
  endif
  " CTRL-X CTRL-O completes.
  setlocal omnifunc=lsp#complete
  if exists('+tagfunc')
    setlocal tagfunc=lsp#tagfunc
  endif
  if empty(maparg('K', 'n'))
    nmap <buffer> K <plug>(lsp-hover)
  endif
  if empty(maparg('gd', 'n'))
    nmap <buffer> gd <plug>(lsp-definition)
  endif
  if empty(maparg('gr', 'n'))
    nmap <buffer> gr <plug>(lsp-references)
  endif
  if empty(maparg('<leader>rn', 'n'))
    nmap <buffer> <leader>rn <plug>(lsp-rename)
  endif
  if empty(maparg('<leader>ef', 'x'))
    xnoremap <buffer> <leader>ef :LspCodeAction refactor.extract<CR>
  endif
endfunction

augroup sverd_lsp
  autocmd!
  autocmd User lsp_setup call s:register()
  autocmd User lsp_buffer_enabled call s:enabled()
augroup END
