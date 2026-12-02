#include "game.hpp"
#include "httplib.h"
#include <cstdlib>
#include <iostream>
#include <string>

namespace {
using territory::ApiError;
using territory::Game;

void addCors(httplib::Response& response){
  response.set_header("Access-Control-Allow-Origin","*");
  response.set_header("Access-Control-Allow-Methods","GET, POST, OPTIONS");
  response.set_header("Access-Control-Allow-Headers","Content-Type");
}
void sendJson(httplib::Response& response,int status,const Json& value){
  response.status=status;response.set_content(value.dump(),"application/json; charset=utf-8");addCors(response);
}
template<class Action>
void executeJson(const httplib::Request& request,httplib::Response& response,Game& game,Action action){
  try{
    const Json input=request.body.empty()?Json::object():Json::parse(request.body);
    sendJson(response,200,action(input));
  }catch(const ApiError& error){
    Json payload=Json::object();payload["error"]=error.what();payload["state"]=game.currentState();sendJson(response,error.status,payload);
  }catch(const std::exception& error){
    Json payload=Json::object();payload["error"]=error.what();sendJson(response,400,payload);
  }
}
}

int main(int argc,char** argv){
  int port=8080;if(argc>1){try{port=std::stoi(argv[1]);}catch(...){std::cerr<<"Invalid port.\n";return 2;}}
  Game game;httplib::Server server;server.set_payload_max_length(1024*1024);
  server.Options(R"(/.*)",[](const httplib::Request&,httplib::Response& response){response.status=204;addCors(response);});
  server.Get("/health",[](const httplib::Request&,httplib::Response& response){Json result=Json::object();result["status"]="ok";result["backend"]="C++";sendJson(response,200,result);});
  server.Post("/new-game",[&](const httplib::Request& request,httplib::Response& response){executeJson(request,response,game,[&](const Json& body){return game.newGame(body);});});
  server.Post("/make-move",[&](const httplib::Request& request,httplib::Response& response){executeJson(request,response,game,[&](const Json& body){return game.makeMove(body);});});
  server.Post("/ai-move",[&](const httplib::Request& request,httplib::Response& response){executeJson(request,response,game,[&](const Json& body){return game.aiMove(body);});});
  server.Post("/benchmark",[&](const httplib::Request& request,httplib::Response& response){executeJson(request,response,game,[&](const Json& body){return territory::runBenchmark(body);});});
  server.Get("/game-state",[&](const httplib::Request&,httplib::Response& response){sendJson(response,200,game.currentState());});
  server.Post("/undo",[&](const httplib::Request& request,httplib::Response& response){executeJson(request,response,game,[&](const Json& body){return game.undo(body);});});
  server.Get("/algorithm-stats",[&](const httplib::Request&,httplib::Response& response){sendJson(response,200,game.algorithmStats());});
  std::cout<<"Territory Conquest C++ API listening on http://127.0.0.1:"<<port<<std::endl;
  if(!server.listen("127.0.0.1",port)){std::cerr<<"Could not start API server on port "<<port<<".\n";return 1;}
  return 0;
}
