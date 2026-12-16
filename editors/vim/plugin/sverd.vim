" The language server of Sverd, sverd-lsp: errors and completion, through
" vim-lsp (https://github.com/prabirshrestha/vim-lsp) when it is there.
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
  let l:built = s:root . '/build/sverd-lsp'
  return executable(l:built) ? l:built : exepath('sverd-lsp')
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
        \ })
endfunction

augroup sverd_lsp
  autocmd!
  autocmd User lsp_setup call s:register()
  " CTRL-X CTRL-O completes.
  autocmd User lsp_buffer_enabled if &filetype ==# 'sverd' | setlocal omnifunc=lsp#complete | endif
augroup END
