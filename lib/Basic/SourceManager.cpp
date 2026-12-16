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

uint32_t SourceManager::addFile(std::string Name, std::string Text) {
  File F;
  F.Base = Files.empty() ? Buffer.size() + 1
                         : Files.back().Base + Files.back().Text.size() + 1;
  F.Name = std::move(Name);
  F.Text = std::move(Text);
  F.LineStarts = lineStarts(F.Text);
  Files.push_back(std::move(F));
  return Files.back().Base;
}

llvm::StringRef SourceManager::getFileText(uint32_t Base) const {
  for (const File &F : Files)
    if (F.Base == Base)
      return F.Text;
  return {};
}

const SourceManager::File *SourceManager::fileOf(SourceLoc Loc) const {
  if (!Loc.isValid() || Loc.isPrelude())
    return nullptr;
  for (const File &F : Files)
    if (Loc.Offset >= F.Base && Loc.Offset <= F.Base + F.Text.size())
      return &F;
  return nullptr;
}

LineCol SourceManager::getLineCol(SourceLoc Loc) const {
  if (!Loc.isValid())
    return {};
  if (const File *F = fileOf(Loc)) {
    uint32_t Offset = Loc.Offset - F->Base;
    auto It =
        std::upper_bound(F->LineStarts.begin(), F->LineStarts.end(), Offset);
    unsigned Line = It - F->LineStarts.begin();
    return {Line, Offset - F->LineStarts[Line - 1] + 1};
  }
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
  if (const File *F = fileOf(Loc))
    return lineText(F->Text, F->LineStarts, Line);
  return Loc.isPrelude() ? lineText(Prelude, PreludeLineStarts, Line)
                         : lineText(Buffer, LineStarts, Line);
}

llvm::StringRef SourceManager::getTextFrom(SourceLoc Loc) const {
  if (!Loc.isValid())
    return {};
  if (const File *F = fileOf(Loc))
    return llvm::StringRef(F->Text).substr(Loc.Offset - F->Base);
  return Loc.isPrelude() ? llvm::StringRef(Prelude).substr(
                               Loc.Offset - SourceLoc::PreludeBase)
                         : llvm::StringRef(Buffer).substr(Loc.Offset);
}

uint32_t SourceManager::getOffset(SourceLoc Loc) const {
  if (const File *F = fileOf(Loc))
    return Loc.Offset - F->Base;
  return Loc.isPrelude() ? Loc.Offset - SourceLoc::PreludeBase : Loc.Offset;
}
