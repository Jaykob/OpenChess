#ifndef LOCAL_ENGINE_H
#define LOCAL_ENGINE_H

// Small offline chess engine that runs directly on the ESP32.
// Pure C++ (no Arduino dependencies) so it can be unit-tested on a desktop.
//
// Strength is configured through LocalEngine::levelSettings(1..NUM_LEVELS):
// low levels add random noise to the move choice and sometimes play a random
// move, so that young beginners can win; high levels search as deep as the
// node/time budget allows.

#include <stddef.h>
#include <stdint.h>

namespace LocalEngine {

static const int NUM_LEVELS = 8;

struct LevelSettings {
  uint8_t maxDepth;      // iterative deepening limit (plies)
  uint32_t maxNodes;     // node budget, 0 = unlimited
  uint32_t maxTimeMs;    // time budget, 0 = unlimited
  int16_t noiseCp;       // random +/- centipawns added to every root move score
  uint8_t randomMovePct; // chance (0-100) to play a uniformly random legal move
  bool quiescence;       // resolve capture sequences at the leaves
  bool positional;       // positional evaluation (otherwise material only)
};

// Settings for level 1 (easiest) .. NUM_LEVELS (strongest). Out-of-range values are clamped.
LevelSettings levelSettings(int level);
// Short display name of a level (English, used in logs)
const char* levelName(int level);

struct Result {
  bool ok;          // false if the FEN was invalid or there is no legal move
  char uci[6];      // best move in UCI notation, e.g. "e2e4" or "e7e8q"
  int scoreCp;      // evaluation from White's point of view (centipawns, +-30000 = mate)
  int depth;        // completed search depth
  uint32_t nodes;   // nodes searched
  uint32_t timeMs;  // time used (0 if no clock was given)
};

typedef uint32_t (*MillisFn)();
typedef void (*YieldFn)();

// Searches the position given as FEN and returns the move chosen for the given settings.
// millisFn / yieldFn may be nullptr. yieldFn is called every few thousand nodes so the
// caller can feed watchdogs or let other tasks run. ttEntries sets the transposition
// table size (0 = no table, otherwise rounded down to a power of two).
// historyFens (optional) lists earlier positions of the game so that the engine
// avoids or seeks repetitions correctly.
Result findBestMove(const char* fen, const LevelSettings& settings, uint32_t seed, MillisFn millisFn, YieldFn yieldFn,
                    uint32_t ttEntries = 4096, const char* const* historyFens = nullptr, int historyCount = 0);

// ---- Helpers (used by the desktop tests) ----
uint64_t perft(const char* fen, int depth);
// Applies a UCI move to fenInOut (buffer of at least 100 chars). Returns false if the move is illegal.
bool playUci(char* fenInOut, const char* uci);
// 0 = game continues, 1 = side to move is checkmated, 2 = stalemate,
// 3 = draw by insufficient material, 4 = draw by fifty-move rule, -1 = invalid FEN
int gameStatus(const char* fen);
// Static evaluation from White's point of view (centipawns)
int evaluateFen(const char* fen);

} // namespace LocalEngine

#endif // LOCAL_ENGINE_H
