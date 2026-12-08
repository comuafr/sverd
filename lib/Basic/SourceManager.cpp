#include "sverd/Basic/SourceManager.h"
#include <algorithm>

using namespace sverd;

SourceManager::SourceManager(std::string Filename, std::string Buffer)
    : Filename(std::move(Filename)), Buffer(std::move(Buffer)) {
  LineStarts.push_back(0);
  for (uint32_t I = 0, E = this->Buffer.size(); I != E; ++I)
    if (this->Buffer[I] == '\n')
      LineStarts.push_back(I + 1);
}

LineCol SourceManager::getLineCol(SourceLoc Loc) const {
  if (!Loc.isValid())
    return {};
  auto It = std::upper_bound(LineStarts.begin(), LineStarts.end(), Loc.Offset);
  unsigned Line = It - LineStarts.begin();
  return {Line, Loc.Offset - LineStarts[Line - 1] + 1};
}

llvm::StringRef SourceManager::getLineText(unsigned Line) const {
  if (Line == 0 || Line > LineStarts.size())
    return {};
  uint32_t Begin = LineStarts[Line - 1];
  uint32_t End = Line < LineStarts.size() ? LineStarts[Line] : Buffer.size();
  return llvm::StringRef(Buffer).slice(Begin, End).rtrim("\r\n");
}
