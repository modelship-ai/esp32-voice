#!/bin/sh
# The tests that run on a computer: the rate converter, the conversation's rules, the reading of server events and
# the settings pages. With a modelship checkout that has a .venv, also what the device sends and reads against
# modelship's own code.
# Usage: test/run.sh [modelship checkout]
set -e
here=$(cd "$(dirname "$0")" && pwd)
realtime="$here/../components/realtime"
admin="$here/../components/admin_page"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
build() {  # build <program> <sources and flags>
  program=$1
  shift
  g++ -std=c++17 -Wall -I "$realtime" "$@" -o "$out/$program"
}

gcc -O2 -Wall -c "$realtime/resampler.c" -o "$out/resampler.o"
build converter_test -O2 "$here/converter_test.cpp" "$realtime/rate_converter.cpp" "$out/resampler.o" -lm
"$out/converter_test" > "$out/converter.txt" || { cat "$out/converter.txt"; exit 1; }
tail -n 1 "$out/converter.txt"

build conversation_test "$here/conversation_test.cpp" "$realtime/conversation.cpp"
"$out/conversation_test"

build protocol_test "$here/protocol_test.cpp" "$realtime/server_events.cpp" "$realtime/session_message.cpp"
"$out/protocol_test"

# the settings pages, with ESPHome's include paths made up
mkdir -p "$out/include/esphome/components"
ln -s "$realtime" "$out/include/esphome/components/realtime"
build admin_test -I "$out/include" -I "$admin" "$here/admin_test.cpp" \
  "$admin/behaviour.cpp" "$admin/device_page.cpp" "$admin/form.cpp" "$admin/hotspot_site.cpp" "$admin/html.cpp" \
  "$admin/log_buffer.cpp" "$admin/log_text.cpp" "$admin/login.cpp" "$admin/login_pages.cpp" "$admin/logs_page.cpp" \
  "$admin/networks.cpp" "$admin/page_writer.cpp" "$admin/settings_codec.cpp" "$admin/settings_form.cpp" \
  "$admin/settings_page.cpp" "$admin/site.cpp" "$admin/wifi_pages.cpp"
"$out/admin_test"

checkout=$1
[ -n "$checkout" ] || { echo "modelship checks: skipped (no checkout given)"; exit 0; }
build parse_test "$here/parse_test.cpp" "$realtime/server_events.cpp" "$realtime/session_message.cpp"
build message_test "$here/message_test.cpp" "$realtime/session_message.cpp"
"$out/message_test" > "$out/messages.txt"
cd "$checkout"
.venv/bin/python "$here/events.py" > "$out/events.jsonl"
"$out/parse_test" "$out/events.jsonl"
PYTHONPATH=. .venv/bin/python "$here/session_check.py" "$out/messages.txt"
