#include "sverd/Basic/Diagnostics.h"

using namespace sverd;

void DiagnosticEngine::report(DiagLevel Level, SourceLoc Loc,
                              const llvm::Twine &Message) {
  Diags.push_back({Level, Loc, Message.str()});
  if (Level == DiagLevel::Error)
    ++NumErrors;
  if (Quiet)
    return;

  const char *Name = Level == DiagLevel::Error     ? "error"
                     : Level == DiagLevel::Warning ? "warning"
                                                   : "note";
  LineCol LC = SM.getLineCol(Loc);
  OS << SM.getFilename();
  if (Loc.isValid())
    OS << ':' << LC.Line << ':' << LC.Col;
  OS << ": " << Name << ": " << Diags.back().Message << '\n';
  if (!Loc.isValid())
    return;

  llvm::StringRef Line = SM.getLineText(LC.Line);
  OS << Line << '\n';
  for (unsigned I = 1; I < LC.Col; ++I)
    OS << (I <= Line.size() && Line[I - 1] == '\t' ? '\t' : ' ');
  OS << "^\n";
}
