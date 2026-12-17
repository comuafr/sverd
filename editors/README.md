# Sverd dans les éditeurs

Coloration syntaxique et indentation (M9 du plan), et le serveur de langage `build/sverd-lsp` : les erreurs de `sverdc` à la frappe, l'autocomplétion, l'aide sur les arguments d'un appel, la navigation (ce qu'est un nom, où il est déclaré et utilisé, dans un module importé, `std/` et le prélude aussi), le renommage et l'extraction de fonction (`-I <répertoire>` comme `sverdc`). La documentation montrée est le commentaire qui précède la déclaration : `///`, ou `//` dans le fichier ouvert. Une ligne ``- `nom`: ...`` de ce commentaire est celle de l'argument `nom`. Dans les commandes, `<sverd>` est le chemin de ce dépôt, où le serveur est construit avec le compilateur (`cmake --build build`). Avec une archive installée dans `~/.local`, lire `~/.local/share/sverd/editors` au lieu de `<sverd>/editors`, et `~/.local/bin/sverd-lsp` au lieu de `<sverd>/build/sverd-lsp`.

## Vim

```bash
mkdir -p ~/.vim/pack/sverd/start && ln -s <sverd>/editors/vim ~/.vim/pack/sverd/start/sverd
```

Il faut `syntax on` et `filetype plugin indent on` dans `~/.vimrc`.

Pour les erreurs et l'autocomplétion, Vim a besoin d'un client LSP, [vim-lsp](https://github.com/prabirshrestha/vim-lsp) (Vim 8.1.1035 ou plus récent) :

```bash
git clone https://github.com/prabirshrestha/vim-lsp ~/.vim/pack/lsp/start/vim-lsp
```

`plugin/sverd.vim` lui donne le serveur, trouvé par le lien ci-dessus ; `Ctrl-X Ctrl-O` complète. Une proposition sélectionnée ouvre à côté de la liste sa signature et sa documentation (Vim 8.2 ou plus récent). Pour des propositions à la frappe, ajouter [asyncomplete.vim](https://github.com/prabirshrestha/asyncomplete.vim) et [asyncomplete-lsp.vim](https://github.com/prabirshrestha/asyncomplete-lsp.vim) de la même façon.

Après `f(`, `x.f(` et chaque virgule, une fenêtre au-dessus du curseur donne la signature, l'argument en cours et la documentation ; la liste au-dessous propose ce qui est du type attendu, écrit comme il se passe (`&p`, `a.view()`, `Trans::None`). Elle se ferme dès qu'on écrit l'argument, et revient à la virgule. En mode normal, sauf si ces touches ont déjà un usage : `K` montre ce qu'est le nom sous le curseur, `gd` va où il est déclaré, `Ctrl-]` aussi, et `Ctrl-T` en revient. La déclaration d'un nom du prélude s'ouvre dans `build/prelude.sverd`, une copie que le compilateur écrit : la modifier ne change rien.

`gr` donne les usages du nom, dans tous les fichiers du dépôt qui voient sa déclaration, et `<leader>rn` (`\rn` par défaut) le renomme partout (`:LspReferences`, `:LspRename`). Le programme renommé est analysé avant d'être écrit : si un nom devait en désigner un autre, ou une erreur apparaître, rien n'est changé et la raison est dite. Les autres fichiers changés sont ouverts sans être enregistrés : `:wa`. `:LspDocumentSymbol` donne le plan du fichier.

En mode visuel, `<leader>ef` (`\ef`, ou `:LspCodeAction refactor.extract`) fait une fonction de ce qui est sélectionné : des instructions entières, ou une expression. Les variables utilisées deviennent ses paramètres (par valeur, `&T`, `&mut T` ou vue), celle qui sert à la suite est rendue, un `try` reste un `try`. La fonction s'appelle `extracted` : `<leader>rn` sur ce nom la renomme. Là aussi le programme obtenu est analysé d'abord, moves compris ; quand c'est impossible (deux valeurs à rendre, un `return` au milieu, un `break` d'une boucle qui n'est pas dans la sélection, un destructeur qui passerait plus tôt), la raison est dite.

Réglages, dans `~/.vimrc` :

```vim
let g:sverd_lsp = '/ailleurs/sverd-lsp'       " un autre serveur ('' : aucun)
let g:sverd_lsp_args = ['-I', '/mes/modules'] " ses arguments
```

## Neovim

Les fichiers de Vim marchent aussi, dans `~/.local/share/nvim/site/pack/sverd/start/`. Avec la grammaire Tree-sitter en plus, plus précise (un compilateur C suffit) :

```bash
cd <sverd>/editors/tree-sitter-sverd
mkdir -p ~/.config/nvim/parser ~/.config/nvim/queries/sverd
cc -shared -fPIC -O2 -Isrc src/parser.c src/scanner.c -o ~/.config/nvim/parser/sverd.so
cp queries/*.scm ~/.config/nvim/queries/sverd/
```

et dans `init.lua` :

```lua
vim.filetype.add({ extension = { sverd = 'sverd' } })
vim.api.nvim_create_autocmd('FileType', {
  pattern = 'sverd',
  callback = function() vim.treesitter.start() end,
})
```

Le serveur, avec le client de Neovim (0.11 ou plus récent) :

```lua
vim.lsp.config('sverd', { cmd = { '<sverd>/build/sverd-lsp' }, filetypes = { 'sverd' } })
vim.lsp.enable('sverd')
vim.api.nvim_create_autocmd('LspAttach', {
  callback = function(a)
    vim.lsp.completion.enable(true, a.data.client_id, a.buf, { autotrigger = true })
  end,
})
```

Cette configuration n'a pas encore été essayée.

## Emacs (29 ou plus récent)

```elisp
(add-to-list 'load-path "<sverd>/editors/emacs")
(require 'sverd-ts-mode)
```

puis une fois `M-x treesit-install-language-grammar RET sverd RET`, qui compile la grammaire.

Le serveur, avec `eglot` (`M-x eglot` dans un fichier Sverd, `C-M-i` complète) ; pas encore essayé :

```elisp
(with-eval-after-load 'eglot
  (add-to-list 'eglot-server-programs
               '(sverd-ts-mode . ("<sverd>/build/sverd-lsp"))))
```

## VS Code

Installé depuis une archive :

```bash
code --force --install-extension ~/.local/share/sverd/editors/sverd.vsix
```

Depuis le dépôt :

```bash
ln -s <sverd>/editors/vscode ~/.vscode/extensions/comuafr.sverd-0.4.0
```

puis relancer VS Code (retirer d'abord un ancien lien `comuafr.sverd-*`). L'extension (`extension.js`, sans dépendance) lance le serveur du dépôt où mène le lien, sinon celui du `PATH`, de `~/.local/bin` ou de `/usr/local/bin` ; les réglages `sverd.server.path` et `sverd.server.arguments` en donnent un autre et ses arguments, la commande « Sverd: Restart the language server » le relance. L'aide sur les arguments, le survol et « Aller à la définition » (`F12`) sont ceux de l'éditeur. Le fichier `.vsix` est fait par `tools/package_vscode.py` (`build/sverd.vsix`).

## Changer la grammaire

`tree-sitter-sverd/grammar.js` est la référence ; elle suit `lib/Parse/Parser.cpp`. Après un changement :

```bash
npm install --prefix <outils> tree-sitter-cli@0.27.3 vscode-textmate@9.4.1 vscode-oniguruma@2.0.1
cd tree-sitter-sverd && <outils>/node_modules/.bin/tree-sitter generate --abi 14
../check.py --sverdc ../../build/sverdc --node-modules <outils>/node_modules
```

`check.py` vérifie que tout fichier que `sverdc` lit est lu par la grammaire, que chaque mot-clé du compilateur est connu partout, et les couleurs de `test.sverd` dans chaque éditeur.
