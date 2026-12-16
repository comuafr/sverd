# Sverd dans les éditeurs

Coloration syntaxique et indentation (M9 du plan). Le serveur de langage, `build/sverd-lsp`, donne déjà les erreurs de `sverdc` à un client LSP (`-I <répertoire>` comme `sverdc`) ; aucun éditeur n'est encore configuré ici pour le lancer. La navigation et l'autocomplétion viendront ensuite. Dans les commandes, `<sverd>` est le chemin de ce dépôt.

## Vim

```bash
mkdir -p ~/.vim/pack/sverd/start && ln -s <sverd>/editors/vim ~/.vim/pack/sverd/start/sverd
```

Il faut `syntax on` et `filetype plugin indent on` dans `~/.vimrc`.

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

## Emacs (29 ou plus récent)

```elisp
(add-to-list 'load-path "<sverd>/editors/emacs")
(require 'sverd-ts-mode)
```

puis une fois `M-x treesit-install-language-grammar RET sverd RET`, qui compile la grammaire.

## VS Code

```bash
ln -s <sverd>/editors/vscode ~/.vscode/extensions/comuafr.sverd-0.1.0
```

puis relancer VS Code. Pour un fichier `.vsix` : `npx @vscode/vsce package` dans `editors/vscode`.

## Changer la grammaire

`tree-sitter-sverd/grammar.js` est la référence ; elle suit `lib/Parse/Parser.cpp`. Après un changement :

```bash
npm install --prefix <outils> tree-sitter-cli@0.27.3 vscode-textmate@9.4.1 vscode-oniguruma@2.0.1
cd tree-sitter-sverd && <outils>/node_modules/.bin/tree-sitter generate --abi 14
../check.py --sverdc ../../build/sverdc --node-modules <outils>/node_modules
```

`check.py` vérifie que tout fichier que `sverdc` lit est lu par la grammaire, que chaque mot-clé du compilateur est connu partout, et les couleurs de `test.sverd` dans chaque éditeur.
