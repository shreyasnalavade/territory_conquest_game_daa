#pragma once
#include <cctype>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// Small dependency-free JSON value/parser for the local game's REST payloads.
class Json {
public:
  using Array=std::vector<Json>;
  using Object=std::map<std::string,Json>;
  enum class Type { Null, Boolean, Number, String, Array, Object };
  Json():type_(Type::Null),boolean_(false),number_(0){}
  Json(std::nullptr_t):Json(){}
  Json(bool value):type_(Type::Boolean),boolean_(value),number_(0){}
  Json(int value):type_(Type::Number),boolean_(false),number_(value){}
  Json(long long value):type_(Type::Number),boolean_(false),number_(static_cast<double>(value)){}
  Json(double value):type_(Type::Number),boolean_(false),number_(value){}
  Json(const char* value):type_(Type::String),boolean_(false),number_(0),string_(value){}
  Json(const std::string& value):type_(Type::String),boolean_(false),number_(0),string_(value){}
  Json(std::string&& value):type_(Type::String),boolean_(false),number_(0),string_(std::move(value)){}
  Json(const Array& value):type_(Type::Array),boolean_(false),number_(0),array_(value){}
  Json(Array&& value):type_(Type::Array),boolean_(false),number_(0),array_(std::move(value)){}
  Json(const Object& value):type_(Type::Object),boolean_(false),number_(0),object_(value){}
  Json(Object&& value):type_(Type::Object),boolean_(false),number_(0),object_(std::move(value)){}

  static Json array(){return Json(Array());}
  static Json object(){return Json(Object());}
  bool isNull()const{return type_==Type::Null;}
  bool isObject()const{return type_==Type::Object;}
  bool isArray()const{return type_==Type::Array;}
  bool isString()const{return type_==Type::String;}
  int intValue(int fallback=0)const{return type_==Type::Number?static_cast<int>(number_):fallback;}
  double numberValue(double fallback=0)const{return type_==Type::Number?number_:fallback;}
  std::string stringValue(const std::string& fallback=std::string())const{return type_==Type::String?string_:fallback;}
  bool boolValue(bool fallback=false)const{return type_==Type::Boolean?boolean_:fallback;}
  Json& operator[](const std::string& key){if(type_!=Type::Object){type_=Type::Object;object_.clear();}return object_[key];}
  const Json& at(const std::string& key)const{static const Json missing;if(type_!=Type::Object)return missing;Object::const_iterator it=object_.find(key);return it==object_.end()?missing:it->second;}
  const Array& items()const{static const Array empty;return type_==Type::Array?array_:empty;}
  std::string dump()const;
  static Json parse(const std::string& input);
private:
  Type type_;bool boolean_;double number_;std::string string_;Array array_;Object object_;
  static void appendEscaped(std::string& out,const std::string& value);
  static void write(std::string& out,const Json& value);
  class Parser {
  public:
    explicit Parser(const std::string& text):text_(text),pos_(0){}
    Json parse(){skip();Json value=readValue();skip();if(pos_!=text_.size())throw std::runtime_error("Unexpected JSON content");return value;}
  private:
    const std::string& text_;size_t pos_;
    void skip(){while(pos_<text_.size()&&std::isspace(static_cast<unsigned char>(text_[pos_])))++pos_;}
    char take(){if(pos_>=text_.size())throw std::runtime_error("Unexpected end of JSON");return text_[pos_++];}
    bool consume(char c){skip();if(pos_<text_.size()&&text_[pos_]==c){++pos_;return true;}return false;}
    std::string readString(){if(take()!='"')throw std::runtime_error("Expected JSON string");std::string out;while(pos_<text_.size()){char c=take();if(c=='"')return out;if(c=='\\'){char e=take();switch(e){case '"':out+='"';break;case '\\':out+='\\';break;case '/':out+='/';break;case 'b':out+='\b';break;case 'f':out+='\f';break;case 'n':out+='\n';break;case 'r':out+='\r';break;case 't':out+='\t';break;default:throw std::runtime_error("Unsupported JSON escape");}}else out+=c;}throw std::runtime_error("Unterminated JSON string");}
    Json readValue(){skip();if(pos_>=text_.size())throw std::runtime_error("Missing JSON value");char c=text_[pos_];if(c=='"')return Json(readString());if(c=='{'){++pos_;Object obj;if(consume('}'))return Json(std::move(obj));while(true){skip();if(pos_>=text_.size()||text_[pos_]!='"')throw std::runtime_error("Expected object key");std::string key=readString();if(!consume(':'))throw std::runtime_error("Expected colon");obj[key]=readValue();if(consume('}'))break;if(!consume(','))throw std::runtime_error("Expected comma");}return Json(std::move(obj));}if(c=='['){++pos_;Array arr;if(consume(']'))return Json(std::move(arr));while(true){arr.push_back(readValue());if(consume(']'))break;if(!consume(','))throw std::runtime_error("Expected comma");}return Json(std::move(arr));}if(text_.compare(pos_,4,"true")==0){pos_+=4;return Json(true);}if(text_.compare(pos_,5,"false")==0){pos_+=5;return Json(false);}if(text_.compare(pos_,4,"null")==0){pos_+=4;return Json(nullptr);}size_t begin=pos_;if(c=='-')++pos_;while(pos_<text_.size()&&(std::isdigit(static_cast<unsigned char>(text_[pos_]))||text_[pos_]=='.'||text_[pos_]=='e'||text_[pos_]=='E'||text_[pos_]=='+'||text_[pos_]=='-'))++pos_;if(begin==pos_)throw std::runtime_error("Invalid JSON value");return Json(std::stod(text_.substr(begin,pos_-begin)));}
  };
};

inline void Json::appendEscaped(std::string& out,const std::string& value){out+='"';for(unsigned char c:value){switch(c){case '"':out+="\\\"";break;case '\\':out+="\\\\";break;case '\n':out+="\\n";break;case '\r':out+="\\r";break;case '\t':out+="\\t";break;default:if(c<0x20){const char* hex="0123456789abcdef";out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}else out+=static_cast<char>(c);}}out+='"';}
inline void Json::write(std::string& out,const Json& value){switch(value.type_){case Type::Null:out+="null";break;case Type::Boolean:out+=value.boolean_?"true":"false";break;case Type::Number:out+=std::to_string(value.number_);break;case Type::String:appendEscaped(out,value.string_);break;case Type::Array:{out+='[';bool first=true;for(const Json& item:value.array_){if(!first)out+=',';first=false;write(out,item);}out+=']';break;}case Type::Object:{out+='{';bool first=true;for(Object::const_iterator it=value.object_.begin();it!=value.object_.end();++it){if(!first)out+=',';first=false;appendEscaped(out,it->first);out+=':';write(out,it->second);}out+='}';break;}}}
inline std::string Json::dump()const{std::string out;write(out,*this);return out;}
inline Json Json::parse(const std::string& input){return Parser(input).parse();}
