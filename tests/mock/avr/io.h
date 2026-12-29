#pragma once
#include <stdint.h>
#define _BV(bit) (1U<<(bit))
#define TWINT 7
#define TWSTA 5
#define TWSTO 4
#define TWEN 2
extern uint8_t TWSR,TWBR,TWDR;
struct FakeTWCR {
 uint8_t val=0;
 operator uint8_t() const { return val; }
 FakeTWCR& operator=(uint8_t v);
};
extern FakeTWCR TWCR;
