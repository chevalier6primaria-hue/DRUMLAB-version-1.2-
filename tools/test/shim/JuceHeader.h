#pragma once
#include <string>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <array>
#include <memory>
#include <atomic>
namespace juce {
template<class T> T jlimit(T lo,T hi,T v){return v<lo?lo:(v>hi?hi:v);}
template<class T> T jmin(T a,T b){return a<b?a:b;}
template<class T> T jmax(T a,T b){return a>b?a:b;}
using uint32=uint32_t;
class String { std::string s; public:
  String(){} String(const char*c):s(c){} String(int i):s(std::to_string(i)){} String(const std::string&x):s(x){}
  String operator+(const String&o)const{return String(s+o.s);}
  friend String operator+(const char*a,const String&b){return String(std::string(a)+b.s);}
  String operator+(const char*b)const{return String(s+b);}
  const char* toRawUTF8()const{return s.c_str();} };
template<class T> class AudioBuffer { std::vector<std::vector<T>> d; public:
  void setSize(int ch,int n){d.assign((size_t)ch,std::vector<T>((size_t)n,0));}
  T* getWritePointer(int c){return d[(size_t)c].data();} const T* getReadPointer(int c)const{return d[(size_t)c].data();} };
}
