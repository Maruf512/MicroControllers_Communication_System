#include <Arduino.h>
#include <string.h>
#include <stdio.h>

void setup() {
  Serial1.begin(9600); // Use Serial1 (PA9 TX, PA10 RX)
}

void println(const char *text, int priority) {
  char buf[128];
  sprintf(buf,
    "{\"proto\":\"v1\",\"src\":\"STM32\",\"msg\":\"%s\",\"priority\":%d}\n",
    text, priority);
  Serial1.print(buf);
}

void loop() {
  println("Hello from STM32", 2);
  delay(2000);
}
