#pragma once

#include <filesystem>

// A crash of the emulator itself leaves in the log where it was, for whoever looks into it. A game's own crashes are the
// emulator's to report, and memory that it watches or stands in for is its to answer for.
namespace pogue::crash {

// Before the emulator is set up, so that its handlers come first and pass on here only what none of them claims
void Install(const std::filesystem::path& log);

}  // namespace pogue::crash

// Writes the callers to the log. For a fault the emulator claims, but only to stop the part of the game that ran into it:
// patches/03-quiet.patch calls it. From a signal handler
extern "C" void pogue_log_callers();
