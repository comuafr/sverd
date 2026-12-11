#include "sverd/Basic/SourceManager.h"
#include <algorithm>

using namespace sverd;

static std::vector<uint32_t> lineStarts(const std::string &Buffer) {
  std::vector<uint32_t> Starts{0};
  for (uint32_t I = 0, E = Buffer.size(); I != E; ++I)
    if (Buffer[I] == '\n')
      Starts.push_back(I + 1);
  return Starts;
}

static llvm::StringRef lineText(const std::string &Buffer,
                                const std::vector<uint32_t> &Starts,
                                unsigned Line) {
  if (Line == 0 || Line > Starts.size())
    return {};
  uint32_t Begin = Starts[Line - 1];
  uint32_t End = Line < Starts.size() ? Starts[Line] : Buffer.size();
  return llvm::StringRef(Buffer).slice(Begin, End).rtrim("\r\n");
}

SourceManager::SourceManager(std::string Filename, std::string Buffer)
    : Filename(std::move(Filename)), Buffer(std::move(Buffer)),
      LineStarts(lineStarts(this->Buffer)) {}

void SourceManager::setPrelude(std::string Text) {
  Prelude = std::move(Text);
  PreludeLineStarts = lineStarts(Prelude);
}

LineCol SourceManager::getLineCol(SourceLoc Loc) const {
  if (!Loc.isValid())
    return {};
  const std::vector<uint32_t> &Starts =
      Loc.isPrelude() ? PreludeLineStarts : LineStarts;
  uint32_t Offset =
      Loc.isPrelude() ? Loc.Offset - SourceLoc::PreludeBase : Loc.Offset;
  auto It = std::upper_bound(Starts.begin(), Starts.end(), Offset);
  unsigned Line = It - Starts.begin();
  return {Line, Offset - Starts[Line - 1] + 1};
}

llvm::StringRef SourceManager::getLineText(unsigned Line) const {
  return lineText(Buffer, LineStarts, Line);
}

llvm::StringRef SourceManager::getLineText(SourceLoc Loc) const {
  unsigned Line = getLineCol(Loc).Line;
  return Loc.isPrelude() ? lineText(Prelude, PreludeLineStarts, Line)
                         : lineText(Buffer, LineStarts, Line);
}
