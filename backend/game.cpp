#include "game.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <limits>
#include <unordered_map>

namespace territory {
namespace {
struct Neighbors {
  std::array<int,4> cells{};
  int count=0;
  const int* begin() const {return cells.data();}
  const int* end() const {return cells.data()+count;}
};
Neighbors adjacent(int index,int size){
  Neighbors result;
  if(index-size>=0)result.cells[result.count++]=index-size;
  if(index+size<size*size)result.cells[result.count++]=index+size;
  if(index%size)result.cells[result.count++]=index-1;
  if(index%size<size-1)result.cells[result.count++]=index+1;
  return result;
}
bool isEdge(int cell,int size){
  return cell<size||cell>=size*(size-1)||cell%size==0||cell%size==size-1;
}
MoveResult playMove(const std::vector<int>& board,int player,int move,int size){
  MoveResult result{board,{}};
  result.board[move]=player;
  const auto& placed=result.board;
  std::vector<unsigned char> visited(board.size(),0);
  std::vector<std::pair<std::vector<int>,int>> regions;
  for(int start=0;start<(int)board.size();++start){
    if(placed[start]!=Empty||visited[start])continue;
    std::deque<int> queue{start};visited[start]=1;std::vector<int> cells;bool touchesEdge=false;bool blueBoundary=false,redBoundary=false;
    while(!queue.empty()){
      int cell=queue.front();queue.pop_front();cells.push_back(cell);
      if(isEdge(cell,size))touchesEdge=true;
      for(int next:adjacent(cell,size)){
        if(placed[next]==Empty&&!visited[next]){visited[next]=1;queue.push_back(next);}
        else if(placed[next]==Blue)blueBoundary=true;else if(placed[next]==Red)redBoundary=true;
      }
    }
    if(!touchesEdge&&blueBoundary!=redBoundary)regions.emplace_back(std::move(cells),blueBoundary?Blue:Red);
  }
  for(const auto& region:regions){
    int& bonus=region.second==Blue?result.blueCaptureBonus:result.redCaptureBonus;
    bonus+=static_cast<int>(region.first.size());
    for(int cell:region.first){
      result.board[cell]=region.second;
      result.captured.push_back(cell);
    }
  }
  return result;
}
int captureMargin(const MoveResult& result){
  return result.redCaptureBonus-result.blueCaptureBonus;
}
std::string stateKey(const std::vector<int>& board,int player,int bonus){
  std::string key;
  key.reserve((board.size()+3)/4+2);
  for(size_t i=0;i<board.size();i+=4){
    int packed=0;
    for(size_t j=0;j<4&&i+j<board.size();++j)packed|=board[i+j]<<(2*j);
    key.push_back(static_cast<char>(packed));
  }
  key.push_back(static_cast<char>(player));
  // Each cell can contribute one capture bonus, and boards have at most 100 cells.
  key.push_back(static_cast<char>(bonus+static_cast<int>(board.size())));
  return key;
}
using SearchClock=std::chrono::steady_clock;
struct TableEntry {
  double value=0;
  int depth=-1,move=-1;
  char bound='E';
};
struct SearchContext {
  int size,limit;
  bool gradedVoronoi;
  SearchClock::time_point deadline;
  int nodes=0,hits=0,misses=0,pruned=0;
  bool limitReached=false;
  bool partitioned=false;
  std::vector<int> captureCells;
  std::unordered_map<std::string,TableEntry> table;
};
constexpr double winValue=1000;
constexpr int hardNodeBudget=120000;
const auto hardTimeBudget=std::chrono::milliseconds(550);

double terminalValue(int margin){
  if(margin>0)return winValue+margin;
  if(margin<0)return -winValue+margin;
  return 0;
}

int scoreMargin(const std::vector<int>& board,int bonus){
  const auto score=calculateScore(board);
  return score.red-score.blue+bonus;
}

std::vector<int> expansionDistances(const std::vector<int>& board,int player,int size){
  const int unreachable=static_cast<int>(board.size())+1;
  std::vector<int> distance(board.size(),unreachable);
  std::vector<int> queue;
  queue.reserve(board.size());
  for(int cell=0;cell<(int)board.size();++cell){
    if(board[cell]!=player)continue;
    for(int next:adjacent(cell,size)){
      if(board[next]!=Empty||distance[next]!=unreachable)continue;
      distance[next]=1;
      queue.push_back(next);
    }
  }
  for(size_t i=0;i<queue.size();++i){
    const int cell=queue[i];
    for(int next:adjacent(cell,size)){
      if(board[next]!=Empty||distance[next]!=unreachable)continue;
      distance[next]=distance[cell]+1;
      queue.push_back(next);
    }
  }
  return distance;
}

double evaluate(const std::vector<int>& board,int size,int nextPlayer,int bonus,bool gradedVoronoi){
  const int margin=scoreMargin(board,bonus);
  const auto redDistance=expansionDistances(board,Red,size);
  const auto blueDistance=expansionDistances(board,Blue,size);
  const int unreachable=static_cast<int>(board.size())+1;
  const int redMoves=static_cast<int>(std::count(redDistance.begin(),redDistance.end(),1));
  const int blueMoves=static_cast<int>(std::count(blueDistance.begin(),blueDistance.end(),1));
  if(redMoves==0&&blueMoves==0)return terminalValue(margin);
  if(redMoves==0)nextPlayer=Blue;
  if(blueMoves==0)nextPlayer=Red;
  double potential=0;
  for(int cell=0;cell<(int)board.size();++cell){
    if(board[cell]!=Empty)continue;
    const int red=redDistance[cell],blue=blueDistance[cell];
    if(red==unreachable&&blue==unreachable)continue;
    const int redTime=2*red-(nextPlayer==Red);
    const int blueTime=2*blue-(nextPlayer==Blue);
    if(!gradedVoronoi){
      potential+=redTime<blueTime ? .85 : -.85;
    }else if(blue==unreachable){
      potential+=1.0;
    }else if(red==unreachable){
      potential-=1.0;
    }else{
      // A close race is worth less than a lasting lead or exclusive access.
      const double lead=(blueTime-redTime)*.23;
      potential+=std::max(-.9,std::min(.9,lead));
    }
  }
  return margin+potential+.15*(redMoves-blueMoves);
}

double projectedCaptureBonus(const std::vector<int>& board,const SearchContext& ctx){
  double potential=0;
  for(int cell:ctx.captureCells){
    if(board[cell]!=Empty)continue;
    int exits=0;
    for(int neighbor:adjacent(cell,ctx.size))if(board[neighbor]==Empty)++exits;
    // Keep promising interiors empty while claiming the cells around them.
    potential+=.75/(1+exits);
  }
  return potential;
}

double minimax(const std::vector<int>& board,int player,int depth,int bonus,double alpha,double beta,SearchContext& ctx){
  if(ctx.nodes>=ctx.limit||(ctx.nodes%128==0&&SearchClock::now()>=ctx.deadline)){
    ctx.limitReached=true;
    return 0;
  }
  ++ctx.nodes;
  const std::string key=stateKey(board,player,bonus);
  const double alphaStart=alpha,betaStart=beta;
  auto& cached=ctx.table[key];
  if(cached.depth>=depth){
    ++ctx.hits;
    if(cached.bound=='E'||(cached.bound=='L'&&cached.value>=beta)||
       (cached.bound=='U'&&cached.value<=alpha))return cached.value;
  }else{
    ++ctx.misses;
  }

  int bestMove=-1;
  double value;
  int bonusCeiling=0;
  if(ctx.partitioned){
    bonusCeiling=bonus+static_cast<int>(std::count_if(ctx.captureCells.begin(),ctx.captureCells.end(),
      [&board](int cell){return board[cell]==Empty;}));
    if(bonusCeiling<=alpha){
      ++ctx.pruned;
      return bonusCeiling;
    }
  }
  if(depth==0){
    value=ctx.partitioned?bonus+projectedCaptureBonus(board,ctx):evaluate(board,ctx.size,player,bonus,ctx.gradedVoronoi);
  }else{
    const int other=player==Red?Blue:Red;
    const auto moves=legalMoves(board,player,ctx.size);
    if(moves.empty()){
      if(ctx.partitioned)value=bonus;
      else if(legalMoves(board,other,ctx.size).empty())value=terminalValue(scoreMargin(board,bonus));
      else value=minimax(board,other,depth,bonus,alpha,beta,ctx);
    }else{
      struct Child {int move,priority;MoveResult position;};
      std::vector<Child> children;
      children.reserve(moves.size());
      for(int move:moves){
        auto position=playMove(board,player,move,ctx.size);
        const int gained=ctx.partitioned?position.redCaptureBonus:captureMargin(position);
        int priority=4*(player==Red?gained:-gained);
        for(int neighbor:adjacent(move,ctx.size)){
          if(board[neighbor]==other)priority+=2;
          if(board[neighbor]==Empty)++priority;
        }
        children.push_back({move,priority,std::move(position)});
      }
      const int preferred=cached.move;
      std::stable_sort(children.begin(),children.end(),[preferred](const Child& a,const Child& b){
        if(a.move==preferred||b.move==preferred)return a.move==preferred&&b.move!=preferred;
        return a.priority>b.priority;
      });
      value=player==Red?-std::numeric_limits<double>::infinity():std::numeric_limits<double>::infinity();
      for(size_t i=0;i<children.size();++i){
        const auto& child=children[i];
        const int nextPlayer=ctx.partitioned?Red:other;
        const int gained=ctx.partitioned?child.position.redCaptureBonus:captureMargin(child.position);
        const double childValue=minimax(child.position.board,nextPlayer,depth-1,bonus+gained,alpha,beta,ctx);
        if(ctx.limitReached)return 0;
        if(player==Red?childValue>value:childValue<value){
          value=childValue;
          bestMove=child.move;
        }
        if(player==Red)alpha=std::max(alpha,value);
        else beta=std::min(beta,value);
        if(beta<=alpha||(ctx.partitioned&&value>=bonusCeiling)){
          ctx.pruned+=(int)(children.size()-i-1);
          break;
        }
      }
    }
  }
  if(ctx.limitReached)return 0;
  const char bound=value<=alphaStart?'U':value>=betaStart?'L':'E';
  if(depth>cached.depth||(depth==cached.depth&&(bound=='E'||cached.bound!='E'))){
    cached={value,depth,bestMove,bound};
  }
  return value;
}
Json intArray(const std::vector<int>& values){Json::Array out;out.reserve(values.size());for(int value:values)out.emplace_back(value);return Json(std::move(out));}
}

std::vector<int> legalMoves(const std::vector<int>& board,int player,int size){
  std::vector<int> result;std::vector<unsigned char> included(board.size(),0);
  for(int index=0;index<(int)board.size();++index)if(board[index]==player)
    for(int next:adjacent(index,size))if(board[next]==Empty&&!included[next]){included[next]=1;result.push_back(next);}
  return result;
}

std::vector<int> connectedTerritoryDfs(const std::vector<int>& board,int player,int size){
  int first=-1;for(int i=0;i<(int)board.size();++i)if(board[i]==player){first=i;break;}if(first<0)return {};
  std::vector<unsigned char> seen(board.size(),0);std::vector<int> stack{first},result;seen[first]=1;
  while(!stack.empty()){int cell=stack.back();stack.pop_back();result.push_back(cell);for(int next:adjacent(cell,size))if(board[next]==player&&!seen[next]){seen[next]=1;stack.push_back(next);}}
  return result;
}

ScoreSummary calculateScore(const std::vector<int>& board,int blueCaptureBonus,int redCaptureBonus){
  ScoreSummary score{blueCaptureBonus,redCaptureBonus,0,0};
  for(int cell:board){
    if(cell==Blue)++score.blue;
    else if(cell==Red)++score.red;
    else if(cell==Obstacle)++score.obstacles;
    else ++score.neutral;
  }
  return score;
}

MoveResult applyMove(const std::vector<int>& board,int player,int move,int size){
  const auto moves=legalMoves(board,player,size);
  if(std::find(moves.begin(),moves.end(),move)==moves.end())throw ApiError(422,"That cell is not a legal move.");
  return playMove(board,player,move,size);
}

TurnResolution resolveTurn(const std::vector<int>& board,int size,int requestedTurn,int blueCaptureBonus,int redCaptureBonus){
  TurnResolution result;result.turn=requestedTurn;result.blueMoves=legalMoves(board,Blue,size);result.redMoves=legalMoves(board,Red,size);
  result.gameOver=result.blueMoves.empty()&&result.redMoves.empty();
  if(result.gameOver){const auto score=calculateScore(board,blueCaptureBonus,redCaptureBonus);result.winner=score.blue==score.red?0:score.blue>score.red?Blue:Red;return result;}
  const auto& current=requestedTurn==Blue?result.blueMoves:result.redMoves;const auto& other=requestedTurn==Blue?result.redMoves:result.blueMoves;
  if(current.empty()&&!other.empty()){
    result.turn=requestedTurn==Blue?Red:Blue;
    result.skipped=requestedTurn==Blue?"Blue has no valid moves — computer turn continues!":"Computer has no valid moves — your turn continues!";
  }
  return result;
}

Game::Game(){newGame(Json::object());}

void Game::verifyRevision(const Json& request) const{
  const Json& gameId=request.at("expectedGameId");if(!gameId.isNull()&&gameId.intValue(-1)!=state_.gameId)throw ApiError(409,"A different game has started. Refresh the board first.");
  const Json& rev=request.at("expectedRevision");if(!rev.isNull()&&rev.intValue(-1)!=state_.revision)throw ApiError(409,"Game state changed. Refresh the board before making another move.");
}

void Game::refresh(int requestedTurn,const std::string& passMessage){
  const TurnResolution resolved=resolveTurn(state_.board,state_.size,requestedTurn,state_.blueCaptureBonus,state_.redCaptureBonus);
  state_.blueMoves=resolved.blueMoves;state_.redMoves=resolved.redMoves;state_.turn=resolved.turn;state_.over=resolved.gameOver;state_.winner=resolved.winner;
  state_.skipped=passMessage.empty()?resolved.skipped:passMessage;
}

void Game::recordAndApply(int player,int move){
  const auto& candidates=player==Blue?state_.blueMoves:state_.redMoves;
  if(std::find(candidates.begin(),candidates.end(),move)==candidates.end())throw ApiError(422,"That cell is not a legal move.");
  history_.push_back({state_,player});
  MoveResult result=playMove(state_.board,player,move,state_.size);
  state_.blueCaptureBonus+=result.blueCaptureBonus;
  state_.redCaptureBonus+=result.redCaptureBonus;
  state_.board=std::move(result.board);state_.captured=std::move(result.captured);state_.lastMove=move;
  const int nextPlayer=player==Blue?Red:Blue;refresh(nextPlayer);++state_.revision;
}

Json Game::newGame(const Json& request){
  StateLock lock(mutex_);
  const int size=request.at("size").intValue(8);if(size!=6&&size!=8&&size!=10)throw ApiError(400,"Board size must be 6, 8, or 10.");
  const std::string mode=request.at("mode").stringValue("ai");if(mode!="ai"&&mode!="pvp")throw ApiError(400,"Mode must be ai or pvp.");
  const std::string difficulty=request.at("difficulty").stringValue("Medium");if(difficulty!="Easy"&&difficulty!="Medium"&&difficulty!="Hard")throw ApiError(400,"Difficulty must be Easy, Medium, or Hard.");
  const double density=request.at("obstacleDensity").numberValue(.15);if(density<0||density>.4)throw ApiError(400,"Obstacle density must be between 0 and 0.4.");
  state_=GameState{};state_.size=size;state_.mode=mode;state_.difficulty=difficulty;state_.obstacleDensity=density;state_.gameId=++nextGameId_;state_.revision=0;state_.lastMove=-1;
  std::mt19937 rng(request.at("seed").isNull()?std::random_device{}():static_cast<unsigned int>(request.at("seed").intValue()));
  std::uniform_real_distribution<double> chance(0.0,1.0);state_.board.assign(size*size,Empty);
  const int blue=size+size/2-1,red=size*(size-2)+size/2;state_.board[blue]=Blue;state_.board[red]=Red;
  for(int i=0;i<size*size;++i)if(state_.board[i]==Empty&&chance(rng)<density)state_.board[i]=Obstacle;
  for(int start:{blue,red}){bool opening=false;for(int next:adjacent(start,size))if(state_.board[next]==Empty){opening=true;break;}if(!opening){for(int next:adjacent(start,size))if(state_.board[next]==Obstacle){state_.board[next]=Empty;break;}}}
  history_.clear();refresh(Blue);return serializeState();
}

Json Game::makeMove(const Json& request){
  StateLock lock(mutex_);
  verifyRevision(request);if(state_.over)throw ApiError(409,"The game is over.");
  const int player=request.at("player").intValue(state_.turn);if(player!=state_.turn)throw ApiError(409,"It is not that player's turn.");
  if(state_.mode=="ai"&&player!=Blue)throw ApiError(403,"Red moves are made by the C++ AI endpoint.");
  recordAndApply(player,request.at("move").intValue(-1));return serializeState();
}

AiStats chooseAiMove(const GameState& state,int& move){
  const auto started=SearchClock::now();
  const auto candidates=legalMoves(state.board,Red,state.size);
  AiStats stats;stats.candidates=(int)candidates.size();move=-1;
  if(candidates.empty())return stats;

  const bool easy=state.difficulty=="Easy";
  const bool hard=state.difficulty=="Hard";
  const int nodeBudget=hard?hardNodeBudget:easy?8000:60000;
  const auto timeBudget=hard?hardTimeBudget:std::chrono::milliseconds(easy?90:300);
  SearchContext ctx{state.size,nodeBudget,hard,started+timeBudget};
  const auto redDistance=expansionDistances(state.board,Red,state.size);
  const auto blueDistance=expansionDistances(state.board,Blue,state.size);
  const int unreachable=static_cast<int>(state.board.size())+1;
  int reachableByRed=0;
  ctx.partitioned=true;
  for(int cell=0;cell<static_cast<int>(state.board.size());++cell){
    if(redDistance[cell]==unreachable)continue;
    if(blueDistance[cell]!=unreachable){
      ctx.partitioned=false;
      break;
    }
    ++reachableByRed;
    if(!isEdge(cell,state.size))ctx.captureCells.push_back(cell);
  }

  if(easy&&!ctx.partitioned){
    stats.strategy="Greedy";stats.depth=1;double best=-std::numeric_limits<double>::infinity();
    for(int candidate:candidates){
      const auto next=playMove(state.board,Red,candidate,state.size);
      const double value=captureMargin(next)*8.0+legalMoves(next.board,Red,state.size).size()*.6-legalMoves(next.board,Blue,state.size).size()*.3;
      ++stats.nodes;if(value>best){best=value;move=candidate;}}
    stats.uniqueStates=stats.nodes;
  }else{
    // In a partition, search Red's own moves. Else either player's move uses an empty cell.
    const int remainingMoves=ctx.partitioned?reachableByRed:
      static_cast<int>(std::count(state.board.begin(),state.board.end(),Empty));
    const int maxDepth=easy||hard?remainingMoves:std::min(6,remainingMoves);
    stats.strategy=easy?"Enclosure planning + DP":hard?
      "Iterative Minimax + DP + alpha-beta":"Minimax + DP + alpha-beta";
    std::vector<MoveResult> positions;
    positions.reserve(candidates.size());
    for(int candidate:candidates)positions.push_back(playMove(state.board,Red,candidate,state.size));
    const int bonus=ctx.partitioned?state.redCaptureBonus:state.redCaptureBonus-state.blueCaptureBonus;
    const int nextPlayer=ctx.partitioned?Red:Blue;
    const int maxCaptureBonus=bonus+static_cast<int>(ctx.captureCells.size());
    std::vector<size_t> order;
    for(size_t i=0;i<candidates.size();++i)order.push_back(i);
    move=candidates.front();
    for(int depth=1;depth<=maxDepth;++depth){
      double iterationBest=-std::numeric_limits<double>::infinity();
      auto best=order.begin();
      for(auto candidate=order.begin();candidate!=order.end();++candidate){
        const auto& next=positions[*candidate];
        const int gained=ctx.partitioned?next.redCaptureBonus:captureMargin(next);
        const double value=minimax(next.board,nextPlayer,depth-1,bonus+gained,iterationBest,std::numeric_limits<double>::infinity(),ctx);
        if(ctx.limitReached)break;
        if(value>iterationBest){iterationBest=value;best=candidate;}
      }
      if(ctx.limitReached)break;
      move=candidates[*best];
      stats.depth=depth;
      if(ctx.partitioned?iterationBest>=maxCaptureBonus:hard&&iterationBest>winValue)break;
      std::rotate(order.begin(),best,best+1);
    }
    stats.nodes=ctx.nodes;stats.uniqueStates=(int)ctx.table.size();stats.cacheHits=ctx.hits;stats.cacheMisses=ctx.misses;stats.pruned=ctx.pruned;
  }
  stats.elapsedMs=std::chrono::duration<double,std::milli>(SearchClock::now()-started).count();return stats;
}

Json Game::aiMove(const Json& request){
  StateLock lock(mutex_);
  verifyRevision(request);if(state_.over)throw ApiError(409,"The game is over.");if(state_.mode!="ai")throw ApiError(409,"AI moves are disabled in player versus player mode.");if(state_.turn!=Red)throw ApiError(409,"It is not the computer's turn.");
  int move=-1;AiStats selected=chooseAiMove(state_,move);
  if(move<0){refresh(Red);++state_.revision;return serializeState();}
  recordAndApply(Red,move);state_.stats=selected;state_.hasStats=true;return serializeState();
}

Json Game::undo(const Json& request){
  StateLock lock(mutex_);
  verifyRevision(request);if(history_.empty())throw ApiError(409,"There are no moves to undo.");
  HistoryEntry last=history_.back();history_.pop_back();GameState restored=std::move(last.state);
  if(state_.mode=="ai"&&last.player==Red&&!history_.empty()&&history_.back().player==Blue){restored=history_.back().state;history_.pop_back();}
  const int revision=state_.revision+1;state_=std::move(restored);state_.revision=revision;state_.captured.clear();return serializeState();
}

Json Game::statsJson() const{
  if(!state_.hasStats)return Json(nullptr);
  Json out=Json::object();out["strategy"]=state_.stats.strategy;out["depth"]=state_.stats.depth;out["candidates"]=state_.stats.candidates;
  out["nodes"]=state_.stats.nodes;out["unique"]=state_.stats.uniqueStates;out["hits"]=state_.stats.cacheHits;out["misses"]=state_.stats.cacheMisses;
  out["pruned"]=state_.stats.pruned;out["elapsed"]=state_.stats.elapsedMs;return out;
}

Json Game::serializeState() const{
  const auto s=calculateScore(state_.board,state_.blueCaptureBonus,state_.redCaptureBonus);Json out=Json::object();out["board"]=intArray(state_.board);out["size"]=state_.size;out["mode"]=state_.mode;
  out["difficulty"]=state_.difficulty;out["obstacleDensity"]=state_.obstacleDensity;out["turn"]=state_.turn;out["blueMoves"]=intArray(state_.blueMoves);out["redMoves"]=intArray(state_.redMoves);out["lastMove"]=state_.lastMove<0?Json(nullptr):Json(state_.lastMove);
  out["captured"]=intArray(state_.captured);out["gameOver"]=state_.over;out["winner"]=state_.over?Json(state_.winner):Json(nullptr);
  out["skipped"]=state_.skipped;out["revision"]=state_.revision;out["gameId"]=state_.gameId;out["canUndo"]=!history_.empty();
  Json scores=Json::object();scores["blue"]=s.blue;scores["red"]=s.red;scores["neutral"]=s.neutral;scores["obstacles"]=s.obstacles;
  scores["blueCaptureBonus"]=state_.blueCaptureBonus;scores["redCaptureBonus"]=state_.redCaptureBonus;
  out["scores"]=std::move(scores);out["algorithmStats"]=statsJson();return out;
}
Json Game::currentState() const{StateLock lock(mutex_);return serializeState();}
Json Game::algorithmStats() const{StateLock lock(mutex_);Json out=Json::object();out["algorithmStats"]=statsJson();out["gameId"]=state_.gameId;out["revision"]=state_.revision;return out;}

Json runBenchmark(const Json& request){
  const int size=request.at("size").intValue(8);if(size!=6&&size!=8&&size!=10)throw ApiError(400,"Board size must be 6, 8, or 10.");
  const double density=request.at("obstacleDensity").numberValue(.15);if(density<0||density>.4)throw ApiError(400,"Obstacle density must be between 0 and 0.4.");
  const int baseSeed=request.at("seed").intValue(7391);int blueMove=-1,selectedSeed=baseSeed;
  for(int attempt=0;attempt<200&&blueMove<0;++attempt){
    Json create=Json::object();create["size"]=size;create["mode"]="ai";create["difficulty"]="Easy";create["obstacleDensity"]=density;create["seed"]=baseSeed+attempt;
    Game probe;const Json initial=probe.newGame(create);const std::vector<int> board=[&](){std::vector<int> v;for(const Json& cell:initial.at("board").items())v.push_back(cell.intValue());return v;}();
    for(const Json& possible:initial.at("blueMoves").items()){
      const int candidate=possible.intValue();const MoveResult after=applyMove(board,Blue,candidate,size);
      if(!legalMoves(after.board,Red,size).empty()){blueMove=candidate;selectedSeed=baseSeed+attempt;break;}
    }
  }
  if(blueMove<0)throw ApiError(500,"Could not generate a benchmark position with an AI turn.");
  Json requestSet=Json::object();requestSet["size"]=size;requestSet["mode"]="ai";requestSet["obstacleDensity"]=density;requestSet["seed"]=selectedSeed;
  Json::Array results;
  for(const std::string difficulty:{"Easy","Medium","Hard"}){
    Game sample;Json create=requestSet;create["difficulty"]=difficulty;Json state=sample.newGame(create);
    Json human=Json::object();human["move"]=blueMove;human["player"]=Blue;human["expectedRevision"]=state.at("revision").intValue();human["expectedGameId"]=state.at("gameId").intValue();state=sample.makeMove(human);
    Json ai=Json::object();ai["expectedRevision"]=state.at("revision").intValue();ai["expectedGameId"]=state.at("gameId").intValue();state=sample.aiMove(ai);
    Json entry=state.at("algorithmStats");entry["difficulty"]=difficulty;results.push_back(std::move(entry));
  }
  Json response=Json::object();response["size"]=size;response["seed"]=selectedSeed;response["results"]=Json(std::move(results));return response;
}
}
