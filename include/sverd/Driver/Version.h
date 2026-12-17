//===- Version.h - The version of the compiler ------------------*- C++ -*-===//

#ifndef SVERD_DRIVER_VERSION_H
#define SVERD_DRIVER_VERSION_H

namespace sverd {

/// The version, as `tools/version.py` gave it when the build was configured
/// (plan D97). In a file of its own: it changes at each commit.
const char *getVersion();

} // namespace sverd

#endif
