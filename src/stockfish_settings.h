#ifndef STOCKFISH_SETTINGS_H
#define STOCKFISH_SETTINGS_H

#include <stdint.h>

// Stockfish Engine Settings
struct StockfishSettings {
  int depth;      // Search depth (5-15, higher = stronger but slower)
  int timeoutMs;  // API timeout in milliseconds
  int maxRetries; // Max API call retries on failure

  StockfishSettings(int depth = 5, int timeoutMs = 60000, int maxRetries = 3) : depth(depth), timeoutMs(timeoutMs), maxRetries(maxRetries) {}

  // Difficulty presets
  static StockfishSettings easy() { return {5, 15000}; }
  static StockfishSettings medium() { return {8, 25000}; }
  static StockfishSettings hard() { return {11, 45000}; }
  static StockfishSettings expert() { return {15, 60000}; }
};

// Bot configuration structure
struct BotConfig {
  StockfishSettings stockfishSettings;
  bool playerIsWhite;
  uint8_t localLevel; // 0 = Stockfish online, 1..LocalEngine::NUM_LEVELS = offline engine on the ESP32
};

// Offline engine level used when Stockfish is unreachable. Even Stockfish at depth 5 plays without
// deliberate mistakes, so it maps to the upper offline levels.
inline uint8_t offlineLevelForStockfishDepth(int depth) {
  if (depth <= 5) return 6; // Easy
  if (depth <= 8) return 7; // Medium
  return 8;                 // Hard, Expert
}

// Saved games store the bot difficulty in one byte: Stockfish depth (<100) or 100 + offline level
static constexpr uint8_t LOCAL_LEVEL_HISTORY_OFFSET = 100;
inline uint8_t botHistoryCode(const BotConfig& cfg) {
  return cfg.localLevel ? (uint8_t)(LOCAL_LEVEL_HISTORY_OFFSET + cfg.localLevel) : (uint8_t)cfg.stockfishSettings.depth;
}
inline void applyBotHistoryCode(BotConfig& cfg, uint8_t code) {
  if (code > LOCAL_LEVEL_HISTORY_OFFSET) {
    cfg.localLevel = code - LOCAL_LEVEL_HISTORY_OFFSET;
  } else {
    cfg.localLevel = 0;
    cfg.stockfishSettings = StockfishSettings(code);
  }
}

#endif // STOCKFISH_SETTINGS_H