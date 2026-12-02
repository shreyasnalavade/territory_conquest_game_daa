#include "game.hpp"
#include <algorithm>
#include <cctype>
#include <iostream>
#include <sstream>
#include <string>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
using Socket=SOCKET;
static void closeSocket(Socket value){closesocket(value);}
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using Socket=int;
static void closeSocket(Socket value){close(value);}
#endif
namespace {
struct Request{std::string method,path,body;};
std::string lower(std::string value){std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});return value;}
bool receive(Socket socket,Request& request){
  std::string raw;char buffer[4096];size_t bodyStart=std::string::npos,length=0;
  while(raw.size()<1024*1024+16384){int count=static_cast<int>(recv(socket,buffer,sizeof(buffer),0));if(count<=0)return false;raw.append(buffer,count);
    if(bodyStart==std::string::npos){size_t split=raw.find("\r\n\r\n");if(split==std::string::npos)continue;bodyStart=split+4;std::istringstream lines(raw.substr(0,split));std::string first;std::getline(lines,first);std::istringstream requestLine(first);requestLine>>request.method>>request.path;std::string line;
      while(std::getline(lines,line)){size_t colon=line.find(':');if(colon!=std::string::npos&&lower(line.substr(0,colon))=="content-length")try{length=static_cast<size_t>(std::stoul(line.substr(colon+1)));}catch(...){return false;}}
      if(length>1024*1024)return false;
    }
    if(bodyStart!=std::string::npos&&raw.size()>=bodyStart+length){request.body=raw.substr(bodyStart,length);return true;}
  }return false;
}
void sendResponse(Socket socket,int code,const std::string& body){
  const char* reason=code==200?"OK":code==204?"No Content":code==400?"Bad Request":code==403?"Forbidden":code==404?"Not Found":code==409?"Conflict":code==422?"Unprocessable Entity":"Internal Server Error";
  std::ostringstream out;out<<"HTTP/1.1 "<<code<<' '<<reason<<"\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: "<<body.size()<<"\r\nConnection: close\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, OPTIONS\r\nAccess-Control-Allow-Headers: Content-Type\r\n\r\n"<<body;const std::string bytes=out.str();size_t sent=0;while(sent<bytes.size()){int count=static_cast<int>(send(socket,bytes.data()+sent,static_cast<int>(bytes.size()-sent),0));if(count<=0)break;sent+=static_cast<size_t>(count);}
}
void handle(Socket socket,territory::Game& game){
  Request request;if(!receive(socket,request)){sendResponse(socket,400,"{\"error\":\"Malformed HTTP request.\"}");return;}
  const size_t query=request.path.find('?');if(query!=std::string::npos)request.path.resize(query);
  if(request.method=="OPTIONS"){sendResponse(socket,204,"");return;}
  try{const Json input=request.body.empty()?Json::object():Json::parse(request.body);Json output;
    if(request.method=="GET"&&request.path=="/health"){output=Json::object();output["status"]="ok";output["backend"]="C++";}
    else if(request.method=="POST"&&request.path=="/new-game")output=game.newGame(input);
    else if(request.method=="POST"&&request.path=="/make-move")output=game.makeMove(input);
    else if(request.method=="POST"&&request.path=="/ai-move")output=game.aiMove(input);
    else if(request.method=="POST"&&request.path=="/benchmark")output=territory::runBenchmark(input);
    else if(request.method=="GET"&&request.path=="/game-state")output=game.currentState();
    else if(request.method=="POST"&&request.path=="/undo")output=game.undo(input);
    else if(request.method=="GET"&&request.path=="/algorithm-stats")output=game.algorithmStats();
    else{output=Json::object();output["error"]="Unknown endpoint.";sendResponse(socket,404,output.dump());return;}
    sendResponse(socket,200,output.dump());
  }catch(const territory::ApiError& error){Json output=Json::object();output["error"]=error.what();output["state"]=game.currentState();sendResponse(socket,error.status,output.dump());}
   catch(const std::exception& error){Json output=Json::object();output["error"]=error.what();sendResponse(socket,400,output.dump());}
}
}
int main(int argc,char** argv){
  int port=8080;if(argc>1)try{port=std::stoi(argv[1]);}catch(...){std::cerr<<"Invalid port.\n";return 2;}
#ifdef _WIN32
  WSADATA data;if(WSAStartup(MAKEWORD(2,2),&data)!=0)return 1;
#endif
  Socket listener=socket(AF_INET,SOCK_STREAM,0);
#ifdef _WIN32
  if(listener==INVALID_SOCKET){WSACleanup();return 1;}BOOL reuse=1;setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,reinterpret_cast<const char*>(&reuse),sizeof(reuse));
#else
  if(listener<0)return 1;int reuse=1;setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&reuse,sizeof(reuse));
#endif
  sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);address.sin_port=htons(static_cast<unsigned short>(port));
  if(bind(listener,reinterpret_cast<sockaddr*>(&address),sizeof(address))<0||listen(listener,16)<0){std::cerr<<"Could not bind localhost port "<<port<<".\n";closeSocket(listener);
#ifdef _WIN32
    WSACleanup();
#endif
    return 1;
  }
  territory::Game game;std::cout<<"Territory Conquest C++ API listening on http://127.0.0.1:"<<port<<std::endl;
  while(true){Socket client=accept(listener,nullptr,nullptr);
#ifdef _WIN32
    if(client==INVALID_SOCKET)continue;
#else
    if(client<0)continue;
#endif
    handle(client,game);closeSocket(client);
  }
}
