#include "html.h"

#include "form.h"

namespace admin {

namespace {

const char STYLE[] = R"(
:root{color-scheme:light dark;--line:#8886;--bad:#c62828;--good:#2e7d32}
body{font:16px/1.4 system-ui,sans-serif;max-width:34em;margin:0 auto;padding:16px}
h1{font-size:1.4em}fieldset{border:1px solid var(--line);border-radius:8px;margin:0 0 16px}
legend{font-weight:600}label{display:block;margin:12px 0 4px}
input,select,textarea{box-sizing:border-box;width:100%;font:inherit;padding:8px}
input[type=checkbox],input[type=radio]{width:auto;margin-right:8px}
button{font:inherit;padding:10px 20px;margin:4px 0}
small{display:block;opacity:.7;margin-top:4px}
nav{display:flex;gap:16px;align-items:center;margin-bottom:16px}nav form{margin-left:auto}
nav button{padding:6px 12px}
.log{font:13px/1.4 ui-monospace,monospace;margin:0;padding:4px 0;border-top:1px solid var(--line);overflow-wrap:anywhere}
.log time{opacity:.6;margin-right:8px}.l1{color:var(--bad)}.l2{color:#b57c00}
.error,.done,.warn{border-left:4px solid;padding:8px 12px;overflow-wrap:anywhere}
.error{border-color:var(--bad)}.done{border-color:var(--good)}.warn{border-color:#e6a100}
)";

}  // namespace

std::string page_head() {
  return std::string("<!doctype html><html lang=en><head><meta charset=utf-8>"
                     "<meta name=viewport content=\"width=device-width,initial-scale=1\"><title>Voice PE</title><style>") +
         STYLE + "</style></head><body><h1>Voice PE</h1>";
}

const char PAGE_END[] = "</body></html>";

std::string page(const std::string &body) { return page_head() + body + PAGE_END; }

std::string line(const char *kind, const std::string &text) {
  return text.empty() ? "" : std::string("<p class=") + kind + " role=status>" + escape_html(text) + "</p>";
}

std::string lines(const Notice &notice) { return line("error", notice.error) + line("done", notice.done); }

std::string hint(const char *text) { return text == nullptr ? "" : std::string("<small>") + text + "</small>"; }

// A labelled input; attributes go into the tag as they are.
std::string input(const char *name, const char *label, const std::string &value, const std::string &attributes,
                  const char *help) {
  return std::string("<label for=") + name + ">" + label + "</label><input id=" + name + " name=" + name +
         " value=\"" + escape_html(value) + "\" " + attributes + ">" + hint(help);
}

}  // namespace admin
