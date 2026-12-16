#!/usr/bin/env python3
"""Checks the editor files against the compiler.

  editors/check.py                      keywords, and Vim's colours if vim is there
  editors/check.py --sverdc build/sverdc --node-modules <dir>
                                        the Tree-sitter parser is the one its
                                        grammar gives and reads every file that
                                        sverdc reads; the colours of Tree-sitter
                                        and of VS Code

<dir> holds tree-sitter-cli, vscode-textmate and vscode-oniguruma.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
GRAMMAR = os.path.join(HERE, "tree-sitter-sverd")
SAMPLE = os.path.join(HERE, "test.sverd")

# In test.sverd: the line, the text on it, and what it must be in each editor
# (Vim group, start of the TextMate scope, Tree-sitter capture).
EXPECTED = [
    (2, "import", "sverdInclude", "keyword.control.import", "keyword"),
    (3, "nests", "sverdBlockComment", "comment.block", "comment"),
    (3, "still", "sverdBlockComment", "comment.block", "comment"),
    (4, "struct", "sverdKeyword", "storage.type", "keyword"),
    (4, "Pair", "sverdTypeName", "entity.name.type", "type"),
    (4, "f64", "sverdType", "support.type.primitive", "type.builtin"),
    (6, "inline", "sverdAttribute", "entity.other.attribute-name", "attribute"),
    (6, "area", "sverdFunction", "entity.name.function", "function"),
    (8, "return", "sverdStatement", "keyword.control", "keyword"),
    (8, "3.14", "sverdFloat", "constant.numeric.float", "number"),
    (12, "operator", "sverdOperatorDef", "keyword.other", "keyword"),
    (13, "1e-3", "sverdFloat", "constant.numeric.float", "number"),
    (16, "new", "sverdCall", "entity.name.function", "function"),
    (18, "parallel", "sverdRepeat", "keyword.control", "keyword"),
    (18, "for", "sverdRepeat", "keyword.control", "keyword"),
    (19, "println", "sverdCall", "entity.name.function", "function"),
    (19, "8", "sverdNumber", "constant.numeric.integer", "number"),
    (19, "ok", "sverdInterp", "string.interpolated", "string"),
    (19, "}}", "sverdBrace", "constant.character.escape", "string"),
    (19, "\\n", "sverdEscape", "constant.character.escape", "string.escape"),
    (20, "return", "sverdStatement", "keyword.control", "keyword"),
    (20, "0x1F", "sverdNumber", "constant.numeric.hex", "number"),
]

errors = []


def places():
    lines = open(SAMPLE).read().split("\n")
    for line, text, *want in EXPECTED:
        yield line, lines[line - 1].index(text), text, want


def compare(editor, line, text, got, ok):
    if not ok:
        errors.append(f"{editor}: line {line}, '{text}' is '{got}'")


def keywords():
    token = open(os.path.join(ROOT, "include/sverd/Lex/Token.h")).read()
    part = token[token.index("define SVERD_KEYWORDS"):
                 token.index("define SVERD_PUNCTUATORS")]
    words = set(re.findall(r'X\(\w+,\s*"(\w+)"\)', part))
    assert len(words) > 30, "the keywords of Token.h were not read"
    vim = set()
    for l in open(os.path.join(HERE, "vim/syntax/sverd.vim")):
        if l.startswith("syn keyword"):
            vim |= set(l.split()[3:])
    tm = open(os.path.join(HERE, "vscode/syntaxes/sverd.tmLanguage.json"))
    tm = set(re.findall(r"\w+", json.dumps(
        json.load(tm)["repository"]["keywords"]).replace("\\b", " ")))
    grammar = set(re.findall(r"'(\w+)'",
                             open(os.path.join(GRAMMAR, "grammar.js")).read()))
    for name, has in (("vim", vim), ("vscode", tm), ("tree-sitter", grammar)):
        if words - has:
            errors.append(f"{name}: missing keywords {sorted(words - has)}")


def vim():
    if not shutil.which("vim"):
        print("vim is not installed: its colours are not checked")
        return
    with tempfile.TemporaryDirectory() as tmp:
        out, script = os.path.join(tmp, "out"), os.path.join(tmp, "s.vim")
        with open(script, "w") as f:
            f.write(f"set nocompatible rtp^={HERE}/vim\n"
                    "filetype plugin indent on\nsyntax on\n"
                    f"edit {SAMPLE}\nlet r = [&filetype]\n")
            for line, col, _, _ in places():
                f.write(f"call add(r, synIDattr(synID({line}, {col + 1}, 1), "
                        "'name'))\n")
            f.write(f"call writefile(r, '{out}')\nqa!\n")
        subprocess.run(["vim", "-u", script, "-es", "-N", "-i", "NONE"],
                       stdin=subprocess.DEVNULL, timeout=60)
        if not os.path.exists(out):
            errors.append("vim: the script failed")
            return
        got = open(out).read().split("\n")
    compare("vim", 0, "filetype", got[0], got[0] == "sverd")
    for (line, _, text, want), g in zip(places(), got[1:]):
        compare("vim", line, text, g, g == want[0])


TEXTMATE = """
const fs = require('fs'), path = require('path');
const [modules, grammar, sample] = process.argv.slice(1);
const vsctm = require(path.join(modules, 'vscode-textmate'));
const onig = require(path.join(modules, 'vscode-oniguruma'));
const wasm = fs.readFileSync(
    path.join(modules, 'vscode-oniguruma/release/onig.wasm')).buffer;
const lib = onig.loadWASM(wasm).then(() => ({
  createOnigScanner: p => new onig.OnigScanner(p),
  createOnigString: s => new onig.OnigString(s)}));
new vsctm.Registry({onigLib: lib, loadGrammar: async () =>
  vsctm.parseRawGrammar(fs.readFileSync(grammar, 'utf8'), grammar)})
.loadGrammar('source.sverd').then(g => {
  let stack = vsctm.INITIAL;
  const out = [];
  for (const line of fs.readFileSync(sample, 'utf8').split('\\n')) {
    const r = g.tokenizeLine(line, stack);
    stack = r.ruleStack;
    out.push(r.tokens.map(t => [t.startIndex, t.endIndex, t.scopes]));
  }
  console.log(JSON.stringify(out));
});
"""


def textmate(modules):
    r = subprocess.run(
        ["node", "-e", TEXTMATE, "--", modules,
         os.path.join(HERE, "vscode/syntaxes/sverd.tmLanguage.json"), SAMPLE],
        capture_output=True, text=True)
    if r.returncode:
        errors.append("vscode: " + r.stderr)
        return
    lines = json.loads(r.stdout)
    for line, col, text, want in places():
        scopes = next(s for b, e, s in lines[line - 1] if b <= col < e)
        compare("vscode", line, text, " ".join(scopes),
                any(s.startswith(want[1]) for s in scopes))


def tree_sitter(modules, sverdc):
    cli = os.path.join(modules, ".bin/tree-sitter")
    run = lambda *a, **k: subprocess.run([cli, *a], capture_output=True,
                                         text=True, cwd=GRAMMAR, **k)
    with tempfile.TemporaryDirectory() as tmp:
        r = run("generate", "--abi", "14", "--output", tmp)
        if r.returncode:
            errors.append("tree-sitter: " + r.stderr)
            return
        for name in ("parser.c", "node-types.json", "grammar.json"):
            if (open(os.path.join(tmp, name)).read() !=
                    open(os.path.join(GRAMMAR, "src", name)).read()):
                errors.append(f"tree-sitter: src/{name} is not up to date: "
                              "run 'tree-sitter generate --abi 14'")
        # Every file that the compiler reads is read without an error.
        files = subprocess.run(["git", "ls-files", "*.sverd"], cwd=ROOT,
                               capture_output=True, text=True).stdout.split()
        def reads(f):
            return subprocess.run([sverdc, "--emit-ast", f, "-o", os.devnull],
                                  cwd=ROOT, capture_output=True).returncode == 0
        with ThreadPoolExecutor() as pool:
            files = [os.path.join(ROOT, f)
                     for f, ok in zip(files, pool.map(reads, files)) if ok]
        if len(files) < 1000:
            errors.append(f"sverdc reads only {len(files)} files")
        paths = os.path.join(tmp, "paths")
        open(paths, "w").write("\n".join(files) + "\n")
        r = run("parse", "-q", "--paths", paths)
        bad = [l for l in r.stdout.split("\n") if "ERROR" in l or "MISSING" in l]
        if bad or r.returncode:
            errors.append("tree-sitter: files not read:\n" +
                          "\n".join(bad[:20] or [r.stderr]))
        print(f"tree-sitter: {len(files)} files read")
    if run("query", "queries/folds.scm", SAMPLE).returncode:
        errors.append("tree-sitter: queries/folds.scm is not valid")
    r = run("query", "queries/highlights.scm", SAMPLE)
    if r.returncode:
        errors.append("tree-sitter: " + r.stderr)
        return
    # The last pattern that matches a node gives its colour.
    found = {}
    pattern = -1
    for l in r.stdout.split("\n"):
        if m := re.match(r"\s*pattern: (\d+)", l):
            pattern = int(m[1])
        elif m := re.match(r"\s*capture: \d+ - ([\w.]+), start: \((\d+), "
                           r"(\d+)\), end: \((\d+), (\d+)\)", l):
            b, e = (int(m[2]), int(m[3])), (int(m[4]), int(m[5]))
            found.setdefault((b, e), []).append((pattern, m[1]))
    for line, col, text, want in places():
        at = (line - 1, col)
        inside = [k for k in found if k[0] <= at < k[1]]
        k = max(inside, key=lambda k: (k[0], (-k[1][0], -k[1][1])),
                default=None)
        got = max(found[k])[1] if k else ""
        compare("tree-sitter", line, text, got, got == want[2])


p = argparse.ArgumentParser()
p.add_argument("--sverdc")
p.add_argument("--node-modules")
args = p.parse_args()
keywords()
vim()
if args.node_modules:
    modules = os.path.abspath(args.node_modules)
    textmate(modules)
    tree_sitter(modules, os.path.abspath(args.sverdc))
for e in errors:
    print("error: " + e)
print("editors: " + (f"{len(errors)} errors" if errors else "all agree"))
sys.exit(bool(errors))
