#pragma once
#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <stdio.h>
#include <type_traits>
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define DEFAULT 1
#define A0 14
#define A1 15
#define A4 18
#define A5 19
#define F_CPU 16000000UL
#define HEX 16
#define F(s) s
struct FakeSerial {
 void begin(int) {}
 template<class T> void print(T) {}
 template<class T> void print(T,int) {}
 template<class T> void println(T) {}
 template<class T> void println(T,int) {}
 void flush() {}
};
extern FakeSerial Serial;
uint32_t micros();
uint32_t millis();
void delay(unsigned long);
int analogRead(uint8_t);
void analogReference(uint8_t);
void pinMode(uint8_t,uint8_t);
int digitalRead(uint8_t);
void digitalWrite(uint8_t,uint8_t);
void tone(uint8_t,unsigned int);
void noTone(uint8_t);

class Print {
public:
 virtual size_t write(uint8_t c)=0;
 size_t write(const uint8_t *p,size_t n){size_t v=0;while(n--)v+=write(*p++);return v;}
 size_t print(const char *p){size_t n=0;while(*p)n+=write((uint8_t)*p++);return n;}
 size_t print(char c){return write((uint8_t)c);}
 template<class T> typename std::enable_if<std::is_integral<T>::value,size_t>::type
 print(T x){char b[32];snprintf(b,sizeof(b),"%ld",(long)x);return print(b);}
 size_t print(float x,int places=2){char b[32];snprintf(b,sizeof(b),"%.*f",places,(double)x);return print(b);}
};
using __FlashStringHelper = char;
