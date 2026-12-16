//===- SourceManager.h - Source buffer and locations ------------*- C++ -*-===//
#ifndef SVERD_BASIC_SOURCEMANAGER_H
#define SVERD_BASIC_SOURCEMANAGER_H

#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace sverd {

/// A position in the source buffer. M0 compiles a single file, so a byte
/// offset is enough; a file id will be added with multi-file modules (M5).
/// The prelude is a second buffer, told apart by its offsets.
struct SourceLoc {
  uint32_t Offset = ~0u;

  SourceLoc() = default;
  explicit SourceLoc(uint32_t Offset) : Offset(Offset) {}
  bool isValid() const { return Offset != ~0u; }
  /// In the prelude, the declarations the language adds to every unit:
  /// its text is a second buffer, whose offsets start here.
  static constexpr uint32_t PreludeBase = 0x80000000u;
  bool isPrelude() const { return isValid() && Offset >= PreludeBase; }
};

struct LineCol {
  unsigned Line = 0;
  unsigned Col = 0;
};

class SourceManager {
  std::string Filename;
  std::string Buffer;
  std::vector<uint32_t> LineStarts;
  std::string Prelude;
  std::vector<uint32_t> PreludeLineStarts;
  /// The files of the modules imported (plan §3.14): the offsets of each
  /// start at its Base, after those of the files before it.
  struct File {
    std::string Name, Text;
    std::vector<uint32_t> LineStarts;
    uint32_t Base;
  };
  /// A deque: the tokens of a file point into its text, which must not
  /// move when another file is added.
  std::deque<File> Files;
  const File *fileOf(SourceLoc Loc) const;

public:
  SourceManager(std::string Filename, std::string Buffer);

  /// The declarations the language adds to the unit (plan §3.12).
  void setPrelude(std::string Text);
  llvm::StringRef getPrelude() const { return Prelude; }
  /// Adds the file of an imported module; returns the offset its
  /// locations start at.
  uint32_t addFile(std::string Name, std::string Text);
  /// The text of the file added at \p Base.
  llvm::StringRef getFileText(uint32_t Base) const;
  /// In the file the compiler was given, not in the prelude nor in an
  /// imported module.
  bool isInMainFile(SourceLoc Loc) const {
    return Loc.isValid() && Loc.Offset <= Buffer.size();
  }

  llvm::StringRef getFilename() const { return Filename; }
  /// The name of the buffer \p Loc is in.
  llvm::StringRef getFilename(SourceLoc Loc) const {
    if (Loc.isPrelude())
      return "<prelude>";
    const File *F = fileOf(Loc);
    return F ? llvm::StringRef(F->Name) : getFilename();
  }
  llvm::StringRef getBuffer() const { return Buffer; }
  unsigned getNumLines() const { return LineStarts.size(); }

  /// 1-based line and column of \p Loc, in its buffer.
  LineCol getLineCol(SourceLoc Loc) const;
  /// Text of the 1-based line \p Line of the source file, without its
  /// newline.
  llvm::StringRef getLineText(unsigned Line) const;
  /// Text of the line \p Loc is on.
  llvm::StringRef getLineText(SourceLoc Loc) const;
  /// The byte of its file \p Loc is at.
  uint32_t getOffset(SourceLoc Loc) const;
  /// The text of the file of \p Loc, from there on.
  llvm::StringRef getTextFrom(SourceLoc Loc) const;
};

} // namespace sverd

#endif
