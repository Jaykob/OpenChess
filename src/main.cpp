#include "board_driver.h"
#include "chess_bot.h"
#include "chess_engine.h"
#include "chess_lichess.h"
#include "chess_moves.h"
#include "chess_utils.h"
#include "web_logger.h"
#ifdef CHESSCONNECT_ENABLED
#include "chessconnect/chess_connect.h"
#include "chessconnect/chessconnect_service.h"
#endif
#include "led_colors.h"
#include "local_engine.h"
#include "move_history.h"
#include "ota_updater.h"
#include "sensor_test.h"
#include "version.h"
#include "wifi_manager_esp32.h"
#include <LittleFS.h>
#include <time.h>

// ---------------------------
// Game State and Configuration
// ---------------------------

enum GameMode {
  MODE_SELECTION = 0,
  MODE_CHESS_MOVES = 1,
  MODE_BOT = 2,
  MODE_LICHESS = 3,
  MODE_SENSOR_TEST = 4,
  MODE_CHESS_CONNECT = 5
};

// Default: offline engine level 3 (no internet needed, beatable for beginners)
BotConfig botConfig = {StockfishSettings::medium(), true, 3};
LichessConfig lichessConfig = {""};

BoardDriver boardDriver;
ChessEngine chessEngine;
MoveHistory moveHistory;
WiFiManagerESP32 wifiManager(&boardDriver, &moveHistory);
ChessMoves* chessMoves = nullptr;
ChessBot* chessBot = nullptr;
ChessLichess* chessLichess = nullptr;
#ifdef CHESSCONNECT_ENABLED
ChessConnect* chessConnect = nullptr;
#endif
SensorTest* sensorTest = nullptr;

GameMode currentMode = MODE_SELECTION;
bool modeInitialized = false;
bool resumingGame = false;
bool resetGameSelection = true;

// Mode selection screen: square a4 cycles the move hint mode
constexpr int HINT_TOGGLE_ROW = 4;
constexpr int HINT_TOGGLE_COL = 0;
LedRGB hintModeColor(uint8_t mode) {
  if (mode == BoardDriver::HINTS_OFF) return LedColors::Red;
  if (mode == BoardDriver::HINTS_SOURCE) return LedColors::Cyan;
  return LedColors::White;
}

// Offline bot levels 1..8 on files a..h, from green (easy) to purple (strongest)
constexpr LedRGB LEVEL_COLORS[LocalEngine::NUM_LEVELS] = {
    {0, 255, 0}, {0, 255, 110}, {0, 190, 255}, {0, 60, 255}, {255, 200, 0}, {255, 100, 0}, {255, 0, 0}, {160, 0, 255}};

void showGameSelection();
void handleGameSelection();
void handleBotConfigSelection();
void initializeSelectedMode(GameMode mode);
bool resumeLiveGameFromFlash(bool requireBoardMatch);

void setup() {
  Serial.begin(115200);
  delay(3000);
  webLog.println();
  webLog.println("================================================");
  webLog.println("         OpenChess Starting Up");
  webLog.println("         Firmware version: " FIRMWARE_VERSION);
  webLog.println("================================================");
  if (!ChessUtils::ensureNvsInitialized())
    webLog.println("WARNING: NVS init failed (Preferences may not work)");
  if (!LittleFS.begin(true))
    webLog.println("ERROR: LittleFS mount failed!");
  else
    webLog.println("LittleFS mounted successfully");
  moveHistory.begin();
  boardDriver.beginHardware();
#ifdef CHESSCONNECT_ENABLED
  chessConnectInit(wifiManager.getServer());
#endif
  wifiManager.begin();
  boardDriver.checkCalibration();
  configTime(0, 0, "pool.ntp.org", "time.nist.gov"); // NTP time sync (non-blocking)
  if (!resumeLiveGameFromFlash(true))
    showGameSelection();
}

bool resumeLiveGameFromFlash(bool requireBoardMatch) {
  uint8_t resumeMode = 0, resumePlayerColor = 0, resumeBotDepth = 0;
  if (moveHistory.hasLiveGame() && moveHistory.getLiveGameInfo(resumeMode, resumePlayerColor, resumeBotDepth)) {
    webLog.println("========== Live game found on flash ==========");
    GameMode nextMode = MODE_SELECTION;
    switch (resumeMode) {
      case GAME_MODE_CHESS_MOVES:
        webLog.println("Checking Chess Moves game for possible resume...");
        nextMode = MODE_CHESS_MOVES;
        break;
      case GAME_MODE_BOT:
        webLog.printf("Checking Bot game for possible resume (player=%c, depth=%d)...\n", (char)resumePlayerColor, resumeBotDepth);
        nextMode = MODE_BOT;
        botConfig.playerIsWhite = (resumePlayerColor == 'w');
        applyBotHistoryCode(botConfig, resumeBotDepth);
        break;
      default:
        webLog.println("Unknown live game mode, discarding");
        moveHistory.discardLiveGame();
        break;
    }
    webLog.println("================================================");
    if (nextMode != MODE_SELECTION) {
      currentMode = nextMode;
      modeInitialized = false;
      resumingGame = true;
      moveHistory.setRequireBoardMatchOnResume(requireBoardMatch);
      return true;
    }
  }

  return false;
}

void loop() {
  if (wifiManager.getPendingGameResume()) {
    wifiManager.clearPendingGameResume();
    webLog.println("Resume requested from WebUI GameHistory");
    if (!resumeLiveGameFromFlash(false))
      showGameSelection();
  }

  // Check for pending board edits from WiFi (FEN-based)
  String editFen;
  if (wifiManager.getPendingBoardEdit(editFen)) {
    webLog.println("Applying board edit from WiFi interface...");
    if (currentMode == MODE_CHESS_MOVES && modeInitialized && chessMoves != nullptr) {
      chessMoves->setBoardStateFromFEN(editFen);
      webLog.println("Board edit applied to Chess Moves mode");
    } else if (currentMode == MODE_BOT && modeInitialized && chessBot != nullptr) {
      chessBot->setBoardStateFromFEN(editFen);
      webLog.println("Board edit applied to Chess Bot mode");
    } else if (currentMode == MODE_LICHESS && modeInitialized && chessLichess != nullptr) {
      chessLichess->setBoardStateFromFEN(editFen);
      webLog.println("Board edit applied to Lichess mode");
#ifdef CHESSCONNECT_ENABLED
    } else if (currentMode == MODE_CHESS_CONNECT && modeInitialized && chessConnect != nullptr) {
      chessConnect->setBoardStateFromFEN(editFen);
      webLog.println("Board edit applied to ChessConnect mode");
#endif
    } else {
      webLog.println("Warning: Board edit received but no active game mode");
    }

    wifiManager.clearPendingEdit();
  }

  // Check for pending resign from WiFi
  char resignColor;
  if (wifiManager.getPendingResign(resignColor)) {
    webLog.printf("Processing resign from web UI: %c resigns\n", resignColor);
    if (currentMode == MODE_CHESS_MOVES && modeInitialized && chessMoves != nullptr) {
      chessMoves->resignGame(resignColor);
    } else if (currentMode == MODE_BOT && modeInitialized && chessBot != nullptr) {
      chessBot->resignGame(resignColor);
    } else if (currentMode == MODE_LICHESS && modeInitialized && chessLichess != nullptr) {
      chessLichess->resignGame(resignColor);
#ifdef CHESSCONNECT_ENABLED
    } else if (currentMode == MODE_CHESS_CONNECT && modeInitialized && chessConnect != nullptr) {
      chessConnect->resignGame(resignColor);
#endif
    } else {
      webLog.println("Warning: Resign received but no active game mode");
    }
    wifiManager.clearPendingResign();
  }

  // Check for pending draw from WiFi
  if (wifiManager.getPendingDraw()) {
    webLog.println("Processing draw from web UI");
    if (currentMode == MODE_CHESS_MOVES && modeInitialized && chessMoves != nullptr) {
      chessMoves->drawGame();
    } else if (currentMode == MODE_BOT && modeInitialized && chessBot != nullptr) {
      chessBot->drawGame();
    } else if (currentMode == MODE_LICHESS && modeInitialized && chessLichess != nullptr) {
      chessLichess->drawGame();
#ifdef CHESSCONNECT_ENABLED
    } else if (currentMode == MODE_CHESS_CONNECT && modeInitialized && chessConnect != nullptr) {
      chessConnect->drawGame();
#endif
    } else {
      webLog.println("Warning: Draw received but no active game mode");
    }
    wifiManager.clearPendingDraw();
  }

  // Check for WiFi game selection
  int selectedMode = wifiManager.getSelectedGameMode();
  if (selectedMode > 0) {
    webLog.printf("WiFi game selection detected: %d\n", selectedMode);
    switch (selectedMode) {
      case 1:
        currentMode = MODE_CHESS_MOVES;
        break;
      case 2:
        currentMode = MODE_BOT;
        botConfig = wifiManager.getBotConfig();
        break;
      case 3:
        currentMode = MODE_LICHESS;
        lichessConfig = wifiManager.getLichessConfig();
        break;
      case 4:
        currentMode = MODE_SENSOR_TEST;
        break;
      default:
        webLog.println("Invalid game mode selected via WiFi");
        selectedMode = 0;
        break;
    }
    if (selectedMode > 0) {
      modeInitialized = false;
      wifiManager.resetGameSelection();
      boardDriver.clearAllLEDs();
    }
  }

#ifdef CHESSCONNECT_ENABLED
  if (chessConnectHasNewGame()) {
    if (currentMode == MODE_SELECTION || currentMode == MODE_CHESS_CONNECT) {
      webLog.println("[BLE] New game from ChessConnect");
      currentMode = MODE_CHESS_CONNECT;
      modeInitialized = false;
      boardDriver.clearAllLEDs();
    } else {
      webLog.println("[BLE] New game from ChessConnect - waiting for current game to end");
    }
  }
#endif

  if (currentMode == MODE_SELECTION) {
    handleGameSelection();
    return;
  }
  // Game mode selected
  if (!modeInitialized) {
    initializeSelectedMode(currentMode);
    modeInitialized = true;
    delay(1); // HACK: Ensure any starting animations acquire the LED mutex before proceeding
  }

  switch (currentMode) {
    case MODE_CHESS_MOVES:
      if (chessMoves != nullptr) {
        if (chessMoves->isGameOver())
          showGameSelection();
        else
          chessMoves->update();
      }
      break;
    case MODE_BOT:
      if (chessBot != nullptr) {
        if (chessBot->isGameOver())
          showGameSelection();
        else
          chessBot->update();
      }
      break;
    case MODE_LICHESS:
      if (chessLichess != nullptr) {
        if (chessLichess->isGameOver())
          showGameSelection();
        else
          chessLichess->update();
      }
      break;
    case MODE_SENSOR_TEST:
      if (sensorTest != nullptr) {
        if (sensorTest->isComplete())
          showGameSelection();
        else
          sensorTest->update();
      }
      break;
#ifdef CHESSCONNECT_ENABLED
    case MODE_CHESS_CONNECT:
      if (chessConnect != nullptr) {
        if (chessConnect->isGameOver())
          showGameSelection();
        else
          chessConnect->update();
      }
      break;
#endif
    default:
      showGameSelection();
      break;
  }

  delay(SENSOR_READ_DELAY_MS);
}

void showGameSelection() {
  currentMode = MODE_SELECTION;
  modeInitialized = false;
  resetGameSelection = true;
  boardDriver.acquireLEDs();
  boardDriver.clearAllLEDs(false);
  // Light up the 4 selector positions in the middle of the board
  // Position 1: Chess Moves (row 3, col 3) - Blue
  boardDriver.setSquareLED(3, 3, LedColors::Blue);
  // Position 2: Chess Bot (row 3, col 4) - Green
  boardDriver.setSquareLED(3, 4, LedColors::Green);
  // Position 3: Lichess (row 4, col 3) - Yellow
  boardDriver.setSquareLED(4, 3, LedColors::Yellow);
  // Position 4: Sensor Test (row 4, col 4) - Red
  boardDriver.setSquareLED(4, 4, LedColors::Red);
  // Move hint toggle (a4): color shows the current hint mode
  boardDriver.setSquareLED(HINT_TOGGLE_ROW, HINT_TOGGLE_COL, hintModeColor(boardDriver.getHintMode()));
  boardDriver.showLEDs();
  boardDriver.releaseLEDs();
  webLog.println("=============== Game Selection Mode ===============");
  webLog.println("Four LEDs are lit in the center of the board:");
  webLog.println("  Blue:   Chess Moves (Human vs Human)");
  webLog.println("  Green:  Chess Bot (Human vs AI)");
  webLog.println("  Yellow: Lichess (Play online games)");
  webLog.println("  Red:    Sensor Test");
  webLog.println("Place any chess piece on a LED to select that mode");
  webLog.printf("Square a4 toggles move hints (red = off, cyan = lifted piece only, white = all legal moves), now: %d\n", boardDriver.getHintMode());
  webLog.println("===================================================");
}

void handleGameSelection() {
  boardDriver.readSensors();
  constexpr int NUM_SELECTORS = 5; // 4 game modes + hint toggle
  bool currState[NUM_SELECTORS] = {boardDriver.getSensorState(3, 3), boardDriver.getSensorState(3, 4), boardDriver.getSensorState(4, 3), boardDriver.getSensorState(4, 4), boardDriver.getSensorState(HINT_TOGGLE_ROW, HINT_TOGGLE_COL)};

  struct SelectorState {
    int emptyCount;
    int occupiedCount;
    bool readyForSelection;
  };
  const int DEBOUNCE_CYCLES = (DEBOUNCE_MS / SENSOR_READ_DELAY_MS) + 2;
  static SelectorState selectorStates[NUM_SELECTORS] = {};

  if (resetGameSelection) {
    for (int i = 0; i < NUM_SELECTORS; ++i) {
      selectorStates[i].emptyCount = 0;
      selectorStates[i].occupiedCount = 0;
      selectorStates[i].readyForSelection = false;
    }
    resetGameSelection = false;
  }
  for (int i = 0; i < NUM_SELECTORS; ++i) {
    if (!currState[i]) {
      if (selectorStates[i].emptyCount < DEBOUNCE_CYCLES)
        selectorStates[i].emptyCount++;
      selectorStates[i].occupiedCount = 0;
      if (selectorStates[i].emptyCount >= DEBOUNCE_CYCLES)
        selectorStates[i].readyForSelection = true;
    } else {
      selectorStates[i].emptyCount = 0;
      if (selectorStates[i].readyForSelection) {
        if (selectorStates[i].occupiedCount < DEBOUNCE_CYCLES)
          selectorStates[i].occupiedCount++;
      } else {
        selectorStates[i].occupiedCount = 0;
      }
    }
  }

  // Check for valid rising edge (empty for DEBOUNCE_CYCLES, then occupied for DEBOUNCE_CYCLES)
  for (int i = 0; i < NUM_SELECTORS; ++i) {
    if (selectorStates[i].readyForSelection && selectorStates[i].occupiedCount >= DEBOUNCE_CYCLES) {
      switch (i) {
        case 0:
          webLog.println("Mode: 'Chess Moves' selected!");
          currentMode = MODE_CHESS_MOVES;
          modeInitialized = false;
          boardDriver.clearAllLEDs();
          break;
        case 1:
          webLog.println("Mode: 'Chess Bot' Selected! Showing bot configuration...");
          currentMode = MODE_BOT;
          modeInitialized = false;
          boardDriver.clearAllLEDs();
          handleBotConfigSelection();
          break;
        case 2:
          webLog.println("Mode: 'Lichess' Selected!");
          currentMode = MODE_LICHESS;
          modeInitialized = false;
          boardDriver.clearAllLEDs();
          lichessConfig = wifiManager.getLichessConfig();
          break;
        case 3:
          webLog.println("Mode: 'Sensor Test' Selected!");
          currentMode = MODE_SENSOR_TEST;
          modeInitialized = false;
          boardDriver.clearAllLEDs();
          break;
        case 4: {
          // Cycle move hints: full -> lifted piece only -> off -> full
          uint8_t mode = boardDriver.getHintMode();
          mode = (mode == BoardDriver::HINTS_FULL) ? BoardDriver::HINTS_SOURCE : (mode == BoardDriver::HINTS_SOURCE ? BoardDriver::HINTS_OFF : BoardDriver::HINTS_FULL);
          boardDriver.setHintMode(mode);
          boardDriver.saveLedSettings();
          webLog.printf("Move hints set to %d (0 = off, 1 = lifted piece only, 2 = all legal moves)\n", mode);
          boardDriver.acquireLEDs();
          boardDriver.setSquareLED(HINT_TOGGLE_ROW, HINT_TOGGLE_COL, hintModeColor(mode));
          boardDriver.showLEDs();
          boardDriver.releaseLEDs();
          // Require lifting and placing the piece again for the next toggle
          selectorStates[i].emptyCount = 0;
          selectorStates[i].occupiedCount = 0;
          selectorStates[i].readyForSelection = false;
          continue; // stay in the selection screen
        }
      }
      break;
    }
  }

  delay(SENSOR_READ_DELAY_MS);
}

void initializeSelectedMode(GameMode mode) {
  if (resumingGame)
    resumingGame = false;
  else if (moveHistory.hasLiveGame())
    moveHistory.finishGame(RESULT_IN_PROGRESS, '?');

  switch (mode) {
    case MODE_CHESS_MOVES:
      webLog.println("Starting 'Chess Moves'...");
      if (chessMoves != nullptr)
        delete chessMoves;
      chessMoves = new ChessMoves(&boardDriver, &chessEngine, &wifiManager, &moveHistory);
      chessMoves->begin();
      break;
    case MODE_BOT:
      if (botConfig.localLevel)
        webLog.printf("Starting 'Chess Bot' (offline %s, Player is %s)...\n", LocalEngine::levelName(botConfig.localLevel), botConfig.playerIsWhite ? "White" : "Black");
      else
        webLog.printf("Starting 'Chess Bot' (Stockfish depth: %d, Player is %s)...\n", botConfig.stockfishSettings.depth, botConfig.playerIsWhite ? "White" : "Black");
      if (chessBot != nullptr)
        delete chessBot;
      chessBot = new ChessBot(&boardDriver, &chessEngine, &wifiManager, &moveHistory, botConfig);
      chessBot->begin();
      break;
    case MODE_LICHESS:
      webLog.println("Starting 'Lichess Mode'...");
      if (chessLichess != nullptr)
        delete chessLichess;
      chessLichess = new ChessLichess(&boardDriver, &chessEngine, &wifiManager, lichessConfig);
      chessLichess->begin();
      break;
    case MODE_SENSOR_TEST:
      webLog.println("Starting 'Sensor Test'...");
      if (sensorTest != nullptr)
        delete sensorTest;
      sensorTest = new SensorTest(&boardDriver);
      sensorTest->begin();
      break;
#ifdef CHESSCONNECT_ENABLED
    case MODE_CHESS_CONNECT:
      webLog.println("Starting 'ChessConnect Mode'...");
      if (chessConnect != nullptr)
        delete chessConnect;
      chessConnect = new ChessConnect(&boardDriver, &chessEngine, &wifiManager);
      chessConnect->begin();
      break;
#endif
    default:
      showGameSelection();
      break;
  }
}

// Waits until a piece is placed on one of the given squares (empty -> occupied) and returns its index
static int waitForSquareSelection(const int squares[][2], int count) {
  bool prev[64] = {};
  boardDriver.readSensors();
  for (int i = 0; i < count; i++)
    prev[i] = boardDriver.getSensorState(squares[i][0], squares[i][1]);
  while (true) {
    delay(SENSOR_READ_DELAY_MS);
    boardDriver.readSensors();
    for (int i = 0; i < count; i++) {
      bool curr = boardDriver.getSensorState(squares[i][0], squares[i][1]);
      if (!prev[i] && curr) return i;
      prev[i] = curr;
    }
  }
}

// Offline bot: ranks 6 and 3, files a..h = level 1..8
static void selectOfflineLevel() {
  webLog.println("Offline bot, choose color and level with one piece:");
  webLog.println("- Rank 6: you play White (bot is Black)");
  webLog.println("- Rank 3: you play Black (bot is White)");
  webLog.println("- Files a..h: level 1 (easiest, green) .. level 8 (strongest, purple)");
  webLog.println("Example: piece on c6 = you play White against level 3");

  int squares[2 * LocalEngine::NUM_LEVELS][2];
  boardDriver.acquireLEDs();
  boardDriver.clearAllLEDs(false);
  for (int col = 0; col < LocalEngine::NUM_LEVELS; col++) {
    squares[col][0] = 2;
    squares[col][1] = col;
    squares[LocalEngine::NUM_LEVELS + col][0] = 5;
    squares[LocalEngine::NUM_LEVELS + col][1] = col;
    boardDriver.setSquareLED(2, col, LEVEL_COLORS[col]);
    boardDriver.setSquareLED(5, col, LEVEL_COLORS[col]);
  }
  boardDriver.showLEDs();
  boardDriver.releaseLEDs();

  int sel = waitForSquareSelection(squares, 2 * LocalEngine::NUM_LEVELS);
  int row = squares[sel][0], col = squares[sel][1];
  botConfig.playerIsWhite = (row == 2);
  botConfig.localLevel = (uint8_t)(col + 1);
  webLog.printf("Configuration: Play as %s against the offline bot, %s\n", botConfig.playerIsWhite ? "White" : "Black", LocalEngine::levelName(botConfig.localLevel));
  boardDriver.clearAllLEDs();
  boardDriver.blinkSquare(row, col, LEVEL_COLORS[col], 2);
}

void handleBotConfigSelection() {
  webLog.println("====== Bot Configuration Selection ======");
  // Offer Stockfish only if a real test request succeeds (catches no WiFi, no internet and Stockfish being down)
  bool stockfishAvailable = false;
  if (wifiManager.isOnline()) {
    webLog.println("Checking Stockfish online...");
    std::atomic<bool>* stopAnimation = boardDriver.startThinkingAnimation();
    stockfishAvailable = ChessBot::isStockfishReachable();
    if (stopAnimation) stopAnimation->store(true);
  } else {
    webLog.println("No WiFi connection");
  }
  if (!stockfishAvailable) {
    webLog.println("Stockfish not available: only the offline bot is offered");
    selectOfflineLevel();
    return;
  }

  // Online: the original four Stockfish levels plus a separate square that leads to the offline bot
  webLog.println("Stockfish online, choose color and difficulty with one piece:");
  webLog.println("- Rank 6: you play White (bot is Black), Rank 3: you play Black (bot is White)");
  webLog.println("- File b: Easy (green), d: Medium (yellow), f: Hard (red), h: Expert (purple)");
  webLog.println("- White square d4: offline bot with 8 levels (for beginners)");

  static const int STOCKFISH_COLS[4] = {1, 3, 5, 7};
  static const LedRGB STOCKFISH_COLORS[4] = {LedColors::Green, LedColors::Yellow, LedColors::Red, LedColors::Purple};
  constexpr int OFFLINE_ROW = 4, OFFLINE_COL = 3; // d4
  int squares[9][2];
  boardDriver.acquireLEDs();
  boardDriver.clearAllLEDs(false);
  for (int i = 0; i < 4; i++) {
    squares[i][0] = 2;
    squares[i][1] = STOCKFISH_COLS[i];
    squares[4 + i][0] = 5;
    squares[4 + i][1] = STOCKFISH_COLS[i];
    boardDriver.setSquareLED(2, STOCKFISH_COLS[i], STOCKFISH_COLORS[i]);
    boardDriver.setSquareLED(5, STOCKFISH_COLS[i], STOCKFISH_COLORS[i]);
  }
  squares[8][0] = OFFLINE_ROW;
  squares[8][1] = OFFLINE_COL;
  boardDriver.setSquareLED(OFFLINE_ROW, OFFLINE_COL, LedColors::White);
  boardDriver.showLEDs();
  boardDriver.releaseLEDs();

  int sel = waitForSquareSelection(squares, 9);
  if (sel == 8) {
    webLog.println("Offline bot selected");
    boardDriver.clearAllLEDs();
    selectOfflineLevel();
    return;
  }
  int row = squares[sel][0], idx = sel % 4;
  botConfig.playerIsWhite = (row == 2);
  botConfig.localLevel = 0;
  static const char* NAMES[4] = {"Easy", "Medium", "Hard", "Expert"};
  switch (idx) {
    case 0: botConfig.stockfishSettings = StockfishSettings::easy(); break;
    case 1: botConfig.stockfishSettings = StockfishSettings::medium(); break;
    case 2: botConfig.stockfishSettings = StockfishSettings::hard(); break;
    default: botConfig.stockfishSettings = StockfishSettings::expert(); break;
  }
  webLog.printf("Configuration: Play as %s against Stockfish online, %s difficulty\n", botConfig.playerIsWhite ? "White" : "Black", NAMES[idx]);
  boardDriver.clearAllLEDs();
  boardDriver.blinkSquare(row, STOCKFISH_COLS[idx], STOCKFISH_COLORS[idx], 2);
}
