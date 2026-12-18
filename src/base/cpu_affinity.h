#pragma once

// A test setting that keeps the game's threads on some of the CPU's cores, to see how it runs on a
// phone with weaker ones: GT3R_CPU_CORES=little (the cores with the lowest top frequency),
// little:<n> (n of them), big, or a list such as 0-3,6. Without it nothing changes.

namespace gt3r::cpu_affinity {

// At the start (before the threads): the cores taken, in the log, for every thread so far; the
// threads made afterwards keep them from their makers.
void apply_from_env();
// Again for every thread of the process (the system's own, made by threads that had none): cheap,
// for a frame now and then.
void reapply();
bool active();

} // namespace gt3r::cpu_affinity
