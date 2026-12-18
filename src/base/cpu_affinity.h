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

// Test setting GT3R_AUDIO_CORES (off by default; little, little:<n>, big or a list as above): the
// audio device's mixing thread alone kept on those cores, so that on a big.LITTLE phone it leaves
// the fast cores to the game and the GPU driver. Called by the mixing callback: the first call on a
// thread sets it and says so in the log; later calls cost a thread-local test. Nothing while
// GT3R_CPU_CORES is set (that one moves every thread).
void audio_thread();

// GT3R_GAME_CORES (fast by default on Android: every core but the slowest kind; elsewhere unset; off: nothing; or little, a list as
// above): the game thread (the one calling it, every frame) kept on the cores of the highest top
// frequency. On a big.LITTLE phone the scheduler otherwise moves it now and then to a little core,
// where a frame's work triples (a Pad 4 held to a weak phone's speeds: 99th percentile 17 ms -> 7 ms,
// late frames 9% -> 2%). Nothing when every core has the same top frequency (big is then every core),
// nor while GT3R_CPU_CORES holds every thread. The first call on a thread sets it, in the log.
void game_thread();

} // namespace gt3r::cpu_affinity
