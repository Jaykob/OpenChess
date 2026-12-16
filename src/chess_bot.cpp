#include "chess_bot.h"
#include "chess_utils.h"
#include "led_colors.h"
#include "local_engine.h"
#include "move_history.h"
#include "stockfish_api.h"
#include "web_logger.h"
#include "wifi_manager_esp32.h"
#include <Arduino.h>
#include <atomic>
#include <new>
#include <esp_heap_caps.h>
#include <esp_system.h>

ChessBot::ChessBot(BoardDriver* bd, ChessEngine* ce, WiFiManagerESP32* wm, MoveHistory* mh, BotConfig cfg) : ChessGame(bd, ce, wm, mh), botConfig(cfg), currentEvaluation(0.0) {}

void ChessBot::begin() {
  webLog.println("=== Starting Chess Bot Mode ===");
  webLog.printf("Player plays: %s\n", botConfig.playerIsWhite ? "White" : "Black");
  webLog.printf("Bot plays: %s\n", botConfig.playerIsWhite ? "Black" : "White");
  if (botConfig.localLevel)
    webLog.printf("Bot Difficulty: offline engine, %s\n", LocalEngine::levelName(botConfig.localLevel));
  else
    webLog.printf("Bot Difficulty: Stockfish online, Depth %d, Timeout %dms\n", botConfig.stockfishSettings.depth, botConfig.stockfishSettings.timeoutMs);
  webLog.println("====================================");
  if (!botConfig.localLevel && !wifiManager->ensureConnected()) {
    // No internet: play offline at full strength instead of refusing to start
    botConfig.localLevel = offlineLevelForStockfishDepth(botConfig.stockfishSettings.depth);
    webLog.printf("No WiFi connection for Stockfish. The offline engine plays instead (%s).\n", LocalEngine::levelName(botConfig.localLevel));
  }
  initializeBoard();
  if (moveHistory->hasLiveGame()) {
    if (!resumeLiveGameIfBoardMatches()) {
      gameOver = true;
      return;
    }
  } else {
    moveHistory->startGame(GAME_MODE_BOT, botConfig.playerIsWhite ? 'w' : 'b', botHistoryCode(botConfig));
    moveHistory->addFen(currentFEN());
  }
  waitForBoardSetup(board);
}

void ChessBot::update() {
  if (gameOver)
    return;

  boardDriver->readSensors();

  // Check for physical resign/draw gesture (both kings lifted)
  if (checkPhysicalResignOrDraw()) return;

  if ((botConfig.playerIsWhite && currentTurn == 'w') || (!botConfig.playerIsWhite && currentTurn == 'b')) {
    // Player's turn
    int fromRow, fromCol, toRow, toCol;
    char piece;
    if (tryPlayerMove(currentTurn, fromRow, fromCol, toRow, toCol)) {
      applyMove(fromRow, fromCol, toRow, toCol);
      updateGameStatus();
      wifiManager->updateBoardState(currentFEN(), currentEvaluation);
    }
  } else {
    // Bot's turn
    makeBotMove();
    updateGameStatus();
    wifiManager->updateBoardState(currentFEN(), currentEvaluation);
  }

  boardDriver->updateSensorPrev();
}

String ChessBot::makeStockfishRequest(const String& fen) {
  WiFiSSLClient client;
  // Set insecure mode for SSL (or add proper certificate validation)
  client.setInsecure();
  String path = StockfishAPI::buildRequestURL(fen, botConfig.stockfishSettings.depth);
  webLog.println("Stockfish request: " STOCKFISH_API_URL + path);
  // Retry logic
  for (int attempt = 1; attempt <= botConfig.stockfishSettings.maxRetries; attempt++) {
    if (attempt > 1)
      webLog.println("Attempt: " + String(attempt) + "/" + String(botConfig.stockfishSettings.maxRetries));
    if (client.connect(STOCKFISH_API_URL, STOCKFISH_API_PORT)) {
      client.println("GET " + path + " HTTP/1.1");
      client.println("Host: " STOCKFISH_API_URL);
      client.println("Connection: close");
      client.println();
      // Wait for response
      unsigned long startTime = millis();
      String response = "";
      bool gotResponse = false;
      while (client.connected() && (millis() - startTime < botConfig.stockfishSettings.timeoutMs)) {
        if (client.available()) {
          response = client.readString();
          gotResponse = true;
          break;
        }
        delay(10);
      }
      client.stop();

      if (gotResponse && response.length() > 0)
        return response;
    }

    webLog.println("API request timeout or empty response");
    if (attempt < botConfig.stockfishSettings.maxRetries) {
      webLog.println("Retrying...");
      delay(500);
    }
  }

  webLog.println("All API request attempts failed");
  return "";
}

bool ChessBot::isStockfishReachable(unsigned long timeoutMs) {
  unsigned long start = millis();
  WiFiSSLClient client;
  client.setInsecure();
  if (!client.connect(STOCKFISH_API_URL, STOCKFISH_API_PORT, (int32_t)timeoutMs)) {
    webLog.println("Stockfish check: connection failed");
    return false;
  }
  String path = StockfishAPI::buildRequestURL("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5);
  client.println("GET " + path + " HTTP/1.1");
  client.println("Host: " STOCKFISH_API_URL);
  client.println("Connection: close");
  client.println();
  String response;
  while (client.connected() && millis() - start < timeoutMs) {
    if (client.available()) {
      response = client.readString();
      break;
    }
    delay(10);
  }
  client.stop();
  StockfishResponse parsed;
  bool ok = response.length() > 0 && StockfishAPI::parseResponse(response, parsed) && parsed.bestMove.length() >= 4;
  webLog.printf("Stockfish check: %s (%lu ms)\n", ok ? "available" : "no valid answer", millis() - start);
  return ok;
}

bool ChessBot::parseStockfishResponse(const String& response, String& bestMove, float& evaluation) {
  StockfishResponse stockfishResp;
  if (!StockfishAPI::parseResponse(response, stockfishResp)) {
    webLog.printf("Failed to parse Stockfish response: %s\n", stockfishResp.errorMessage.c_str());
    return false;
  }
  bestMove = stockfishResp.bestMove;
  if (stockfishResp.hasMate) {
    webLog.printf("Mate in %d moves\n", stockfishResp.mateInMoves);
    // Convert mate to a large evaluation (positive or negative based on direction)
    evaluation = stockfishResp.mateInMoves > 0 ? 100.0f : -100.0f;
  } else {
    // Regular evaluation (already in pawns from API)
    evaluation = stockfishResp.evaluation;
  }
  return true;
}

namespace {
struct LocalSearchJob {
  String fen;
  LocalEngine::LevelSettings settings;
  uint32_t seed;
  uint32_t ttEntries;
  LocalEngine::Result result;
  std::atomic<bool> done;
};

uint32_t engineMillis() { return millis(); }
// Called every few thousand nodes: give other tasks on this core (web server, animations) a chance to run
void engineYield() { vTaskDelay(1); }

void localSearchTask(void* arg) {
  LocalSearchJob* job = static_cast<LocalSearchJob*>(arg);
  job->result = LocalEngine::findBestMove(job->fen.c_str(), job->settings, job->seed, engineMillis, engineYield, job->ttEntries);
  job->done.store(true);
  vTaskDelete(NULL);
}

constexpr uint32_t LOCAL_ENGINE_STACK = 24576;    // the search is recursive, give it plenty of stack
constexpr unsigned long LOCAL_MIN_THINK_MS = 1200; // weak levels answer instantly, which feels odd on a physical board
} // namespace

bool ChessBot::computeLocalMove(int level, String& bestMove, float& evaluation) {
  LocalSearchJob* job = new (std::nothrow) LocalSearchJob();
  if (!job) {
    webLog.println("Offline engine: out of memory");
    return false;
  }
  job->fen = currentFEN();
  job->settings = LocalEngine::levelSettings(level);
  job->seed = esp_random();
  job->done.store(false);
  // Transposition table size depends on the free heap (the search itself needs ~41 KB, each entry 12 bytes)
  size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  job->ttEntries = largestBlock > 120000 ? 4096 : (largestBlock > 80000 ? 1024 : 0);
  webLog.printf("Offline engine: %s, FEN %s (free block %u, TT %u)\n", LocalEngine::levelName(level), job->fen.c_str(), (unsigned)largestBlock, (unsigned)job->ttEntries);

  unsigned long start = millis();
  if (xTaskCreatePinnedToCore(localSearchTask, "localEngine", LOCAL_ENGINE_STACK, job, 1, NULL, 1) != pdPASS) {
    webLog.println("Offline engine: failed to start search task");
    delete job;
    return false;
  }
  while (!job->done.load())
    delay(10);
  while (millis() - start < LOCAL_MIN_THINK_MS)
    delay(10);

  LocalEngine::Result res = job->result;
  delete job;
  if (!res.ok) {
    webLog.println("Offline engine: no move found (out of memory or no legal move)");
    return false;
  }
  bestMove = String(res.uci);
  int cp = res.scoreCp;
  evaluation = cp > 29000 ? 100.0f : (cp < -29000 ? -100.0f : cp / 100.0f);
  webLog.printf("Offline engine: %s (depth %d, %u nodes, %u ms, eval %.2f)\n", res.uci, res.depth, (unsigned)res.nodes, (unsigned)res.timeMs, evaluation);
  return true;
}

void ChessBot::makeBotMove() {
  webLog.println("=== BOT MOVE CALCULATION ===");
  std::atomic<bool>* stopAnimation = boardDriver->startThinkingAnimation();
  String bestMove;
  bool haveMove = false;
  if (botConfig.localLevel) {
    haveMove = computeLocalMove(botConfig.localLevel, bestMove, currentEvaluation);
  } else {
    String response = makeStockfishRequest(currentFEN());
    haveMove = parseStockfishResponse(response, bestMove, currentEvaluation);
    if (!haveMove) {
      int fallbackLevel = offlineLevelForStockfishDepth(botConfig.stockfishSettings.depth);
      webLog.printf("Stockfish unavailable, the offline engine (%s) plays this move\n", LocalEngine::levelName(fallbackLevel));
      haveMove = computeLocalMove(fallbackLevel, bestMove, currentEvaluation);
    }
  }
  if (stopAnimation) stopAnimation->store(true);
  if (haveMove) {
    webLog.println("=== BOT EVALUATION ===");
    webLog.printf("%s advantage: %.2f pawns\n", currentEvaluation > 0 ? "White" : "Black", currentEvaluation);

    int fromRow, fromCol, toRow, toCol;
    char promotion;
    if (ChessUtils::parseUCIMove(bestMove, fromRow, fromCol, toRow, toCol, promotion)) {
      webLog.printf("Bot UCI move: %s = (%d,%d) -> (%d,%d)%s%c\n", bestMove.c_str(), fromRow, fromCol, toRow, toCol, promotion == ' ' ? "" : " Promotion to: ", promotion);
      webLog.println("============================");
      // Verify the move is from the correct color piece
      char piece = board[fromRow][fromCol];
      bool botPlaysWhite = !botConfig.playerIsWhite;
      bool isBotPiece = (botPlaysWhite && piece >= 'A' && piece <= 'Z') || (!botPlaysWhite && piece >= 'a' && piece <= 'z');
      if (!isBotPiece) {
        webLog.printf("ERROR: Bot tried to move a %s piece, but bot plays %s. Piece at source: %c\n", (piece >= 'A' && piece <= 'Z') ? "WHITE" : "BLACK", botPlaysWhite ? "WHITE" : "BLACK", piece);
        return;
      }
      if (piece == ' ') {
        webLog.println("ERROR: Bot tried to move from an empty square!");
        return;
      }
      applyMove(fromRow, fromCol, toRow, toCol, (bestMove.length() >= 5) ? bestMove[4] : ' ', true);
    } else {
      webLog.println("Failed to parse bot UCI move: " + bestMove);
    }
  }
}

void ChessBot::waitForRemoteMoveCompletion(int fromRow, int fromCol, int toRow, int toCol, bool isCapture, bool isEnPassant, int enPassantCapturedPawnRow) {
  boardDriver->acquireLEDs();
  boardDriver->clearAllLEDs(false);
  // Show source square (where to pick up from)
  boardDriver->setSquareLED(fromRow, fromCol, LedColors::Cyan);
  // Show destination square (where to place)
  if (isCapture)
    boardDriver->setSquareLED(toRow, toCol, LedColors::Red);
  else
    boardDriver->setSquareLED(toRow, toCol, LedColors::White);
  if (isEnPassant)
    boardDriver->setSquareLED(enPassantCapturedPawnRow, toCol, LedColors::Purple);
  boardDriver->showLEDs();

  bool piecePickedUp = false;
  bool capturedPieceRemoved = false;
  bool moveCompleted = false;

  webLog.println("Waiting for you to complete the remote move...");

  while (!moveCompleted) {
    boardDriver->readSensors();

    // For capture moves, ensure captured piece is removed first
    // For en passant, check the actual captured pawn square (not the destination)
    if (isCapture && !capturedPieceRemoved) {
      int captureCheckRow = isEnPassant ? enPassantCapturedPawnRow : toRow;
      if (!boardDriver->getSensorState(captureCheckRow, toCol)) {
        capturedPieceRemoved = true;
        if (isEnPassant)
          webLog.println("En passant captured pawn removed, now complete the move...");
        else
          webLog.println("Captured piece removed, now complete the move...");
      }
    }

    // Check if piece was picked up from source
    if (!piecePickedUp && !boardDriver->getSensorState(fromRow, fromCol)) {
      piecePickedUp = true;
      webLog.println("Piece picked up, now place it on the destination...");
    }

    // Check if piece was placed on destination
    // For captures: wait until captured piece is removed AND piece is placed
    // For normal moves: just wait for piece to be placed
    if (piecePickedUp && boardDriver->getSensorState(toRow, toCol))
      if (!isCapture || (isCapture && capturedPieceRemoved)) {
        moveCompleted = true;
        webLog.println("Move completed on physical board!");
      }

    delay(SENSOR_READ_DELAY_MS);
    boardDriver->updateSensorPrev();
  }

  boardDriver->clearAllLEDs();
  boardDriver->releaseLEDs();
}
