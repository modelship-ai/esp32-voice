#!/bin/sh
# The rate converter's tone test, message parsing against events modelship generates, the device's addresses and
# session.update against its session code, and the settings page's behaviour.
# Usage: test/run.sh <modelship checkout with a .venv>
set -e
here=$(cd "$(dirname "$0")" && pwd)
checkout=$1
out=$(mktemp -d)
gcc -O2 -Wall -c "$here/../components/realtime/resampler.c" -o "$out/resampler.o"
g++ -std=c++17 -O2 -Wall -I "$here/../components/realtime" "$here/converter_test.cpp" \
  "$here/../components/realtime/rate_converter.cpp" "$out/resampler.o" -lm -o "$out/converter_test"
"$out/converter_test" | grep -E 'FAIL|^converter'
"$out/converter_test" > /dev/null
cd "$checkout"
.venv/bin/python "$here/events.py" > "$out/events.jsonl"
g++ -std=c++17 -Wall -I "$here/../components/realtime" "$here/parse_test.cpp" -o "$out/parse_test"
"$out/parse_test" "$out/events.jsonl"
g++ -std=c++17 -Wall -I "$here/../components/realtime" "$here/message_test.cpp" \
  "$here/../components/realtime/session_message.cpp" -o "$out/message_test"
"$out/message_test" > "$out/messages.txt"
PYTHONPATH=. .venv/bin/python "$here/session_check.py" "$out/messages.txt"
# the settings page, with ESPHome's include paths made up
mkdir -p "$out/include/esphome/components"
ln -s "$here/../components/realtime" "$out/include/esphome/components/realtime"
admin="$here/../components/admin_page"
g++ -std=c++17 -Wall -I "$out/include" -I "$admin" "$here/admin_test.cpp" "$admin/form.cpp" "$admin/log_buffer.cpp" "$admin/log_text.cpp" "$admin/login.cpp" \
  "$admin/settings_codec.cpp" "$admin/settings_form.cpp" "$admin/behaviour.cpp" "$admin/site.cpp" "$admin/html.cpp" \
  "$admin/networks.cpp" "$admin/wifi_pages.cpp" "$admin/hotspot_site.cpp" \
  "$admin/page_writer.cpp" "$admin/login_pages.cpp" "$admin/settings_page.cpp" "$admin/device_page.cpp" "$admin/logs_page.cpp" -o "$out/admin_test"
"$out/admin_test"
rm -rf "$out"
