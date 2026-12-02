#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
#include "realtime_json.h"
using namespace realtime;
int main(int, char **argv) {
  std::ifstream in(argv[1]);
  std::string line;
  while (std::getline(in, line)) {
    const char *type = string_value(line.c_str(), "\"type\"");
    char out[200], kind[80];
    copy_string(type, kind, sizeof(kind));
    const char *t = string_value(line.c_str(), "\"transcript\"");
    if (!t) t = string_value(line.c_str(), "\"message\"");
    copy_string(t, out, sizeof(out));
    std::printf("%s | %s\n", kind, out);
  }
}
