// The client of sverd-lsp: errors, completion, the arguments of a call, what
// a name is and where it is declared. It speaks the few messages the server
// knows over its standard input and output, without any package.
'use strict';
const vscode = require('vscode');
const { spawn } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');

/// The server: the setting, else the one built in the repository this
/// extension belongs to, else the one in the PATH, else where an archive of
/// Sverd is usually unpacked: an editor started from the desktop often does
/// not have the PATH of the shell.
function serverPath() {
  const set = vscode.workspace.getConfiguration('sverd').get('server.path');
  if (set)
    return set;
  const built = path.join(fs.realpathSync(__dirname), '..', '..', 'build',
                          'sverd-lsp');
  if (fs.existsSync(built))
    return built;
  const dirs = (process.env.PATH || '').split(path.delimiter).filter(d => d);
  for (const dir of [...dirs, path.join(os.homedir(), '.local', 'bin'),
                     '/usr/local/bin']) {
    const server = path.join(dir, 'sverd-lsp');
    if (fs.existsSync(server))
      return server;
  }
  return 'sverd-lsp';
}

class Client {
  constructor(log, diagnostics) {
    this.log = log;
    this.diagnostics = diagnostics;
    this.waiting = new Map(); // the questions without an answer yet
    this.next = 1;
    this.documents = new Set(); // those the server has
    this.input = Buffer.alloc(0);
    const command = serverPath();
    const args =
        vscode.workspace.getConfiguration('sverd').get('server.arguments', []);
    this.process = spawn(command, args, { stdio: ['pipe', 'pipe', 'pipe'] });
    this.process.on('error', e => {
      this.end();
      vscode.window.showWarningMessage(
          `Sverd: the language server '${command}' does not start (${
              e.message}); see the setting 'sverd.server.path'`);
    });
    this.process.on('exit', (code, signal) => {
      if (!this.ended)
        log.appendLine(`sverd-lsp has stopped (${signal || code})`);
      this.end();
    });
    this.process.stdin.on('error', () => {}); // said by 'exit'
    this.process.stderr.on('data', d => log.append(d.toString()));
    this.process.stdout.on('data', d => this.receive(d));
    this.ready = this.request('initialize', {
      processId: process.pid,
      rootUri: null,
      workspaceFolders: (vscode.workspace.workspaceFolders || []).map(
          f => ({ uri: f.uri.toString(), name: f.name })),
      capabilities: {}
    }).then(() => this.notify('initialized', {}));
  }

  send(message) {
    if (this.ended)
      return;
    const body = Buffer.from(JSON.stringify({ jsonrpc: '2.0', ...message }));
    this.process.stdin.write(`Content-Length: ${body.length}\r\n\r\n`);
    this.process.stdin.write(body);
  }
  notify(method, params) { this.send({ method, params }); }
  /// The whole answer, or null when there is none.
  exchange(method, params) {
    return new Promise(resolve => {
      if (this.ended)
        return resolve(null);
      const id = this.next++;
      this.waiting.set(id, resolve);
      this.send({ id, method, params });
    });
  }
  /// The result, or null when the server has none to give.
  async request(method, params) {
    const answer = await this.exchange(method, params);
    if (answer && answer.error)
      this.log.appendLine(`sverd-lsp: ${answer.error.message}`);
    return answer && !answer.error ? answer.result : null;
  }
  /// The result; what prevents it is for the user.
  async require(method, params) {
    const answer = await this.exchange(method, params);
    if (!answer || answer.error)
      throw new Error(answer ? answer.error.message
                             : 'the language server has stopped');
    return answer.result;
  }

  receive(data) {
    this.input = Buffer.concat([this.input, data]);
    for (;;) {
      const end = this.input.indexOf('\r\n\r\n');
      if (end < 0)
        return;
      const length =
          /Content-Length: *(\d+)/i.exec(this.input.toString('ascii', 0, end));
      const start = end + 4;
      const stop = start + (length ? Number(length[1]) : 0);
      if (this.input.length < stop)
        return;
      const body = this.input.toString('utf8', start, stop);
      this.input = this.input.subarray(stop);
      if (length)
        this.handle(JSON.parse(body));
    }
  }

  handle(message) {
    if (message.method === 'textDocument/publishDiagnostics')
      return this.publish(message.params);
    const resolve = this.waiting.get(message.id);
    if (message.method || !resolve)
      return;
    this.waiting.delete(message.id);
    resolve(message);
  }

  publish({ uri, diagnostics }) {
    this.diagnostics.set(vscode.Uri.parse(uri), diagnostics.map(d => {
      // Severities are numbered from 1 in the protocol, from 0 here.
      const to = new vscode.Diagnostic(range(d.range), d.message,
                                       (d.severity || 1) - 1);
      to.source = d.source;
      to.relatedInformation = (d.relatedInformation || []).map(
          r => new vscode.DiagnosticRelatedInformation(
              new vscode.Location(vscode.Uri.parse(r.location.uri),
                                  range(r.location.range)),
              r.message));
      return to;
    }));
  }

  /// No answer will come any more.
  end() {
    this.ended = true;
    for (const resolve of this.waiting.values())
      resolve(null);
    this.waiting.clear();
    this.diagnostics.clear();
  }

  async stop() {
    if (this.ended)
      return;
    await this.request('shutdown', null);
    this.notify('exit', null);
    this.ended = true;
  }
}

function range(r) {
  return new vscode.Range(r.start.line, r.start.character, r.end.line,
                          r.end.character);
}

let client;

function activate(context) {
  const log = vscode.window.createOutputChannel('Sverd');
  const diagnostics = vscode.languages.createDiagnosticCollection('sverd');
  const has = d => client.documents.has(d.uri.toString());
  const isOurs = d => d.languageId === 'sverd' && d.uri.scheme === 'file';
  const id = d => ({ uri: d.uri.toString() });

  // Until the server is ready nothing is sent: it gets then what is open.
  const opened = d => {
    if (!isOurs(d) || !client.isReady || client.documents.has(id(d).uri))
      return;
    client.documents.add(id(d).uri);
    client.notify('textDocument/didOpen', {
      textDocument: {
        ...id(d), languageId: 'sverd', version: d.version, text: d.getText()
      }
    });
  };
  const start = async () => {
    const started = client = new Client(log, diagnostics);
    await started.ready;
    started.isReady = true;
    if (started === client)
      vscode.workspace.textDocuments.forEach(opened);
  };
  const restart = async () => {
    const old = client;
    await old.stop();
    diagnostics.clear();
    await start();
  };

  /// The answer of the server about a place.
  const place = (document, position) => ({
    textDocument: id(document),
    position: { line: position.line, character: position.character }
  });
  const ask = async (method, document, position, context) => {
    const asked = client;
    await asked.ready;
    return asked.request(`textDocument/${method}`,
                         { ...place(document, position), context });
  };
  const locations = found => found && found.map(
      l => new vscode.Location(vscode.Uri.parse(l.uri), range(l.range)));
  /// A `WorkspaceEdit`.
  const edit = ({ changes }) => {
    const all = new vscode.WorkspaceEdit();
    for (const [uri, edits] of Object.entries(changes))
      for (const e of edits)
        all.replace(vscode.Uri.parse(uri), range(e.range), e.newText);
    return all;
  };
  const markdown = text => text && new vscode.MarkdownString(text.value);

  const complete = {
    async provideCompletionItems(document, position, _token, how) {
      const list = await ask('completion', document, position, {
        triggerKind: how.triggerKind + 1,
        triggerCharacter: how.triggerCharacter
      });
      if (!list)
        return null;
      const items = list.items.map(i => {
        // Kinds are numbered from 1 in the protocol, from 0 here.
        const item = new vscode.CompletionItem(
            { label: i.label, description: i.detail }, (i.kind || 1) - 1);
        item.detail = i.detail;
        item.sortText = i.sortText;
        item.documentation = markdown(i.documentation);
        return item;
      });
      return new vscode.CompletionList(items, list.isIncomplete);
    }
  };
  const signatures = {
    async provideSignatureHelp(document, position) {
      const found = await ask('signatureHelp', document, position);
      if (!found)
        return null;
      const help = new vscode.SignatureHelp();
      help.activeSignature = found.activeSignature;
      help.activeParameter = found.activeParameter;
      help.signatures = found.signatures.map(s => {
        const to = new vscode.SignatureInformation(s.label,
                                                   markdown(s.documentation));
        to.parameters = s.parameters.map(
            p => new vscode.ParameterInformation(p.label,
                                                 markdown(p.documentation)));
        return to;
      });
      return help;
    }
  };
  const hover = {
    async provideHover(document, position) {
      const found = await ask('hover', document, position);
      return found && new vscode.Hover(markdown(found.contents));
    }
  };
  const definition = {
    async provideDefinition(document, position) {
      return locations(await ask('definition', document, position));
    }
  };
  const references = {
    async provideReferences(document, position, context) {
      return locations(await ask('references', document, position, context));
    }
  };
  const highlights = {
    async provideDocumentHighlights(document, position) {
      const found = await ask('documentHighlight', document, position);
      return found &&
             found.map(h => new vscode.DocumentHighlight(range(h.range)));
    }
  };
  const symbols = {
    async provideDocumentSymbols(document) {
      await client.ready;
      const found = await client.request('textDocument/documentSymbol',
                                         { textDocument: id(document) });
      const symbol = s => {
        // Kinds are numbered from 1 in the protocol, from 0 here.
        const to = new vscode.DocumentSymbol(s.name, s.detail, s.kind - 1,
                                             range(s.range),
                                             range(s.selectionRange));
        to.children = (s.children || []).map(symbol);
        return to;
      };
      return found && found.map(symbol);
    }
  };
  const renaming = {
    async prepareRename(document, position) {
      const found = await client.require('textDocument/prepareRename',
                                         place(document, position));
      return { range: range(found.range), placeholder: found.placeholder };
    },
    async provideRenameEdits(document, position, newName) {
      return edit(await client.require(
          'textDocument/rename', { ...place(document, position), newName }));
    }
  };
  const actions = {
    async provideCodeActions(document, selected, { only }) {
      if (selected.isEmpty)
        return [];
      await client.ready;
      const { line, character } = selected.end;
      const found = await client.request('textDocument/codeAction', {
        textDocument: id(document),
        range: {
          start: place(document, selected.start).position,
          end: { line, character }
        },
        context: { diagnostics: [], only: only && [only.value] }
      });
      return (found || []).map(a => {
        const action = new vscode.CodeAction(
            a.title, vscode.CodeActionKind.RefactorExtract.append('function'));
        if (a.disabled) {
          action.disabled = a.disabled;
          return action;
        }
        action.edit = edit(a.edit);
        // Then its name is asked.
        const { line, character } = a.data.name;
        action.command = {
          title: 'Rename',
          command: 'editor.action.rename',
          arguments: [[document.uri, new vscode.Position(line, character)]]
        };
        return action;
      });
    }
  };
  const ours = { language: 'sverd', scheme: 'file' };

  context.subscriptions.push(
      log, diagnostics,
      vscode.workspace.onDidOpenTextDocument(opened),
      vscode.workspace.onDidChangeTextDocument(({ document }) => {
        if (has(document))
          client.notify('textDocument/didChange', {
            textDocument: { ...id(document), version: document.version },
            contentChanges: [{ text: document.getText() }]
          });
      }),
      vscode.workspace.onDidSaveTextDocument(document => {
        if (has(document))
          client.notify('textDocument/didSave', { textDocument: id(document) });
      }),
      vscode.workspace.onDidCloseTextDocument(document => {
        if (client.documents.delete(id(document).uri))
          client.notify('textDocument/didClose',
                        { textDocument: id(document) });
      }),
      vscode.workspace.onDidChangeConfiguration(e => {
        if (e.affectsConfiguration('sverd.server'))
          return restart();
      }),
      vscode.commands.registerCommand('sverd.restartServer', restart),
      vscode.languages.registerCompletionItemProvider(
          ours, complete, '.', ':', '(', ','),
      vscode.languages.registerSignatureHelpProvider(ours, signatures, '(',
                                                     ','),
      vscode.languages.registerHoverProvider(ours, hover),
      vscode.languages.registerDefinitionProvider(ours, definition),
      vscode.languages.registerReferenceProvider(ours, references),
      vscode.languages.registerDocumentHighlightProvider(ours, highlights),
      vscode.languages.registerRenameProvider(ours, renaming),
      vscode.languages.registerDocumentSymbolProvider(ours, symbols),
      vscode.languages.registerCodeActionsProvider(ours, actions, {
        providedCodeActionKinds: [vscode.CodeActionKind.RefactorExtract]
      }));
  return start();
}

function deactivate() { return client && client.stop(); }

module.exports = { activate, deactivate };
