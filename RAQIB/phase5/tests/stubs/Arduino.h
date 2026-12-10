#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
struct TestSerial {
  template<class... A> void printf(const char*, A...) {}
  void println(const char*) {}
};
static TestSerial Serial;
