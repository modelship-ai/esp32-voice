#include "wifi_pages.h"

#include "styles.h"

namespace admin {

namespace {

void network_row(PageWriter &out, const Network &network, const std::string &current) {
  const bool connected = network.ssid == current;
  out.raw("<label class=net><input type=radio name=network value=\"").text(network.ssid);
  out.raw(connected ? "\" checked><span>" : "\"><span>").text(network.ssid).raw("<small>");
  out.raw(connected ? "connected \xc2\xb7 " : "").raw(network.locked ? "locked" : "open").raw(" \xc2\xb7 ");
  out.number(network.rssi).raw(" dBm</small></span><i class=\"sig s").number(signal_bars(network.rssi)).raw("\"></i></label>");
}

// The networks to pick from, a box for a hidden one, and the password.
void picker(PageWriter &out, const DeviceInfo &info, const char *scan, const char *save,
            const std::vector<Network> &networks, const std::string &current) {
  out.raw("<form method=post action=/wifi><fieldset><legend>Network</legend><div class=nets>");
  if (networks.empty())
    out.raw("<p>No networks seen yet.</p>");
  for (const Network &network : networks)
    network_row(out, network, current);
  out.raw("</div><p class=bar><small>").raw(info.five_ghz ? "" : "The device only joins 2.4 GHz networks.");
  out.raw("</small><a class=\"btn ghost\" href=\"")
      .raw(scan)
      .raw("\">Scan again</a></p>");
  input(out, "hidden", "Other network", "", "spellcheck=false autocapitalize=off",
        "The name of a hidden network. It wins over the list.");
  password_input(out, "password", "Password", "autocomplete=off", "wpass");
  hint(out, "Empty for an open network.");
  out.raw("<button>").raw(save).raw("</button></fieldset></form>");
}

// A page that is one message.
void message_page(PageWriter &out, const DeviceInfo &info, const char *title) {
  begin_page(out, info, title, "");
  page_header(out, info, Section::NONE);
}

}  // namespace

int signal_bars(int rssi) {
  if (rssi >= -55)
    return 4;
  if (rssi >= -67)
    return 3;
  return rssi >= -78 ? 2 : 1;
}

void wifi_page(PageWriter &out, const DeviceInfo &info, const WifiStatus &status, const std::vector<Network> &networks,
               const Notice &notice) {
  begin_page(out, info, "Wi-Fi", styles::WIFI);
  page_header(out, info, Section::WIFI);
  notices(out, notice);
  if (status.ssid.empty()) {
    out.raw("<p class=stat><i class=\"dot off\"></i><span>Not connected</span></p>");
  } else {
    out.raw("<p class=stat><i class=dot></i><span>Connected to <b>").text(status.ssid).raw("</b> \xc2\xb7 \xe2\x88\x92");
    out.number(status.rssi < 0 ? -status.rssi : status.rssi).raw(" dBm \xc2\xb7 ").text(status.ip).raw("</span></p>");
  }
  paragraph(out, "warn", "Saving restarts the device. If it can't join, it opens its own hotspot after about a minute.");
  picker(out, info, "/wifi?scan", "Save and restart", networks, status.ssid);
  end_page(out, info);
}

void wifi_restarting_page(PageWriter &out, const DeviceInfo &info, const std::string &ssid) {
  message_page(out, info, "Restarting");
  paragraph(out, "done", "Restarting to join " + ssid + ".");
  out.raw("<p>Reload this address in a minute. If it doesn't answer, look for the device's own hotspot.</p>");
  end_page(out, info);
}

void hotspot_page(PageWriter &out, const DeviceInfo &info, const std::vector<Network> &networks, const Notice &notice) {
  begin_page(out, info, "Wi-Fi", styles::WIFI);
  page_header(out, info, Section::NONE);
  notices(out, notice);
  out.raw("<p>Choose the Wi-Fi network for this device.</p>");
  picker(out, info, "/scan", "Save", networks, "");
  end_page(out, info);
}

void hotspot_confirm_page(PageWriter &out, const DeviceInfo &info, const std::string &ssid, const std::string &address,
                          int seconds) {
  message_page(out, info, "Press the button");
  out.raw("<p class=warn><b>Now press the ").text(info.button_name).raw(" on the device</b>, within ").number(seconds);
  out.raw(" seconds.</p>");
  out.raw("<p>It then restarts and joins ").text(ssid).raw(". Put your phone back on that network and open <b>");
  out.text(address).raw("</b></p><p>Note the address: this hotspot closes. If it appears again after a minute or two, "
                        "the device could not join; connect to it and try again.</p>");
  end_page(out, info);
}

}  // namespace admin
