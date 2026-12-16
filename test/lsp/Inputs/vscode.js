// Runs the VS Code extension with a stand-in for the editor, against the
// real server: opens a file, completes, asks for the arguments of a call and
// for what a name is, makes an error, closes.
'use strict';
const Module = require('module');
const assert = require('assert');
const path = require('path');
const [extension, server] = process.argv.slice(2);

const on = {};
const event = name => f => { on[name] = f; return { dispose() {} }; };
const shown = new Map();
let provider, signatures, hover, definition, references, highlights, renaming, symbols,
    actions;
class Range { constructor(...at) { this.at = at; } }
const vscode = {
  Range,
  Uri: { parse: s => ({ toString: () => s, scheme: 'file' }) },
  Diagnostic: class {
    constructor(range, message, severity) {
      Object.assign(this, { range, message, severity });
    }
  },
  DiagnosticRelatedInformation: class {},
  Location: class {
    constructor(uri, range) { Object.assign(this, { uri, range }); }
  },
  SignatureHelp: class {},
  SignatureInformation: class {
    constructor(label, documentation) {
      Object.assign(this, { label, documentation });
    }
  },
  ParameterInformation: class {
    constructor(label, documentation) {
      Object.assign(this, { label, documentation });
    }
  },
  DocumentHighlight: class { constructor(range) { this.range = range; } },
  DocumentSymbol: class {
    constructor(name, detail, kind, range, selectionRange) {
      Object.assign(this, { name, detail, kind, range, selectionRange });
    }
  },
  WorkspaceEdit: class {
    constructor() { this.edits = []; }
    replace(uri, range, text) {
      this.edits.push([uri.toString(), range.at, text]);
    }
  },
  Position: class {
    constructor(line, character) { Object.assign(this, { line, character }); }
  },
  CodeAction: class {
    constructor(title, kind) { Object.assign(this, { title, kind }); }
  },
  CodeActionKind: {
    RefactorExtract: { append: s => ({ value: `refactor.extract.${s}` }) }
  },
  Hover: class { constructor(contents) { this.contents = contents; } },
  CompletionItem: class {
    constructor(label, kind) { Object.assign(this, { label, kind }); }
  },
  CompletionList: class {
    constructor(items, isIncomplete) {
      Object.assign(this, { items, isIncomplete });
    }
  },
  MarkdownString: class { constructor(value) { this.value = value; } },
  window: {
    createOutputChannel: () => ({
      append: s => process.stderr.write(s),
      appendLine: s => console.error(s)
    }),
    showWarningMessage: m => { throw new Error(m); }
  },
  languages: {
    createDiagnosticCollection: () => ({
      set: (uri, list) => shown.set(uri.toString(), list),
      clear: () => shown.clear()
    }),
    registerCompletionItemProvider: (_selector, p) => { provider = p; },
    registerSignatureHelpProvider: (_selector, p) => { signatures = p; },
    registerHoverProvider: (_selector, p) => { hover = p; },
    registerDefinitionProvider: (_selector, p) => { definition = p; },
    registerReferenceProvider: (_selector, p) => { references = p; },
    registerDocumentHighlightProvider: (_selector, p) => { highlights = p; },
    registerRenameProvider: (_selector, p) => { renaming = p; },
    registerDocumentSymbolProvider: (_selector, p) => { symbols = p; },
    registerCodeActionsProvider: (_selector, p) => { actions = p; }
  },
  commands: { registerCommand: (_name, f) => event('restart')(f) },
  workspace: {
    textDocuments: [],
    getConfiguration: () => ({
      get: (key, or) => key === 'server.path' ? server : or
    }),
    onDidOpenTextDocument: event('open'),
    onDidChangeTextDocument: event('change'),
    onDidSaveTextDocument: event('save'),
    onDidCloseTextDocument: event('close'),
    onDidChangeConfiguration: event('configuration')
  }
};
const load = Module._load;
Module._load = (name, ...more) =>
    name === 'vscode' ? vscode : load(name, ...more);
const { activate, deactivate } = require(path.resolve(extension));

const uri = vscode.Uri.parse('file:///nowhere/a.sverd');
const document = {
  uri, languageId: 'sverd', version: 1, getText() { return this.text; },
  text: 'struct P {\n  /// Abscissa.\n  x: f64\n}\nfn f(p: &P) { p. }\n'
};
async function until(what) {
  for (let i = 0; !what(); ++i) {
    assert(i < 2000, `timeout: ${what}`);
    await new Promise(next => setTimeout(next, 10));
  }
}
const errors = () => shown.get(uri.toString());
const change = text => {
  document.text = text;
  ++document.version;
  on.change({ document });
};

(async () => {
  vscode.workspace.textDocuments.push(document);
  const started = activate({ subscriptions: [] });
  on.open(document); // before the server is ready: sent once all the same
  await started;
  await until(() => errors() && errors().length);
  assert.strictEqual(errors()[0].severity, 0);

  const at = { line: 4, character: 16 };
  const how = { triggerKind: 1, triggerCharacter: '.' };
  const list = await provider.provideCompletionItems(document, at, null, how);
  assert.strictEqual(list.items[0].label.label, 'x');
  assert.strictEqual(list.items[0].kind, 4); // a field
  assert.strictEqual(list.items[0].detail, 'f64');
  assert.strictEqual(list.items[0].documentation.value, 'Abscissa.');

  change('/// Twice.\nfn two(a: f64) -> f64 { return a + a; }\n' +
         'fn f() { let b = two(1.0); }\n');
  const help = await signatures.provideSignatureHelp(
      document, { line: 2, character: 21 });
  assert.strictEqual(help.signatures[0].label, 'fn two(a: f64) -> f64');
  assert.strictEqual(help.signatures[0].documentation.value, 'Twice.');
  assert.strictEqual(help.signatures[0].parameters[0].label, 'a: f64');
  assert.strictEqual(help.activeParameter, 0);
  const name = { line: 2, character: 18 };
  const over = await hover.provideHover(document, name);
  assert(over.contents.value.includes('fn two(a: f64) -> f64'));
  const [place] = await definition.provideDefinition(document, name);
  assert.strictEqual(place.uri.toString(), uri.toString());
  assert.deepStrictEqual(place.range.at, [1, 3, 1, 6]);
  const nothing = { line: 2, character: 8 };
  assert.strictEqual(await hover.provideHover(document, nothing), null);
  assert.strictEqual(await definition.provideDefinition(document, nothing),
                     null);

  const plan = await symbols.provideDocumentSymbols(document);
  assert.deepStrictEqual(plan.map(s => s.name), ['two', 'f']);
  assert.strictEqual(plan[0].kind, 11); // a function
  const used = await references.provideReferences(
      document, name, { includeDeclaration: false });
  assert.deepStrictEqual(used.map(l => l.range.at), [[2, 17, 2, 20]]);
  const marked = await highlights.provideDocumentHighlights(document, name);
  assert.strictEqual(marked.length, 2);
  const old = await renaming.prepareRename(document, name);
  assert.strictEqual(old.placeholder, 'two');
  const renamed = await renaming.provideRenameEdits(document, name, 'twice');
  assert.deepStrictEqual(renamed.edits, [
    [uri.toString(), [1, 3, 1, 6], 'twice'],
    [uri.toString(), [2, 17, 2, 20], 'twice']
  ]);
  await assert.rejects(renaming.provideRenameEdits(document, name, 'if'),
                       /'if' is not a name/);

  const [action] = await actions.provideCodeActions(
      document,
      { start: { line: 1, character: 31 }, end: { line: 1, character: 36 } },
      {});
  assert.strictEqual(action.kind.value, 'refactor.extract.function');
  assert.deepStrictEqual(action.edit.edits.map(e => e[1]),
                         [[1, 31, 1, 36], [1, 39, 1, 39]]);
  assert.strictEqual(action.command.command, 'editor.action.rename');
  const [no] = await actions.provideCodeActions(
      document,
      { start: { line: 1, character: 4 }, end: { line: 1, character: 5 } },
      {});
  assert(no.disabled.reason && !no.edit);

  change('fn main() -> i32 { return 0; }\n');
  await until(() => errors().length === 0);
  change('fn main() -> i32 { return é; }\n');
  await until(() => errors().length);
  await on.restart();
  await until(() => errors() && errors().length);
  on.close(document);
  await until(() => errors().length === 0);
  await deactivate();
  console.log('done');
})().catch(e => { console.error(e); process.exit(1); });
