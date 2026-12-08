//===- Driver.h - The sverdc command line -----------------------*- C++ -*-===//
#ifndef SVERD_DRIVER_DRIVER_H
#define SVERD_DRIVER_DRIVER_H

namespace sverd {

/// Runs the compiler on the given command line; returns the exit code.
int runDriver(int Argc, const char *const *Argv);

} // namespace sverd

#endif
