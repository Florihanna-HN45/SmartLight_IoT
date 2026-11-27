#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "scheduler_core.h"
static int64_t at(int minute,int day=21000){
  return ((int64_t)day*1440LL+minute)*60LL-7LL*3600LL;
}
int main(){
  assert(!scheduleForUtc(0,420).valid);
  assert(scheduleForUtc(at(0),420).pwm==40);
  assert(scheduleForUtc(at(269),420).pwm==40);
  assert(scheduleForUtc(at(270),420).pwm==60);
  assert(scheduleForUtc(at(329),420).pwm==60);
  assert(scheduleForUtc(at(330),420).pwm==0);
  assert(scheduleForUtc(at(1079),420).pwm==0);
  assert(scheduleForUtc(at(1080),420).pwm==100);
  assert(scheduleForUtc(at(1320),420).pwm==70);
  assert(scheduleForUtc(at(1439),420).pwm==70);
  auto today=scheduleForUtc(at(330),420);
  auto tomorrow=scheduleForUtc(at(330,21001),420);
  assert(today.cycle!=tomorrow.cycle);
  assert(scheduleForUtc(at(400),420).cycle==today.cycle);
  puts("PASS: UTC+7 5-slot scheduler boundaries/day rollover & stable cycle");
}
