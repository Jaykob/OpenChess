#include "local_engine.h"

#include <new>
#include <stdlib.h>
#include <string.h>

// Offline chess engine: 0x88 board, pseudo-legal move generation with legality check,
// iterative deepening alpha-beta (PVS) with quiescence search, null-move pruning,
// transposition table, killer/history move ordering and a tapered piece-square-table evaluation.

namespace LocalEngine {
namespace {

// ---------------------------------------------------------------------------
// Basic definitions
// ---------------------------------------------------------------------------
enum { EMPTY = 0, PAWN = 1, KNIGHT = 2, BISHOP = 3, ROOK = 4, QUEEN = 5, KING = 6 };
enum { WHITE = 0, BLACK = 1 };

static inline int pieceType(int p) { return p & 7; }
static inline int pieceColor(int p) { return p >> 3; }
static inline int makePiece(int color, int type) { return type | (color << 3); }
static inline bool onBoard(int sq) { return !(sq & 0x88); }
static inline int rankOf(int sq) { return sq >> 4; }
static inline int fileOf(int sq) { return sq & 7; }
static inline int sq64(int sq) { return (sq >> 4) * 8 + (sq & 7); }

static const int INF = 32000;
static const int MATE = 30000;
static const int MATE_BOUND = MATE - 512;
static const int MAX_PLY = 48;
static const int MOVE_STACK = 4096;

// Move encoding: from(7) | to(7)<<7 | promoType(3)<<14 | flags<<17
enum { F_CAPTURE = 1, F_EP = 2, F_CASTLE = 4, F_DOUBLE = 8 };
typedef uint32_t Move;
static inline Move mkMove(int from, int to, int promo = 0, int flags = 0) { return (Move)(from | (to << 7) | (promo << 14) | (flags << 17)); }
static inline int mFrom(Move m) { return m & 0x7F; }
static inline int mTo(Move m) { return (m >> 7) & 0x7F; }
static inline int mPromo(Move m) { return (m >> 14) & 7; }
static inline int mFlags(Move m) { return (m >> 17) & 0xF; }

static const int KNIGHT_D[8] = {33, 31, 18, 14, -33, -31, -18, -14};
static const int KING_D[8] = {1, -1, 16, -16, 17, 15, -17, -15};
static const int BISHOP_D[4] = {17, 15, -17, -15};
static const int ROOK_D[4] = {1, -1, 16, -16};

static const int PIECE_VALUE[7] = {0, 100, 320, 330, 500, 900, 0};
static const int PHASE_WEIGHT[7] = {0, 0, 1, 1, 2, 4, 0};

// Piece-square tables (Michniewski's simplified evaluation), index 0 = a8 .. 63 = h1, White's view
static const int8_t PST_PAWN[64] = {
    0,  0,  0,  0,  0,  0,  0,  0,  50, 50, 50, 50, 50, 50, 50, 50, 10, 10, 20, 30, 30, 20, 10, 10, 5, 5, 10, 25, 25, 10, 5, 5,
    0,  0,  0,  20, 20, 0,  0,  0,  5,  -5, -10, 0, 0,  -10, -5, 5,  5,  10, 10, -20, -20, 10, 10, 5, 0, 0, 0,  0,  0,  0,  0, 0};
static const int8_t PST_KNIGHT[64] = {
    -50, -40, -30, -30, -30, -30, -40, -50, -40, -20, 0,   0,   0,   0,   -20, -40, -30, 0,   10,  15,  15, 10,
    0,   -30, -30, 5,   15,  20,  20,  15,  5,   -30, -30, 0,   15,  20,  20,  15,  0,   -30, -30, 5,   10, 15,
    15,  10,  5,   -30, -40, -20, 0,   5,   5,   0,   -20, -40, -50, -40, -30, -30, -30, -30, -40, -50};
static const int8_t PST_BISHOP[64] = {
    -20, -10, -10, -10, -10, -10, -10, -20, -10, 0,   0,   0,   0,   0,   0,   -10, -10, 0,   5,   10,  10, 5,
    0,   -10, -10, 5,   5,   10,  10,  5,   5,   -10, -10, 0,   10,  10,  10,  10,  0,   -10, -10, 10,  10, 10,
    10,  10,  10,  -10, -10, 5,   0,   0,   0,   0,   5,   -10, -20, -10, -10, -10, -10, -10, -10, -20};
static const int8_t PST_ROOK[64] = {0,  0, 0, 0, 0, 0, 0, 0,  5,  10, 10, 10, 10, 10, 10, 5,  -5, 0, 0, 0, 0, 0,
                                    0,  -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0,  0,  0,  0,  0,  0,  -5, -5, 0, 0, 0,
                                    0,  0, 0, -5, -5, 0, 0, 0, 0, 0, 0,  -5, 0,  0,  0,  5,  5,  0,  0,  0};
static const int8_t PST_QUEEN[64] = {-20, -10, -10, -5, -5, -10, -10, -20, -10, 0,   0,   0,  0,  0,   0,   -10,
                                     -10, 0,   5,   5,  5,  5,   0,   -10, -5,  0,   5,   5,  5,  5,   0,   -5,
                                     0,   0,   5,   5,  5,  5,   0,   -5,  -10, 5,   5,   5,  5,  5,   0,   -10,
                                     -10, 0,   5,   0,  0,  0,   0,   -10, -20, -10, -10, -5, -5, -10, -10, -20};
static const int8_t PST_KING_MG[64] = {-30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30,
                                       -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30,
                                       -20, -30, -30, -40, -40, -30, -30, -20, -10, -20, -20, -20, -20, -20, -20, -10,
                                       20,  20,  0,   0,   0,   0,   20,  20,  20,  30,  10,  0,   0,   10,  30,  20};
static const int8_t PST_KING_EG[64] = {-50, -40, -30, -20, -20, -30, -40, -50, -30, -20, -10, 0,   0,   -10, -20, -30,
                                       -30, -10, 20,  30,  30,  20,  -10, -30, -30, -10, 30,  40,  40,  30,  -10, -30,
                                       -30, -10, 30,  40,  40,  30,  -10, -30, -30, -10, 20,  30,  30,  20,  -10, -30,
                                       -30, -30, 0,   0,   0,   0,   -30, -30, -50, -30, -30, -30, -30, -30, -30, -50};
static const int8_t* const PST[7] = {nullptr, PST_PAWN, PST_KNIGHT, PST_BISHOP, PST_ROOK, PST_QUEEN, nullptr};
static const int PASSED_BONUS[8] = {0, 5, 10, 20, 35, 60, 100, 0}; // by relative rank

// ---------------------------------------------------------------------------
// Zobrist keys
// ---------------------------------------------------------------------------
struct Keys {
  uint64_t piece[16][64];
  uint64_t side;
  uint64_t castle[16];
  uint64_t epFile[8];
  Keys() {
    uint64_t s = 0x9E3779B97F4A7C15ULL;
    auto next = [&s]() {
      uint64_t z = (s += 0x9E3779B97F4A7C15ULL);
      z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
      z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
      return z ^ (z >> 31);
    };
    for (int p = 0; p < 16; p++)
      for (int i = 0; i < 64; i++) piece[p][i] = next();
    side = next();
    for (int i = 0; i < 16; i++) castle[i] = next();
    for (int i = 0; i < 8; i++) epFile[i] = next();
  }
};
static const Keys& keys() {
  static Keys k;
  return k;
}

// ---------------------------------------------------------------------------
// Position
// ---------------------------------------------------------------------------
static uint8_t CASTLE_MASK[128];
static bool castleMaskInit = false;
static void initCastleMask() {
  if (castleMaskInit) return;
  for (int i = 0; i < 128; i++) CASTLE_MASK[i] = 15;
  CASTLE_MASK[0x00] &= ~2;  // a1 -> white queen side
  CASTLE_MASK[0x07] &= ~1;  // h1 -> white king side
  CASTLE_MASK[0x04] &= ~3;  // e1
  CASTLE_MASK[0x70] &= ~8;  // a8
  CASTLE_MASK[0x77] &= ~4;  // h8
  CASTLE_MASK[0x74] &= ~12; // e8
  castleMaskInit = true;
}

struct Undo {
  Move move;
  int8_t captured;
  uint8_t castle;
  int8_t ep;
  uint8_t halfmove;
  uint64_t hash;
};

struct Position {
  int8_t b[128];
  int side;
  uint8_t castle; // 1 = K, 2 = Q, 4 = k, 8 = q
  int ep;         // en passant target square or -1
  int halfmove;
  int fullmove;
  int king[2];
  uint64_t hash;

  void clear() {
    memset(b, 0, sizeof(b));
    side = WHITE;
    castle = 0;
    ep = -1;
    halfmove = 0;
    fullmove = 1;
    king[0] = king[1] = -1;
    hash = 0;
  }

  uint64_t computeHash() const {
    const Keys& k = keys();
    uint64_t h = 0;
    for (int sq = 0; sq < 128; sq++)
      if (onBoard(sq) && b[sq]) h ^= k.piece[(int)b[sq]][sq64(sq)];
    if (side == BLACK) h ^= k.side;
    h ^= k.castle[castle];
    if (ep >= 0) h ^= k.epFile[fileOf(ep)];
    return h;
  }

  bool loadFen(const char* fen) {
    initCastleMask();
    clear();
    if (!fen) return false;
    const char* p = fen;
    int rank = 7, file = 0;
    while (*p && *p != ' ') {
      char c = *p++;
      if (c == '/') {
        rank--;
        file = 0;
        if (rank < 0) return false;
      } else if (c >= '1' && c <= '8') {
        file += c - '0';
      } else {
        int t = 0;
        switch (c | 0x20) {
          case 'p': t = PAWN; break;
          case 'n': t = KNIGHT; break;
          case 'b': t = BISHOP; break;
          case 'r': t = ROOK; break;
          case 'q': t = QUEEN; break;
          case 'k': t = KING; break;
          default: return false;
        }
        if (file > 7 || rank < 0) return false;
        int color = (c >= 'a') ? BLACK : WHITE;
        int sq = rank * 16 + file;
        b[sq] = (int8_t)makePiece(color, t);
        if (t == KING) king[color] = sq;
        file++;
      }
    }
    if (king[0] < 0 || king[1] < 0) return false;
    while (*p == ' ') p++;
    if (*p == 'b') side = BLACK;
    if (*p) p++;
    while (*p == ' ') p++;
    while (*p && *p != ' ') {
      switch (*p) {
        case 'K': castle |= 1; break;
        case 'Q': castle |= 2; break;
        case 'k': castle |= 4; break;
        case 'q': castle |= 8; break;
        default: break;
      }
      p++;
    }
    // Drop castling rights that don't match the actual piece placement
    if (b[0x04] != makePiece(WHITE, KING)) castle &= ~3;
    if (b[0x07] != makePiece(WHITE, ROOK)) castle &= ~1;
    if (b[0x00] != makePiece(WHITE, ROOK)) castle &= ~2;
    if (b[0x74] != makePiece(BLACK, KING)) castle &= ~12;
    if (b[0x77] != makePiece(BLACK, ROOK)) castle &= ~4;
    if (b[0x70] != makePiece(BLACK, ROOK)) castle &= ~8;
    while (*p == ' ') p++;
    if (*p >= 'a' && *p <= 'h' && p[1] >= '1' && p[1] <= '8') {
      ep = (p[1] - '1') * 16 + (p[0] - 'a');
      p += 2;
    } else if (*p) {
      p++;
    }
    while (*p == ' ') p++;
    if (*p >= '0' && *p <= '9') {
      halfmove = atoi(p);
      while (*p && *p != ' ') p++;
      while (*p == ' ') p++;
      if (*p >= '0' && *p <= '9') fullmove = atoi(p);
    }
    // Only keep the en passant square if a capture is actually possible (keeps hashes consistent)
    if (ep >= 0) {
      int us = side;
      int pawnSq1 = ep + (us == WHITE ? -15 : 15);
      int pawnSq2 = ep + (us == WHITE ? -17 : 17);
      int myPawn = makePiece(us, PAWN);
      bool possible = (onBoard(pawnSq1) && b[pawnSq1] == myPawn) || (onBoard(pawnSq2) && b[pawnSq2] == myPawn);
      if (!possible) ep = -1;
    }
    hash = computeHash();
    return true;
  }

  void toFen(char* out) const {
    static const char* NAMES = " PNBRQK  pnbrqk";
    char* o = out;
    for (int rank = 7; rank >= 0; rank--) {
      int empty = 0;
      for (int file = 0; file < 8; file++) {
        int p = b[rank * 16 + file];
        if (!p) {
          empty++;
          continue;
        }
        if (empty) *o++ = (char)('0' + empty);
        empty = 0;
        *o++ = NAMES[p];
      }
      if (empty) *o++ = (char)('0' + empty);
      if (rank) *o++ = '/';
    }
    *o++ = ' ';
    *o++ = side == WHITE ? 'w' : 'b';
    *o++ = ' ';
    if (!castle) *o++ = '-';
    if (castle & 1) *o++ = 'K';
    if (castle & 2) *o++ = 'Q';
    if (castle & 4) *o++ = 'k';
    if (castle & 8) *o++ = 'q';
    *o++ = ' ';
    if (ep >= 0) {
      *o++ = (char)('a' + fileOf(ep));
      *o++ = (char)('1' + rankOf(ep));
    } else {
      *o++ = '-';
    }
    // halfmove and fullmove
    char num[24];
    int n = 0;
    int v = halfmove;
    char tmp[12];
    int t = 0;
    do {
      tmp[t++] = (char)('0' + v % 10);
      v /= 10;
    } while (v);
    num[n++] = ' ';
    while (t) num[n++] = tmp[--t];
    v = fullmove;
    do {
      tmp[t++] = (char)('0' + v % 10);
      v /= 10;
    } while (v);
    num[n++] = ' ';
    while (t) num[n++] = tmp[--t];
    memcpy(o, num, n);
    o += n;
    *o = 0;
  }

  bool attacked(int sq, int by) const {
    // Pawns
    if (by == WHITE) {
      int s1 = sq - 15, s2 = sq - 17;
      if (onBoard(s1) && b[s1] == makePiece(WHITE, PAWN)) return true;
      if (onBoard(s2) && b[s2] == makePiece(WHITE, PAWN)) return true;
    } else {
      int s1 = sq + 15, s2 = sq + 17;
      if (onBoard(s1) && b[s1] == makePiece(BLACK, PAWN)) return true;
      if (onBoard(s2) && b[s2] == makePiece(BLACK, PAWN)) return true;
    }
    int knight = makePiece(by, KNIGHT), kingP = makePiece(by, KING);
    for (int i = 0; i < 8; i++) {
      int s = sq + KNIGHT_D[i];
      if (onBoard(s) && b[s] == knight) return true;
      s = sq + KING_D[i];
      if (onBoard(s) && b[s] == kingP) return true;
    }
    int bishop = makePiece(by, BISHOP), rook = makePiece(by, ROOK), queen = makePiece(by, QUEEN);
    for (int i = 0; i < 4; i++) {
      int d = BISHOP_D[i];
      for (int s = sq + d; onBoard(s); s += d) {
        int p = b[s];
        if (p) {
          if (p == bishop || p == queen) return true;
          break;
        }
      }
      d = ROOK_D[i];
      for (int s = sq + d; onBoard(s); s += d) {
        int p = b[s];
        if (p) {
          if (p == rook || p == queen) return true;
          break;
        }
      }
    }
    return false;
  }

  bool inCheck() const { return attacked(king[side], side ^ 1); }

  // Generates pseudo-legal moves. capturesOnly also includes queen promotions.
  int generate(Move* out, bool capturesOnly) const {
    int n = 0;
    int us = side, them = side ^ 1;
    for (int sq = 0; sq < 128; sq++) {
      if (!onBoard(sq)) {
        sq += 7;
        continue;
      }
      int p = b[sq];
      if (!p || pieceColor(p) != us) continue;
      int t = pieceType(p);
      if (t == PAWN) {
        int fwd = us == WHITE ? 16 : -16;
        int startRank = us == WHITE ? 1 : 6;
        int promoRank = us == WHITE ? 7 : 0;
        int to = sq + fwd;
        if (onBoard(to) && !b[to]) {
          if (rankOf(to) == promoRank) {
            out[n++] = mkMove(sq, to, QUEEN);
            if (!capturesOnly) {
              out[n++] = mkMove(sq, to, KNIGHT);
              out[n++] = mkMove(sq, to, ROOK);
              out[n++] = mkMove(sq, to, BISHOP);
            }
          } else if (!capturesOnly) {
            out[n++] = mkMove(sq, to);
            int to2 = to + fwd;
            if (rankOf(sq) == startRank && !b[to2]) out[n++] = mkMove(sq, to2, 0, F_DOUBLE);
          }
        }
        for (int side2 = -1; side2 <= 1; side2 += 2) {
          int c = sq + fwd + side2;
          if (!onBoard(c)) continue;
          if (b[c] && pieceColor(b[c]) == them) {
            if (rankOf(c) == promoRank) {
              out[n++] = mkMove(sq, c, QUEEN, F_CAPTURE);
              if (!capturesOnly) {
                out[n++] = mkMove(sq, c, KNIGHT, F_CAPTURE);
                out[n++] = mkMove(sq, c, ROOK, F_CAPTURE);
                out[n++] = mkMove(sq, c, BISHOP, F_CAPTURE);
              }
            } else {
              out[n++] = mkMove(sq, c, 0, F_CAPTURE);
            }
          } else if (c == ep) {
            out[n++] = mkMove(sq, c, 0, F_CAPTURE | F_EP);
          }
        }
      } else if (t == KNIGHT || t == KING) {
        const int* d = t == KNIGHT ? KNIGHT_D : KING_D;
        for (int i = 0; i < 8; i++) {
          int to = sq + d[i];
          if (!onBoard(to)) continue;
          int q = b[to];
          if (!q) {
            if (!capturesOnly) out[n++] = mkMove(sq, to);
          } else if (pieceColor(q) == them) {
            out[n++] = mkMove(sq, to, 0, F_CAPTURE);
          }
        }
        if (t == KING && !capturesOnly) {
          if (us == WHITE && sq == 0x04) {
            if ((castle & 1) && !b[0x05] && !b[0x06] && b[0x07] == makePiece(WHITE, ROOK) && !attacked(0x04, BLACK) &&
                !attacked(0x05, BLACK) && !attacked(0x06, BLACK))
              out[n++] = mkMove(0x04, 0x06, 0, F_CASTLE);
            if ((castle & 2) && !b[0x03] && !b[0x02] && !b[0x01] && b[0x00] == makePiece(WHITE, ROOK) &&
                !attacked(0x04, BLACK) && !attacked(0x03, BLACK) && !attacked(0x02, BLACK))
              out[n++] = mkMove(0x04, 0x02, 0, F_CASTLE);
          } else if (us == BLACK && sq == 0x74) {
            if ((castle & 4) && !b[0x75] && !b[0x76] && b[0x77] == makePiece(BLACK, ROOK) && !attacked(0x74, WHITE) &&
                !attacked(0x75, WHITE) && !attacked(0x76, WHITE))
              out[n++] = mkMove(0x74, 0x76, 0, F_CASTLE);
            if ((castle & 8) && !b[0x73] && !b[0x72] && !b[0x71] && b[0x70] == makePiece(BLACK, ROOK) &&
                !attacked(0x74, WHITE) && !attacked(0x73, WHITE) && !attacked(0x72, WHITE))
              out[n++] = mkMove(0x74, 0x72, 0, F_CASTLE);
          }
        }
      } else {
        const int* d = (t == BISHOP) ? BISHOP_D : ROOK_D;
        int dirs = 4;
        int dirList[8];
        if (t == QUEEN) {
          for (int i = 0; i < 4; i++) {
            dirList[i] = BISHOP_D[i];
            dirList[i + 4] = ROOK_D[i];
          }
          d = dirList;
          dirs = 8;
        }
        for (int i = 0; i < dirs; i++) {
          for (int to = sq + d[i]; onBoard(to); to += d[i]) {
            int q = b[to];
            if (!q) {
              if (!capturesOnly) out[n++] = mkMove(sq, to);
            } else {
              if (pieceColor(q) == them) out[n++] = mkMove(sq, to, 0, F_CAPTURE);
              break;
            }
          }
        }
      }
    }
    return n;
  }

  // Makes a pseudo-legal move. Returns false (and restores the position) if it leaves the king in check.
  bool make(Move m, Undo& u) {
    const Keys& k = keys();
    int from = mFrom(m), to = mTo(m), flags = mFlags(m), promo = mPromo(m);
    int p = b[from];
    int us = side;
    u.move = m;
    u.captured = b[to];
    u.castle = castle;
    u.ep = (int8_t)ep;
    u.halfmove = (uint8_t)(halfmove > 255 ? 255 : halfmove);
    u.hash = hash;

    if (ep >= 0) hash ^= k.epFile[fileOf(ep)];
    ep = -1;
    hash ^= k.castle[castle];

    if (flags & F_EP) {
      int capSq = to + (us == WHITE ? -16 : 16);
      u.captured = b[capSq];
      hash ^= k.piece[(int)b[capSq]][sq64(capSq)];
      b[capSq] = EMPTY;
    } else if (u.captured) {
      hash ^= k.piece[(int)u.captured][sq64(to)];
    }

    hash ^= k.piece[p][sq64(from)];
    b[from] = EMPTY;
    int placed = promo ? makePiece(us, promo) : p;
    b[to] = (int8_t)placed;
    hash ^= k.piece[placed][sq64(to)];

    if (flags & F_CASTLE) {
      int rf, rt;
      if (to == from + 2) {
        rf = from + 3;
        rt = from + 1;
      } else {
        rf = from - 4;
        rt = from - 1;
      }
      int rook = b[rf];
      b[rf] = EMPTY;
      b[rt] = (int8_t)rook;
      hash ^= k.piece[rook][sq64(rf)] ^ k.piece[rook][sq64(rt)];
    }
    if (pieceType(p) == KING) king[us] = to;

    castle &= CASTLE_MASK[from] & CASTLE_MASK[to];
    hash ^= k.castle[castle];

    if (flags & F_DOUBLE) {
      int epSq = (from + to) / 2;
      // Only record the ep square if an enemy pawn can actually capture
      int them = us ^ 1;
      int enemyPawn = makePiece(them, PAWN);
      if ((onBoard(to - 1) && b[to - 1] == enemyPawn) || (onBoard(to + 1) && b[to + 1] == enemyPawn)) {
        ep = epSq;
        hash ^= k.epFile[fileOf(ep)];
      }
    }

    halfmove = (pieceType(p) == PAWN || u.captured) ? 0 : halfmove + 1;
    if (us == BLACK) fullmove++;
    side ^= 1;
    hash ^= k.side;

    if (attacked(king[us], side)) {
      unmake(u);
      return false;
    }
    return true;
  }

  void unmake(const Undo& u) {
    Move m = u.move;
    int from = mFrom(m), to = mTo(m), flags = mFlags(m), promo = mPromo(m);
    side ^= 1;
    int us = side;
    if (us == BLACK) fullmove--;
    int p = b[to];
    if (promo) p = makePiece(us, PAWN);
    b[from] = (int8_t)p;
    if (flags & F_EP) {
      b[to] = EMPTY;
      b[to + (us == WHITE ? -16 : 16)] = u.captured;
    } else {
      b[to] = u.captured;
    }
    if (flags & F_CASTLE) {
      int rf, rt;
      if (to == from + 2) {
        rf = from + 3;
        rt = from + 1;
      } else {
        rf = from - 4;
        rt = from - 1;
      }
      b[rf] = b[rt];
      b[rt] = EMPTY;
    }
    if (pieceType(p) == KING) king[us] = from;
    castle = u.castle;
    ep = u.ep;
    halfmove = u.halfmove;
    hash = u.hash;
  }

  void makeNull(Undo& u) {
    const Keys& k = keys();
    u.move = 0;
    u.ep = (int8_t)ep;
    u.hash = hash;
    u.halfmove = (uint8_t)(halfmove > 255 ? 255 : halfmove);
    if (ep >= 0) hash ^= k.epFile[fileOf(ep)];
    ep = -1;
    side ^= 1;
    hash ^= k.side;
    halfmove++;
  }
  void unmakeNull(const Undo& u) {
    side ^= 1;
    ep = u.ep;
    hash = u.hash;
    halfmove = u.halfmove;
  }

  bool hasNonPawnMaterial(int color) const {
    for (int sq = 0; sq < 128; sq++) {
      if (!onBoard(sq)) {
        sq += 7;
        continue;
      }
      int p = b[sq];
      if (p && pieceColor(p) == color) {
        int t = pieceType(p);
        if (t != PAWN && t != KING) return true;
      }
    }
    return false;
  }

  bool insufficientMaterial() const {
    int minors[2] = {0, 0};
    int bishopColor[2] = {-1, -1};
    bool mixedBishops = false;
    for (int sq = 0; sq < 128; sq++) {
      if (!onBoard(sq)) {
        sq += 7;
        continue;
      }
      int p = b[sq];
      if (!p) continue;
      int t = pieceType(p), c = pieceColor(p);
      if (t == PAWN || t == ROOK || t == QUEEN) return false;
      if (t == KNIGHT || t == BISHOP) {
        minors[c]++;
        if (t == BISHOP) {
          int sc = (rankOf(sq) + fileOf(sq)) & 1;
          if (bishopColor[c] >= 0 && bishopColor[c] != sc) mixedBishops = true;
          bishopColor[c] = sc;
        }
      }
    }
    if (minors[0] + minors[1] <= 1) return true;
    // K+B vs K+B with bishops on the same color
    if (minors[0] == 1 && minors[1] == 1 && bishopColor[0] >= 0 && bishopColor[1] >= 0 && !mixedBishops &&
        bishopColor[0] == bishopColor[1])
      return true;
    return false;
  }

  // Static evaluation from the side to move's point of view
  int evaluate(bool positional) const {
    int mat[2] = {0, 0};
    int mg[2] = {0, 0};
    int eg[2] = {0, 0};
    int phase = 0;
    int bishops[2] = {0, 0};
    int pawnsOnFile[2][8] = {{0}};
    int pawnMinRank[2][8], pawnMaxRank[2][8];
    for (int f = 0; f < 8; f++) {
      pawnMinRank[0][f] = pawnMinRank[1][f] = 8;
      pawnMaxRank[0][f] = pawnMaxRank[1][f] = -1;
    }
    for (int sq = 0; sq < 128; sq++) {
      if (!onBoard(sq)) {
        sq += 7;
        continue;
      }
      int p = b[sq];
      if (!p) continue;
      int t = pieceType(p), c = pieceColor(p);
      mat[c] += PIECE_VALUE[t];
      phase += PHASE_WEIGHT[t];
      if (t == BISHOP) bishops[c]++;
      if (t == PAWN) {
        int f = fileOf(sq), r = rankOf(sq);
        pawnsOnFile[c][f]++;
        if (r < pawnMinRank[c][f]) pawnMinRank[c][f] = r;
        if (r > pawnMaxRank[c][f]) pawnMaxRank[c][f] = r;
      }
      if (!positional) continue;
      int idx = c == WHITE ? (7 - rankOf(sq)) * 8 + fileOf(sq) : rankOf(sq) * 8 + fileOf(sq);
      if (t == KING) {
        mg[c] += PST_KING_MG[idx];
        eg[c] += PST_KING_EG[idx];
      } else {
        mg[c] += PST[t][idx];
        eg[c] += PST[t][idx];
      }
    }
    int score = mat[WHITE] - mat[BLACK];
    if (positional) {
      if (phase > 24) phase = 24;
      // Pawn structure: passed, doubled and isolated pawns
      for (int c = 0; c < 2; c++) {
        int sign = c == WHITE ? 1 : -1;
        int them = c ^ 1;
        for (int f = 0; f < 8; f++) {
          if (!pawnsOnFile[c][f]) continue;
          if (pawnsOnFile[c][f] > 1) {
            mg[c] -= 10 * (pawnsOnFile[c][f] - 1);
            eg[c] -= 20 * (pawnsOnFile[c][f] - 1);
          }
          bool isolated = (f == 0 || !pawnsOnFile[c][f - 1]) && (f == 7 || !pawnsOnFile[c][f + 1]);
          if (isolated) {
            mg[c] -= 10;
            eg[c] -= 10;
          }
          // Most advanced pawn on this file
          int r = c == WHITE ? pawnMaxRank[c][f] : pawnMinRank[c][f];
          bool passed = true;
          for (int ff = f - 1; ff <= f + 1 && passed; ff++) {
            if (ff < 0 || ff > 7 || !pawnsOnFile[them][ff]) continue;
            if (c == WHITE && pawnMaxRank[them][ff] > r) passed = false;
            if (c == BLACK && pawnMinRank[them][ff] < r) passed = false;
          }
          if (passed) {
            int rel = c == WHITE ? r : 7 - r;
            mg[c] += PASSED_BONUS[rel] / 2;
            eg[c] += PASSED_BONUS[rel];
          }
        }
        (void)sign;
      }
      if (bishops[WHITE] >= 2) {
        mg[WHITE] += 30;
        eg[WHITE] += 40;
      }
      if (bishops[BLACK] >= 2) {
        mg[BLACK] += 30;
        eg[BLACK] += 40;
      }
      int mgScore = mg[WHITE] - mg[BLACK];
      int egScore = eg[WHITE] - eg[BLACK];
      score += (mgScore * phase + egScore * (24 - phase)) / 24;

      // Mop-up: help the winning side to drive the lone king to the edge and deliver mate
      int diff = mat[WHITE] - mat[BLACK];
      if ((diff >= 400 || diff <= -400) && phase <= 8) {
        int winner = diff > 0 ? WHITE : BLACK;
        int loser = winner ^ 1;
        bool loserHasPawns = false;
        for (int f = 0; f < 8; f++)
          if (pawnsOnFile[loser][f]) loserHasPawns = true;
        if (!loserHasPawns) {
          int lk = king[loser], wk = king[winner];
          int lf = fileOf(lk), lr = rankOf(lk);
          int centerDist = (lf < 4 ? 3 - lf : lf - 4) + (lr < 4 ? 3 - lr : lr - 4);
          int kingDist = abs(fileOf(lk) - fileOf(wk)) + abs(rankOf(lk) - rankOf(wk));
          int mop = 10 * centerDist + 4 * (14 - kingDist);
          score += winner == WHITE ? mop : -mop;
        }
      }
    }
    return side == WHITE ? score : -score;
  }
};

static void moveToUci(Move m, char* out) {
  int from = mFrom(m), to = mTo(m);
  out[0] = (char)('a' + fileOf(from));
  out[1] = (char)('1' + rankOf(from));
  out[2] = (char)('a' + fileOf(to));
  out[3] = (char)('1' + rankOf(to));
  int pr = mPromo(m);
  if (pr) {
    out[4] = " pnbrqk"[pr];
    out[5] = 0;
  } else {
    out[4] = 0;
  }
}

static int legalMoves(Position& pos, Move* out) {
  Move tmp[256];
  int n = pos.generate(tmp, false), cnt = 0;
  Undo u;
  for (int i = 0; i < n; i++) {
    if (pos.make(tmp[i], u)) {
      pos.unmake(u);
      out[cnt++] = tmp[i];
    }
  }
  return cnt;
}

static bool findUciMove(Position& pos, const char* uci, Move& found) {
  Move moves[256];
  int n = legalMoves(pos, moves);
  char buf[6];
  for (int i = 0; i < n; i++) {
    moveToUci(moves[i], buf);
    if (strcmp(buf, uci) == 0) {
      found = moves[i];
      return true;
    }
    // Accept a 4-char move for a queen promotion
    if (strlen(uci) == 4 && mPromo(moves[i]) == QUEEN && strncmp(buf, uci, 4) == 0) {
      found = moves[i];
      return true;
    }
  }
  return false;
}

// ---------------------------------------------------------------------------
// Search
// ---------------------------------------------------------------------------
struct TTEntry {
  uint32_t key;
  uint32_t move;
  int16_t score;
  int8_t depth;
  uint8_t flag; // 0 = empty, 1 = exact, 2 = lower bound, 3 = upper bound
};

struct Random {
  uint32_t s;
  explicit Random(uint32_t seed) : s(seed ? seed : 0x12345678u) {}
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  int range(int lo, int hi) { return lo + (int)(next() % (uint32_t)(hi - lo + 1)); }
};

struct Searcher {
  Position pos;
  LevelSettings cfg;
  Move moveStack[MOVE_STACK];
  int32_t scoreStack[MOVE_STACK];
  Undo undo[MAX_PLY + 8];
  uint64_t pathHash[MAX_PLY + 8 + 256];
  int pathBase; // number of game-history hashes stored before ply 0
  Move killers[MAX_PLY + 8][2];
  int32_t history[16][64];
  TTEntry* tt;
  uint32_t ttMask;
  uint32_t nodes;
  uint32_t startMs;
  MillisFn millisFn;
  YieldFn yieldFn;
  bool stop;
  Move rootBest;

  void checkLimits() {
    if ((nodes & 2047) == 0) {
      if (yieldFn) yieldFn();
      if (cfg.maxNodes && nodes >= cfg.maxNodes) stop = true;
      if (cfg.maxTimeMs && millisFn && (millisFn() - startMs) >= cfg.maxTimeMs) stop = true;
    }
  }

  bool isRepetition(int ply) const {
    // Look back through positions with the same side to move, limited by the halfmove clock
    int idx = pathBase + ply;
    int limit = pos.halfmove;
    for (int back = 2; back <= limit && idx - back >= 0; back += 2)
      if (pathHash[idx - back] == pos.hash) return true;
    return false;
  }

  void scoreMoves(Move* moves, int32_t* scores, int n, Move ttMove, int ply) {
    for (int i = 0; i < n; i++) {
      Move m = moves[i];
      int32_t s;
      if (m == ttMove) {
        s = 10000000;
      } else if (mFlags(m) & F_CAPTURE) {
        int victim = (mFlags(m) & F_EP) ? PAWN : pieceType(pos.b[mTo(m)]);
        int attacker = pieceType(pos.b[mFrom(m)]);
        s = 1000000 + victim * 100 - attacker;
        if (mPromo(m)) s += 50000;
      } else if (mPromo(m) == QUEEN) {
        s = 900000;
      } else if (m == killers[ply][0]) {
        s = 800000;
      } else if (m == killers[ply][1]) {
        s = 700000;
      } else {
        s = history[(int)pos.b[mFrom(m)]][sq64(mTo(m))];
        if (mPromo(m)) s -= 100000; // under-promotions last
      }
      scores[i] = s;
    }
  }

  static void pickNext(Move* moves, int32_t* scores, int n, int i) {
    int best = i;
    for (int j = i + 1; j < n; j++)
      if (scores[j] > scores[best]) best = j;
    if (best != i) {
      Move tm = moves[i];
      moves[i] = moves[best];
      moves[best] = tm;
      int32_t ts = scores[i];
      scores[i] = scores[best];
      scores[best] = ts;
    }
  }

  int quiesce(int alpha, int beta, int ply, int stackTop) {
    nodes++;
    checkLimits();
    if (stop) return 0;
    int standPat = pos.evaluate(cfg.positional);
    if (!cfg.quiescence || ply >= MAX_PLY) return standPat;
    if (standPat >= beta) return standPat;
    if (standPat > alpha) alpha = standPat;
    if (stackTop + 256 > MOVE_STACK) return standPat;
    Move* moves = moveStack + stackTop;
    int32_t* scores = scoreStack + stackTop;
    int n = pos.generate(moves, true);
    scoreMoves(moves, scores, n, 0, ply);
    for (int i = 0; i < n; i++) {
      pickNext(moves, scores, n, i);
      Move m = moves[i];
      // Delta pruning: skip captures that can't raise alpha even with a big margin
      if (!mPromo(m)) {
        int victim = (mFlags(m) & F_EP) ? PAWN : pieceType(pos.b[mTo(m)]);
        if (standPat + PIECE_VALUE[victim] + 200 < alpha) continue;
      }
      Undo& u = undo[ply];
      if (!pos.make(m, u)) continue;
      int score = -quiesce(-beta, -alpha, ply + 1, stackTop + n);
      pos.unmake(u);
      if (stop) return 0;
      if (score > alpha) {
        alpha = score;
        if (score >= beta) return score;
      }
    }
    return alpha;
  }

  void ttStore(int depth, int score, int flag, Move m, int ply) {
    if (!tt) return;
    if (score > MATE_BOUND) score += ply;
    else if (score < -MATE_BOUND) score -= ply;
    TTEntry& e = tt[(uint32_t)pos.hash & ttMask];
    uint32_t key = (uint32_t)(pos.hash >> 32);
    if (e.flag && e.key == key && e.depth > depth && flag != 1) return;
    e.key = key;
    e.move = m;
    e.score = (int16_t)score;
    e.depth = (int8_t)depth;
    e.flag = (uint8_t)flag;
  }

  int search(int depth, int alpha, int beta, int ply, int stackTop, bool allowNull) {
    pathHash[pathBase + ply] = pos.hash;
    bool inCheck = pos.inCheck();
    if (inCheck && ply < MAX_PLY - 8) depth++;
    if (depth <= 0) return quiesce(alpha, beta, ply, stackTop);
    nodes++;
    checkLimits();
    if (stop) return 0;

    if (ply > 0) {
      if (pos.halfmove >= 100 || isRepetition(ply)) return 0;
      if (pos.insufficientMaterial()) return 0;
      // Mate distance pruning
      int mateAlpha = alpha > -MATE + ply ? alpha : -MATE + ply;
      int mateBeta = beta < MATE - ply - 1 ? beta : MATE - ply - 1;
      if (mateAlpha >= mateBeta) return mateAlpha;
    }
    if (ply >= MAX_PLY) return pos.evaluate(cfg.positional);

    Move ttMove = 0;
    if (tt) {
      TTEntry& e = tt[(uint32_t)pos.hash & ttMask];
      if (e.flag && e.key == (uint32_t)(pos.hash >> 32)) {
        ttMove = e.move;
        if (ply > 0 && e.depth >= depth) {
          int s = e.score;
          if (s > MATE_BOUND) s -= ply;
          else if (s < -MATE_BOUND) s += ply;
          if (e.flag == 1) return s;
          if (e.flag == 2 && s >= beta) return s;
          if (e.flag == 3 && s <= alpha) return s;
        }
      }
    }

    bool pvNode = beta - alpha > 1;
    // Null move pruning
    if (allowNull && !inCheck && !pvNode && depth >= 3 && pos.hasNonPawnMaterial(pos.side) &&
        pos.evaluate(cfg.positional) >= beta) {
      Undo& u = undo[ply];
      pos.makeNull(u);
      int r = depth >= 6 ? 3 : 2;
      int score = -search(depth - 1 - r, -beta, -beta + 1, ply + 1, stackTop, false);
      pos.unmakeNull(u);
      if (stop) return 0;
      if (score >= beta && score < MATE_BOUND) return beta;
    }

    if (stackTop + 256 > MOVE_STACK) return pos.evaluate(cfg.positional);
    Move* moves = moveStack + stackTop;
    int32_t* scores = scoreStack + stackTop;
    int n = pos.generate(moves, false);
    scoreMoves(moves, scores, n, ttMove, ply);

    int legal = 0;
    int bestScore = -INF;
    Move bestMove = 0;
    int origAlpha = alpha;
    for (int i = 0; i < n; i++) {
      pickNext(moves, scores, n, i);
      Move m = moves[i];
      Undo& u = undo[ply];
      if (!pos.make(m, u)) continue;
      legal++;
      int score;
      bool quiet = !(mFlags(m) & F_CAPTURE) && !mPromo(m);
      if (legal == 1) {
        score = -search(depth - 1, -beta, -alpha, ply + 1, stackTop + n, true);
      } else {
        // Late move reduction for quiet moves searched late
        int reduction = 0;
        if (quiet && depth >= 3 && legal > 4 && !inCheck && !pos.inCheck()) reduction = 1;
        score = -search(depth - 1 - reduction, -alpha - 1, -alpha, ply + 1, stackTop + n, true);
        if (!stop && score > alpha && (reduction || score < beta))
          score = -search(depth - 1, -beta, -alpha, ply + 1, stackTop + n, true);
      }
      pos.unmake(u);
      if (stop) return 0;
      if (score > bestScore) {
        bestScore = score;
        bestMove = m;
        if (ply == 0) rootBest = m;
        if (score > alpha) {
          alpha = score;
          if (score >= beta) {
            if (quiet) {
              if (killers[ply][0] != m) {
                killers[ply][1] = killers[ply][0];
                killers[ply][0] = m;
              }
              int32_t& h = history[(int)pos.b[mFrom(m)]][sq64(mTo(m))];
              h += depth * depth;
              if (h > 600000) {
                for (int a = 0; a < 16; a++)
                  for (int b2 = 0; b2 < 64; b2++) history[a][b2] /= 2;
              }
            }
            break;
          }
        }
      }
    }
    if (!legal) return inCheck ? -MATE + ply : 0;
    int flag = bestScore >= beta ? 2 : (bestScore > origAlpha ? 1 : 3);
    ttStore(depth, bestScore, flag, bestMove, ply);
    return bestScore;
  }
};

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
LevelSettings levelSettings(int level) {
  if (level < 1) level = 1;
  if (level > NUM_LEVELS) level = NUM_LEVELS;
  //                       depth  nodes    timeMs noise random qsearch positional
  static const LevelSettings LEVELS[NUM_LEVELS] = {
      {1, 0, 2000, 250, 45, false, false},      // 1: just knows the rules, grabs pieces now and then
      {1, 0, 2000, 150, 25, true, false},       // 2: takes free pieces, still blunders a lot
      {1, 0, 2000, 80, 12, true, true},         // 3: takes free pieces, some sense of good squares
      {2, 0, 3000, 80, 8, true, true},          // 4: sees simple threats
      {2, 0, 3000, 30, 2, true, true},          // 5: avoids most one-move blunders
      {3, 80000, 5000, 15, 0, true, true},      // 6: club beginner
      {5, 300000, 8000, 0, 0, true, true},      // 7: hobby player
      {24, 1200000, 15000, 0, 0, true, true},   // 8: as strong as the ESP32 allows in ~15 s
  };
  return LEVELS[level - 1];
}

const char* levelName(int level) {
  static const char* NAMES[NUM_LEVELS] = {"Level 1 (Beginner)", "Level 2", "Level 3", "Level 4",
                                          "Level 5",             "Level 6", "Level 7", "Level 8 (Max)"};
  if (level < 1) level = 1;
  if (level > NUM_LEVELS) level = NUM_LEVELS;
  return NAMES[level - 1];
}

Result findBestMove(const char* fen, const LevelSettings& settings, uint32_t seed, MillisFn millisFn, YieldFn yieldFn,
                    uint32_t ttEntries, const char* const* historyFens, int historyCount) {
  Result res;
  memset(&res, 0, sizeof(res));
  Searcher* s = new (std::nothrow) Searcher();
  if (!s) return res;
  memset(s->killers, 0, sizeof(s->killers));
  memset(s->history, 0, sizeof(s->history));
  s->cfg = settings;
  s->millisFn = millisFn;
  s->yieldFn = yieldFn;
  s->startMs = millisFn ? millisFn() : 0;
  s->nodes = 0;
  s->stop = false;
  s->rootBest = 0;
  s->pathBase = 0;
  s->tt = nullptr;
  s->ttMask = 0;

  if (!s->pos.loadFen(fen)) {
    delete s;
    return res;
  }

  // Game history for repetition detection (only the last 256 positions are kept)
  if (historyFens && historyCount > 0) {
    int first = historyCount > 256 ? historyCount - 256 : 0;
    Position tmp;
    for (int i = first; i < historyCount; i++) {
      if (tmp.loadFen(historyFens[i])) s->pathHash[s->pathBase++] = tmp.hash;
    }
  }

  if (ttEntries) {
    uint32_t size = 1;
    while ((size << 1) <= ttEntries) size <<= 1;
    s->tt = new (std::nothrow) TTEntry[size];
    if (s->tt) {
      memset(s->tt, 0, sizeof(TTEntry) * size);
      s->ttMask = size - 1;
    }
  }

  Random rng(seed);
  Move rootMoves[256];
  int rootCount = legalMoves(s->pos, rootMoves);
  if (rootCount == 0) {
    delete[] s->tt;
    delete s;
    return res;
  }

  Move chosen = rootMoves[0];
  int bestScore = 0;
  int depthDone = 0;

  if (settings.randomMovePct && (int)(rng.next() % 100) < settings.randomMovePct) {
    // Beginner levels: sometimes just play any legal move
    chosen = rootMoves[rng.next() % (uint32_t)rootCount];
    bestScore = s->pos.evaluate(settings.positional);
    depthDone = 0;
  } else if (settings.noiseCp > 0) {
    // Weak levels: score every root move with a full window, add noise, pick the best noisy score
    int32_t rootScores[256];
    for (int i = 0; i < rootCount; i++) rootScores[i] = 0;
    for (int depth = 1; depth <= settings.maxDepth; depth++) {
      int32_t tmpScores[256];
      bool complete = true;
      for (int i = 0; i < rootCount; i++) {
        Undo u;
        s->pathHash[s->pathBase] = s->pos.hash;
        s->pos.make(rootMoves[i], u);
        int sc = -s->search(depth - 1, -INF, INF, 1, 0, true);
        s->pos.unmake(u);
        if (s->stop) {
          complete = false;
          break;
        }
        tmpScores[i] = sc;
      }
      if (!complete) break;
      for (int i = 0; i < rootCount; i++) rootScores[i] = tmpScores[i];
      depthDone = depth;
    }
    int bestNoisy = -INF * 2;
    bestScore = -INF;
    for (int i = 0; i < rootCount; i++) {
      if (rootScores[i] > bestScore) bestScore = rootScores[i];
      int sc = rootScores[i];
      // Mates are never hidden by noise for the side delivering it at higher levels, but beginners may miss them
      int noisy = sc + rng.range(-settings.noiseCp, settings.noiseCp);
      if (noisy > bestNoisy) {
        bestNoisy = noisy;
        chosen = rootMoves[i];
      }
    }
  } else {
    // Full strength: iterative deepening with aspiration-free PVS
    Move lastBest = rootMoves[0];
    for (int depth = 1; depth <= settings.maxDepth; depth++) {
      s->rootBest = 0;
      int sc = s->search(depth, -INF, INF, 0, 0, true);
      if (s->stop) {
        // rootBest is only updated after a root move was searched completely, so a move found in an
        // unfinished iteration has a proven score and is at least as good as the previous best
        if (s->rootBest) lastBest = s->rootBest;
        break;
      }
      if (s->rootBest) lastBest = s->rootBest;
      bestScore = sc;
      depthDone = depth;
      if (sc > MATE_BOUND || sc < -MATE_BOUND) break; // mate found, no need to search deeper
    }
    chosen = lastBest;
  }

  moveToUci(chosen, res.uci);
  res.ok = true;
  res.depth = depthDone;
  res.nodes = s->nodes;
  res.scoreCp = s->pos.side == WHITE ? bestScore : -bestScore;
  res.timeMs = millisFn ? millisFn() - s->startMs : 0;
  delete[] s->tt;
  delete s;
  return res;
}

static uint64_t perftRec(Position& pos, int depth) {
  Move moves[256];
  int n = pos.generate(moves, false);
  uint64_t total = 0;
  Undo u;
  for (int i = 0; i < n; i++) {
    if (!pos.make(moves[i], u)) continue;
    total += depth <= 1 ? 1 : perftRec(pos, depth - 1);
    pos.unmake(u);
  }
  return total;
}

uint64_t perft(const char* fen, int depth) {
  Position pos;
  if (!pos.loadFen(fen)) return 0;
  if (depth <= 0) return 1;
  return perftRec(pos, depth);
}

bool playUci(char* fenInOut, const char* uci) {
  Position pos;
  if (!pos.loadFen(fenInOut)) return false;
  Move m;
  if (!findUciMove(pos, uci, m)) return false;
  Undo u;
  pos.make(m, u);
  pos.toFen(fenInOut);
  return true;
}

int gameStatus(const char* fen) {
  Position pos;
  if (!pos.loadFen(fen)) return -1;
  Move moves[256];
  int n = legalMoves(pos, moves);
  if (n == 0) return pos.inCheck() ? 1 : 2;
  if (pos.insufficientMaterial()) return 3;
  if (pos.halfmove >= 100) return 4;
  return 0;
}

int evaluateFen(const char* fen) {
  Position pos;
  if (!pos.loadFen(fen)) return 0;
  int s = pos.evaluate(true);
  return pos.side == WHITE ? s : -s;
}

} // namespace LocalEngine
