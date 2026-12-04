#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
#include "realtime_json.h"
using namespace realtime;
int main(int, char **argv) {
  for (const char *question : {"Do you eat fish?\"", "Fish or meat? \"", "He asked \\\"why?\\\"\"", "Ready?\\n\"",
                               "(really?)\"", "\xe5\xa5\xbd\xe5\x90\x97\xef\xbc\x9f\""})
    assert(ends_with_question(question));
  for (const char *other : {"Here you go.\"", "Why? Because.\"", "\"", "?x\"", "a \\\"quote\\\"\""})
    assert(!ends_with_question(other));
  assert(!ends_with_question(nullptr));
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
    if (std::string(kind) == "response.done") {
      const bool failed = has_value(line.c_str(), "\"status\"", "failed");
      assert(failed == (line.find("rate_limit_exceeded") != std::string::npos));
      std::printf("  failed: %s\n", failed ? "yes" : "no");
    }
  }
}
