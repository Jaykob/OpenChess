// Desktop tests for the offline engine (src/local_engine.cpp).
// Build & run:  test/native_engine/run.sh
#include "../../src/local_engine.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace LocalEngine;

static uint32_t nowMs() {
  using namespace std::chrono;
  return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

static int failures = 0;
#define CHECK(cond, ...)                \
  do {                                  \
    if (!(cond)) {                      \
      failures++;                       \
      printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      printf(__VA_ARGS__);              \
      printf("\n");                     \
    }                                   \
  } while (0)

static const char* START = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

static void testPerft(bool deep) {
  struct Case {
    const char* fen;
    int depth;
    uint64_t nodes;
  } cases[] = {
      {START, 1, 20},
      {START, 2, 400},
      {START, 3, 8902},
      {START, 4, 197281},
      {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 1, 48},
      {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 2, 2039},
      {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 3, 97862},
      {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 4, 43238},
      {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
      {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 3, 9467},
      {"r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1", 3, 9467},
      {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 3, 62379},
      {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 3, 89890},
  };
  for (auto& c : cases) {
    uint64_t n = perft(c.fen, c.depth);
    CHECK(n == c.nodes, "perft(%s, %d) = %llu, expected %llu", c.fen, c.depth, (unsigned long long)n, (unsigned long long)c.nodes);
  }
  if (deep) {
    uint32_t t0 = nowMs();
    uint64_t n = perft(START, 5);
    uint32_t dt = nowMs() - t0;
    CHECK(n == 4865609, "perft start 5 = %llu", (unsigned long long)n);
    n = perft("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4);
    CHECK(n == 4085603, "kiwipete 4 = %llu", (unsigned long long)n);
    printf("perft(start,5) took %u ms\n", dt);
  }
  printf("perft: done\n");
}

static void testTactics() {
  struct Case {
    const char* fen;
    const char* best;
    int level;
    const char* what;
  } cases[] = {
      {"6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", "d1d8", 6, "back rank mate in 1"},
      {"r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5Q2/PPPP1PPP/RNB1K1NR w KQkq - 0 1", "f3f7", 6, "scholar's mate"},
      {"4k3/8/8/3q4/8/8/8/3QK3 w - - 0 1", "d1d5", 4, "take a free queen"},
      {"4k3/8/8/8/8/2n5/8/R3K3 w Q - 0 1", "e1c1", 0, ""}, // placeholder replaced below
      {"r3k2r/8/8/8/8/8/8/4K2R w Kkq - 0 1", "", 0, ""},
      {"2k5/8/8/8/8/8/1q6/K7 w - - 0 1", "a1b2", 3, "king takes undefended queen"},
      {"7k/8/8/8/8/8/1R6/1R4K1 w - - 0 1", "", 7, "ladder mate (any mating line)"},
  };
  for (auto& c : cases) {
    if (!c.level) continue;
    Result r = findBestMove(c.fen, levelSettings(c.level), 1234, nowMs, nullptr, 1 << 16);
    CHECK(r.ok, "no move for %s", c.fen);
    if (c.best[0]) CHECK(strcmp(r.uci, c.best) == 0, "%s: got %s, expected %s (level %d)", c.what, r.uci, c.best, c.level);
  }
  // Ladder mate must be found as a mate score at level 7
  Result r = findBestMove("7k/8/8/8/8/8/1R6/1R4K1 w - - 0 1", levelSettings(7), 1, nowMs, nullptr, 1 << 16);
  CHECK(r.scoreCp > 29000, "ladder mate not found: %s score %d depth %d", r.uci, r.scoreCp, r.depth);
  // No move in checkmate / stalemate
  r = findBestMove("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1", levelSettings(5), 1, nowMs, nullptr);
  CHECK(!r.ok, "move returned in checkmate");
  CHECK(gameStatus("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1") == 1, "checkmate status");
  CHECK(gameStatus("7k/8/6QK/8/8/8/8/8 b - - 0 1") == 2, "stalemate status");
  CHECK(gameStatus("7k/8/6NK/8/8/8/8/8 b - - 0 1") == 3, "insufficient material status");
  printf("tactics: done\n");
}

// Plays a game between two levels, returns +1 if white wins, -1 if black wins, 0 draw
static int playGame(int whiteLevel, int blackLevel, uint32_t seed, int* pliesOut, uint32_t* maxNodes, bool verbose = false) {
  char fen[128];
  strcpy(fen, START);
  std::vector<std::string> history;
  int plies = 0;
  for (; plies < 300; plies++) {
    int st = gameStatus(fen);
    if (st == 1) {
      *pliesOut = plies;
      return strstr(fen, " w ") ? -1 : 1;
    }
    if (st >= 2) break;
    // threefold repetition (approximate: compare position part + side + castling + ep)
    std::string key(fen);
    key = key.substr(0, key.rfind(' ', key.rfind(' ') - 1));
    int reps = 0;
    for (auto& h : history)
      if (h == key) reps++;
    if (reps >= 2) break;
    history.push_back(key);
    bool whiteToMove = strstr(fen, " w ") != nullptr;
    LevelSettings s = levelSettings(whiteToMove ? whiteLevel : blackLevel);
    std::vector<const char*> hist;
    Result r = findBestMove(fen, s, seed + plies * 7919, nowMs, nullptr, 4096);
    if (!r.ok) {
      printf("no move?? %s\n", fen);
      break;
    }
    if (r.nodes > *maxNodes) *maxNodes = r.nodes;
    if (!playUci(fen, r.uci)) {
      CHECK(false, "engine returned illegal move %s in %s", r.uci, fen);
      break;
    }
    if (verbose) printf("%s ", r.uci);
  }
  *pliesOut = plies;
  return 0;
}

static void benchmark() {
  // Typical middlegame position, full-strength search
  const char* fens[] = {
      "r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N1PN2/PP3PPP/R2QKB1R w KQ - 0 8",
      "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
      START,
  };
  for (const char* f : fens) {
    LevelSettings s = levelSettings(8);
    s.maxTimeMs = 0;
    s.maxNodes = 1200000;
    uint32_t t0 = nowMs();
    Result r = findBestMove(f, s, 1, nowMs, nullptr, 4096);
    uint32_t dt = nowMs() - t0;
    printf("bench: %-6s depth %2d nodes %8u time %5u ms  -> %.0f knps (score %d)\n", r.uci, r.depth, r.nodes, dt,
           dt ? r.nodes / (double)dt : 0.0, r.scoreCp);
  }
  for (int lvl = 1; lvl <= NUM_LEVELS; lvl++) {
    LevelSettings s = levelSettings(lvl);
    s.maxTimeMs = 0;
    uint32_t t0 = nowMs();
    Result r = findBestMove(fens[0], s, 99, nowMs, nullptr, 4096);
    printf("level %d: move %-6s depth %2d nodes %8u  %u ms\n", lvl, r.uci, r.depth, r.nodes, nowMs() - t0);
  }
}

static void tournament(int games) {
  printf("\nLevel ladder (each pairing %d games, colors alternate):\n", games);
  for (int lvl = 1; lvl < NUM_LEVELS; lvl++) {
    int a = lvl + 1, b = lvl;
    double scoreA = 0;
    int decisive = 0;
    uint32_t maxNodes = 0;
    int totalPlies = 0;
    for (int g = 0; g < games; g++) {
      int plies;
      int res;
      if (g % 2 == 0) {
        res = playGame(a, b, 1000 + g * 31 + lvl, &plies, &maxNodes);
        scoreA += res == 1 ? 1 : (res == 0 ? 0.5 : 0);
      } else {
        res = playGame(b, a, 1000 + g * 31 + lvl, &plies, &maxNodes);
        scoreA += res == -1 ? 1 : (res == 0 ? 0.5 : 0);
      }
      if (res) decisive++;
      totalPlies += plies;
    }
    printf("  level %d vs level %d: %.1f / %d  (decisive %d, avg %d plies, max nodes/move %u)\n", a, b, scoreA, games,
           decisive, totalPlies / games, maxNodes);
  }
}

int main(int argc, char** argv) {
  bool deep = argc > 1 && strcmp(argv[1], "deep") == 0;
  bool tour = argc > 1 && strcmp(argv[1], "tour") == 0;
  testPerft(deep);
  testTactics();
  if (deep || tour) benchmark();
  if (tour) tournament(argc > 2 ? atoi(argv[2]) : 10);
  printf("%s (%d failures)\n", failures ? "FAILED" : "ALL TESTS PASSED", failures);
  return failures ? 1 : 0;
}
