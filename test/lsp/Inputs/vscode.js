// Runs the VS Code extension with a stand-in for the editor, against the
// real server: opens a file, completes, makes an error, closes.
'use strict';
const Module = require('module');
const assert = require('assert');
const path = require('path');
const [extension, server] = process.argv.slice(2);

const on = {};
const event = name => f => { on[name] = f; return { dispose() {} }; };
const shown = new Map();
let provider;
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
  Location: class {},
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
    registerCompletionItemProvider: (_selector, p) => { provider = p; }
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
