#include "sverd/Basic/Diagnostics.h"

using namespace sverd;

void DiagnosticEngine::report(DiagLevel Level, SourceLoc Loc,
                              const llvm::Twine &Message) {
  // A note goes with the diagnostic before it.
  if (Level != DiagLevel::Note)
    Dropped = Level == DiagLevel::Warning && MainFileWarnings &&
              Loc.isValid() && !SM.isInMainFile(Loc);
  if (Dropped)
    return;
  Diags.push_back({Level, Loc, Message.str()});
  if (Level == DiagLevel::Error)
    ++NumErrors;
  if (Quiet)
    return;
  // A file that is wrong everywhere is not listed whole.
  const unsigned MaxPrinted = 200;
  if (Level != DiagLevel::Note)
    Hidden = Level == DiagLevel::Error && NumErrors > MaxPrinted;
  if (Hidden) {
    if (Level == DiagLevel::Error && NumErrors == MaxPrinted + 1)
      OS << "sverdc: error: too many errors: the following ones are not "
            "shown\n";
    return;
  }

  const char *Name = Level == DiagLevel::Error     ? "error"
                     : Level == DiagLevel::Warning ? "warning"
                                                   : "note";
  LineCol LC = SM.getLineCol(Loc);
  OS << SM.getFilename(Loc);
  if (Loc.isValid())
    OS << ':' << LC.Line << ':' << LC.Col;
  OS << ": " << Name << ": " << Diags.back().Message << '\n';
  if (!Loc.isValid())
    return;

  llvm::StringRef Line = SM.getLineText(Loc);
  // Of a very long line, what is around the column.
  const unsigned Width = 160;
  unsigned First = 1;
  if (Line.size() > Width) {
    First = LC.Col > Width / 2 ? LC.Col - Width / 2 : 1;
    Line = Line.substr(First - 1, Width);
  }
  OS << Line << '\n';
  for (unsigned I = First; I < LC.Col; ++I)
    OS << (I - First < Line.size() && Line[I - First] == '\t' ? '\t' : ' ');
  OS << "^\n";
}

void DiagnosticEngine::drop(size_t First,
                            llvm::function_ref<bool(const Diagnostic &)> Is) {
  std::vector<Diagnostic> Kept(Diags.begin(), Diags.begin() + First);
  bool Dropping = false;
  for (size_t I = First; I < Diags.size(); ++I) {
    if (Diags[I].Level != DiagLevel::Note) {
      Dropping = Is(Diags[I]);
      NumErrors -= Dropping && Diags[I].Level == DiagLevel::Error;
    }
    if (!Dropping)
      Kept.push_back(std::move(Diags[I]));
  }
  Diags = std::move(Kept);
}
