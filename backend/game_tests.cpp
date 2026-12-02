#include "game.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace territory;
namespace {
int checks=0;
void expect(bool condition,const std::string& message){++checks;if(!condition)throw std::runtime_error("FAIL: "+message);}
std::vector<int> readInts(const Json& value){std::vector<int> values;for(const auto& item:value.items())values.push_back(item.intValue());return values;}
Json newGameRequest(int size,const std::string& mode="ai",const std::string& difficulty="Medium"){
  Json request=Json::object();request["size"]=size;request["mode"]=mode;request["difficulty"]=difficulty;request["obstacleDensity"]=0.08;request["seed"]=12345;return request;
}
Json moveRequest(const Json& state,int move,int player=Blue){Json request=Json::object();request["move"]=move;request["player"]=player;request["expectedRevision"]=state.at("revision").intValue();request["expectedGameId"]=state.at("gameId").intValue();return request;}
std::vector<int> boxed(int size,const std::vector<int>& emptyCells){std::vector<int> board(size*size,Obstacle);board[0]=Blue;board.back()=Red;for(int cell:emptyCells)board[cell]=Empty;return board;}

int exactOutcome(const std::vector<int>& board,int size,int player,int blueBonus,int redBonus){
  const auto turn=resolveTurn(board,size,player,blueBonus,redBonus);
  if(turn.gameOver)return turn.winner==Red?1:turn.winner==Blue?-1:0;
  const bool redTurn=turn.turn==Red;
  const auto& moves=redTurn?turn.redMoves:turn.blueMoves;
  int best=redTurn?-1:1;
  for(int move:moves){
    const auto child=applyMove(board,turn.turn,move,size);
    const int outcome=exactOutcome(child.board,size,redTurn?Blue:Red,
                                   blueBonus+child.blueCaptureBonus,redBonus+child.redCaptureBonus);
    best=redTurn?std::max(best,outcome):std::min(best,outcome);
  }
  return best;
}
}

int main(){
  try{
    for(int size:{6,8,10}){
      Game game;Json state=game.newGame(newGameRequest(size));
      expect(state.at("size").intValue()==size,"selected dimension appears in state");
      const auto board=readInts(state.at("board"));
      expect(board.size()==(size_t)(size*size),"board storage matches selected size");
      const int blueStart=size+size/2-1;
      expect(board[blueStart]==Blue&&board[size*size-1-blueStart]==Red,"starting cells mirror each other across the board");
      expect(!readInts(state.at("blueMoves")).empty(),"Blue starts with a legal move");
      expect(!readInts(state.at("redMoves")).empty(),"Red starts with a legal move");
      expect(state.at("scores").at("obstacles").intValue()>0,"obstacles are counted");
      expect(!state.at("canUndo").boolValue(),"newly-created game has no undo history");
    }

    auto blueStuck=resolveTurn(boxed(3,{1}),3,Red);
    expect(!blueStuck.gameOver&&blueStuck.turn==Blue&&!blueStuck.skipped.empty(),"immobile Red passes and Blue continues");
    auto redStuck=resolveTurn(boxed(3,{7}),3,Blue);
    expect(!redStuck.gameOver&&redStuck.turn==Red&&!redStuck.skipped.empty(),"immobile Blue passes and Red continues");
    auto bothStuck=resolveTurn(boxed(3,{}),3,Blue);
    expect(bothStuck.gameOver&&bothStuck.winner==0,"game ends in a draw only when both sides are stuck");
    auto redWins=boxed(3,{});redWins[6]=Red;redWins[7]=Red;
    expect(resolveTurn(redWins,3,Blue).winner==Red,"winner follows final territory score");
    expect(resolveTurn(boxed(3,{}),3,Blue,0,1).winner==Red,
           "capture bonus breaks a final territory tie");

    std::vector<int> enclosure(25,Empty);for(int cell:{6,7,8,11,13,16,17})enclosure[cell]=Blue;enclosure[0]=Red;
    const MoveResult captured=applyMove(enclosure,Blue,18,5);
    expect(captured.board[12]==Blue,"BFS awards an enclosed single-owner region");
    expect(std::find(captured.captured.begin(),captured.captured.end(),12)!=captured.captured.end(),"capture list reports claimed neutral cells");
    const auto territory=connectedTerritoryDfs(captured.board,Blue,5);
    expect(std::find(territory.begin(),territory.end(),12)!=territory.end(),"DFS reaches captured connected territory");
    expect(captured.blueCaptureBonus==1&&captured.redCaptureBonus==0,"only the enclosing player earns the capture bonus");
    expect(calculateScore(captured.board,captured.blueCaptureBonus).blue==10,"a captured cell is worth two points");

    {
      Game game;
      Json request=newGameRequest(6,"pvp");
      request["obstacleDensity"]=0;
      Json state=game.newGame(request);
      const std::vector<int> blueMoves{7,13,19,9,15};
      const std::vector<int> redMoves{33,34,35,29,28};
      for(size_t i=0;i<blueMoves.size();++i){
        state=game.makeMove(moveRequest(state,blueMoves[i],Blue));
        state=game.makeMove(moveRequest(state,redMoves[i],Red));
      }
      expect(state.at("scores").at("blueCaptureBonus").intValue()==0,"open loop earns no bonus");
      state=game.makeMove(moveRequest(state,20,Blue));
      const Json& scores=state.at("scores");
      expect(scores.at("blue").intValue()==9&&scores.at("blueCaptureBonus").intValue()==1,
             "closing a loop adds both territory and bonus points");
      state=game.undo(Json::object());
      expect(state.at("scores").at("blue").intValue()==6&&state.at("scores").at("blueCaptureBonus").intValue()==0,
             "undo removes the capture and its bonus");
    }

    for(const std::string difficulty:{"Easy","Medium","Hard"}){
      Game game;Json state=game.newGame(newGameRequest(6,"ai",difficulty));
      const auto blueMoves=readInts(state.at("blueMoves"));state=game.makeMove(moveRequest(state,blueMoves.front()));
      if(state.at("turn").intValue()==Red){Json aiRequest=Json::object();aiRequest["expectedRevision"]=state.at("revision").intValue();aiRequest["expectedGameId"]=state.at("gameId").intValue();state=game.aiMove(aiRequest);
        const Json stats=state.at("algorithmStats");expect(!stats.isNull(),"C++ AI returns actual metrics");expect(stats.at("nodes").intValue()>0,"AI evaluated search nodes");
        expect(stats.at("strategy").stringValue()==(difficulty=="Easy"?"Greedy":difficulty=="Medium"?"Minimax + DP + alpha-beta":"Iterative Minimax + DP + alpha-beta"),"difficulty selects the corresponding C++ algorithm");
        if(difficulty=="Medium"){
          expect(stats.at("depth").intValue()==6,"Medium completes six plies on the opening fixture");
          expect(stats.at("hits").intValue()>0,"Medium reuses memoized positions");
        }
        if(difficulty=="Hard")expect(stats.at("depth").intValue()>=2&&stats.at("nodes").intValue()<=120000,
                                     "Hard completes multiple search depths within its node budget");
      }else expect(state.at("skipped").isString(),"computer turn safely passes when it has no legal move");
    }

    {
      GameState endgame;
      endgame.size=6;
      endgame.turn=Red;
      endgame.difficulty="Hard";
      endgame.board={
        1,1,3,1,0,0,
        1,1,1,1,1,1,
        0,1,1,1,1,0,
        2,2,2,2,2,3,
        0,0,2,2,2,0,
        3,2,2,2,2,0
      };
      std::vector<int> winningMoves;
      for(int move:legalMoves(endgame.board,Red,endgame.size)){
        const auto child=applyMove(endgame.board,Red,move,endgame.size);
        if(exactOutcome(child.board,endgame.size,Blue,child.blueCaptureBonus,child.redCaptureBonus)==1){
          winningMoves.push_back(move);
        }
      }
      expect(winningMoves==std::vector<int>{12},"exhaustive search confirms the endgame has one winning move");
      int chosen=-1;
      chooseAiMove(endgame,chosen);
      expect(chosen==winningMoves.front(),"Hard finds the endgame's only proven win");
    }

    for(const std::string difficulty:{"Easy","Medium","Hard"}){
      GameState partition;
      partition.size=6;
      partition.turn=Red;
      partition.difficulty=difficulty;
      partition.board={
        1,0,0,0,0,0,
        0,0,0,0,0,0,
        3,3,3,3,3,3,
        3,2,2,2,0,0,
        3,2,0,0,0,0,
        3,3,2,2,3,3
      };
      expect(!legalMoves(partition.board,Blue,6).empty(),"Blue can still move in its separate territory");
      for(int expected:{22,23,29}){
        int move=-1;
        chooseAiMove(partition,move);
        expect(move==expected,difficulty+" grows around the pocket before claiming its interior");
        const auto result=applyMove(partition.board,Red,move,6);
        partition.board=result.board;
        partition.redCaptureBonus+=result.redCaptureBonus;
      }
      expect(partition.redCaptureBonus==3&&partition.board[26]==Red&&partition.board[27]==Red&&partition.board[28]==Red,
             "closing the partitioned pocket captures three cells and earns three bonus points");
    }

    for(const std::string difficulty:{"Easy","Medium","Hard"}){
      GameState partition;
      partition.size=10;
      partition.turn=Red;
      partition.difficulty=difficulty;
      partition.board={
        0,1,1,0,3,2,2,0,0,0,
        0,0,0,0,3,2,2,0,2,0,
        0,0,0,0,3,2,2,3,2,0,
        0,0,0,0,3,2,2,2,2,2,
        0,0,0,0,3,2,2,3,2,2,
        0,0,0,0,3,2,2,2,2,2,
        0,0,0,0,3,2,3,2,3,2,
        0,0,0,0,3,2,2,2,2,3,
        0,0,0,0,3,2,3,2,3,0,
        0,0,0,0,3,0,0,3,0,3
      };
      while(!legalMoves(partition.board,Red,partition.size).empty()){
        int move=-1;
        chooseAiMove(partition,move);
        const auto result=applyMove(partition.board,Red,move,partition.size);
        partition.board=result.board;
        partition.redCaptureBonus+=result.redCaptureBonus;
      }
      expect(partition.redCaptureBonus==1,
             difficulty+" saves the only capturable cell even while Blue still has a large separate territory");
    }

    {
      Game game;Json state=game.newGame(newGameRequest(6,"pvp"));const auto original=readInts(state.at("board"));
      state=game.makeMove(moveRequest(state,readInts(state.at("blueMoves")).front(),Blue));
      expect(state.at("canUndo").boolValue(),"a PvP move enables undo");
      expect(state.at("turn").intValue()==Red,"PvP passes control to Red");
      bool aiBlocked=false;try{Json request=Json::object();request["expectedRevision"]=state.at("revision").intValue();request["expectedGameId"]=state.at("gameId").intValue();game.aiMove(request);}catch(const ApiError& error){aiBlocked=error.status==409;}
      expect(aiBlocked,"AI endpoint refuses PvP games");
      state=game.makeMove(moveRequest(state,readInts(state.at("redMoves")).front(),Red));
      expect(state.at("turn").intValue()==Blue,"PvP returns control to Blue after Red's move");
      Json undoRequest=Json::object();undoRequest["expectedRevision"]=state.at("revision").intValue();undoRequest["expectedGameId"]=state.at("gameId").intValue();state=game.undo(undoRequest);
      expect(state.at("turn").intValue()==Red,"PvP undo restores one move");
      undoRequest["expectedRevision"]=state.at("revision").intValue();undoRequest["expectedGameId"]=state.at("gameId").intValue();state=game.undo(undoRequest);
      expect(readInts(state.at("board"))==original&&state.at("turn").intValue()==Blue&&!state.at("canUndo").boolValue(),"second PvP undo restores the opening state");
    }

    {
      Game game;Json state=game.newGame(newGameRequest(6,"ai","Easy"));const auto original=readInts(state.at("board"));
      state=game.makeMove(moveRequest(state,readInts(state.at("blueMoves")).front()));
      if(state.at("turn").intValue()==Red){Json ai=Json::object();ai["expectedRevision"]=state.at("revision").intValue();ai["expectedGameId"]=state.at("gameId").intValue();state=game.aiMove(ai);}
      Json undo=Json::object();undo["expectedRevision"]=state.at("revision").intValue();undo["expectedGameId"]=state.at("gameId").intValue();state=game.undo(undo);
      expect(readInts(state.at("board"))==original&&state.at("turn").intValue()==Blue&&!state.at("canUndo").boolValue(),"PvAI undo restores the player/computer turn pair");
    }

    {
      Game game;Json state=game.newGame(newGameRequest(6));Json move=moveRequest(state,readInts(state.at("blueMoves")).front());move["expectedRevision"]=999;
      bool stale=false;try{game.makeMove(move);}catch(const ApiError& error){stale=error.status==409;}
      expect(stale,"stale revisions cannot apply duplicate or out-of-date moves");
    }
    {
      Json request=Json::object();request["size"]=6;request["obstacleDensity"]=.08;request["seed"]=912;
      const Json benchmark=runBenchmark(request);const Json::Array& results=benchmark.at("results").items();
      expect(results.size()==3,"benchmark executes all three C++ AI strategies");
      for(const Json& result:results)expect(result.at("nodes").intValue()>0&&result.at("elapsed").numberValue()>=0,"benchmark reports measured backend nodes and elapsed time");
    }
    std::cout<<"Passed "<<checks<<" C++ backend checks.\n";return 0;
  }catch(const std::exception& error){std::cerr<<error.what()<<"\n";return 1;}
}
