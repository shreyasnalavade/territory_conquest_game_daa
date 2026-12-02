#pragma once
#include "json.hpp"
#include <random>
#include <stdexcept>
#ifdef TERRITORY_HAS_THREADS
#include <mutex>
using StateMutex = std::mutex;
using StateLock = std::lock_guard<StateMutex>;
#else
struct StateMutex { void lock() {} void unlock() {} };
struct StateLock { explicit StateLock(StateMutex&) {} };
#endif
#include <string>
#include <vector>

namespace territory {
constexpr int Empty=0, Blue=1, Red=2, Obstacle=3;
struct ApiError : std::runtime_error { int status; ApiError(int code,const std::string& message):std::runtime_error(message),status(code){} };

struct AiStats {
  std::string strategy;
  int depth=0,candidates=0,nodes=0,uniqueStates=0,cacheHits=0,cacheMisses=0,pruned=0;
  double elapsedMs=0;
};

struct TurnResolution {
  std::vector<int> blueMoves,redMoves;
  int turn=Blue,winner=0;
  bool gameOver=false;
  std::string skipped;
};
struct MoveResult {
  std::vector<int> board,captured;
  int blueCaptureBonus=0,redCaptureBonus=0;
};
struct ScoreSummary {int blue=0,red=0,neutral=0,obstacles=0;};

struct GameState {
  std::vector<int> board;
  std::vector<int> blueMoves,redMoves,captured;
  int size=8,turn=Blue,winner=0,revision=0,gameId=0,lastMove=-1;
  int blueCaptureBonus=0,redCaptureBonus=0;
  double obstacleDensity=.15;
  std::string mode="ai",difficulty="Medium",skipped;
  bool over=false,hasStats=false;
  AiStats stats;
};

class Game {
public:
  Game();
  Json newGame(const Json& request);
  Json makeMove(const Json& request);
  Json aiMove(const Json& request);
  Json undo(const Json& request);
  Json currentState() const;
  Json algorithmStats() const;

private:
  struct HistoryEntry { GameState state; int player; };
  GameState state_;
  std::vector<HistoryEntry> history_;
  int nextGameId_=0;
  mutable StateMutex mutex_;
  void verifyRevision(const Json& request) const;
  void refresh(int requestedTurn, const std::string& passMessage = {});
  void recordAndApply(int player,int move);
  Json serializeState() const;
  Json statsJson() const;
};

Json runBenchmark(const Json& request);

AiStats chooseAiMove(const GameState& state,int& move);
std::vector<int> legalMoves(const std::vector<int>& board,int player,int size);
std::vector<int> connectedTerritoryDfs(const std::vector<int>& board,int player,int size);
TurnResolution resolveTurn(const std::vector<int>& board,int size,int requestedTurn,
                           int blueCaptureBonus=0,int redCaptureBonus=0);
MoveResult applyMove(const std::vector<int>& board,int player,int move,int size);
ScoreSummary calculateScore(const std::vector<int>& board,int blueCaptureBonus=0,int redCaptureBonus=0);
}
