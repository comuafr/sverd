//===- SourceManager.h - Source buffer and locations ------------*- C++ -*-===//
#ifndef SVERD_BASIC_SOURCEMANAGER_H
#define SVERD_BASIC_SOURCEMANAGER_H

#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <string>
#include <vector>

namespace sverd {

/// A position in the source buffer. M0 compiles a single file, so a byte
/// offset is enough; a file id will be added with multi-file modules (M5).
struct SourceLoc {
  uint32_t Offset = ~0u;

  SourceLoc() = default;
  explicit SourceLoc(uint32_t Offset) : Offset(Offset) {}
  bool isValid() const { return Offset != ~0u; }
};

struct LineCol {
  unsigned Line = 0;
  unsigned Col = 0;
};

class SourceManager {
  std::string Filename;
  std::string Buffer;
  std::vector<uint32_t> LineStarts;

public:
  SourceManager(std::string Filename, std::string Buffer);

  llvm::StringRef getFilename() const { return Filename; }
  llvm::StringRef getBuffer() const { return Buffer; }
  unsigned getNumLines() const { return LineStarts.size(); }

  /// 1-based line and column of \p Loc.
  LineCol getLineCol(SourceLoc Loc) const;
  /// Text of the 1-based line \p Line, without its newline.
  llvm::StringRef getLineText(unsigned Line) const;
};

} // namespace sverd

#endif
