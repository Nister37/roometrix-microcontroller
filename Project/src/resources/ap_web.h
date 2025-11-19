#ifndef SRC_RESOURCES_AP_WEB_H
#define SRC_RESOURCES_AP_WEB_H

#include <Arduino.h>

// Forward declarations to avoid deep include chains
class MHZ19C;
class ENS160;
class AHT2x;
class INMP441;
class HTTPApi;
namespace people_counter {
    class PeopleCounter;
}

// Lightweight embedded AP page and CSS as fallback if SPIFFS resources are not present.
String getHtmlPage(const String& apSSID, const String& apPass, const String& networksHtml);
const char* getCss();

// Debug status webserver helpers used in debugging mode (connected to DEBUGGING_WIFI_SSID).
void debugWeb_init(MHZ19C* mhz,
                   ENS160* ens160,
                   AHT2x* aht2x,
                   INMP441* mic,
                   people_counter::PeopleCounter* pc,
                   HTTPApi* api);
void debugWeb_handleClient();

const char ap_html[] = R"rawliteral(
<!doctype html>
<html>
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>Roometrix WiFi Setup</title>
  <link rel="stylesheet" href="/style.css">
</head>
<body>
  <div class="wrap">
    <h2>Roometrix WiFi Configuration</h2>
    <p>Connect to the Wi‑Fi network <strong>Roometrix</strong> (password: <strong>ConfigureME</strong>) to configure the device.</p>
    <form method="POST" action="/save">
      SSID:<br>
      <input name="ssid" id="ssid" list="nets" type="text"><br>
      Password:<br>
      <input name="pass" type="password"><br>
      <input type="submit" value="Save and Restart">
    </form>
    <datalist id="nets"></datalist>
    <p class="hint">After saving, the device will restart and attempt to connect to the network.</p>
  </div>
  <script>
    // Fetch available networks and populate datalist
    fetch('/nets')
      .then(function(resp){ return resp.text(); })
      .then(function(text){ document.getElementById('nets').innerHTML = text; })
      .catch(function(){ /* ignore errors */ });
  </script>
</body>
</html>
)rawliteral";

const char style_css[] = R"rawliteral(
body{font-family:Arial,sans-serif;background:#f6f7fb;color:#222;margin:0;padding:0;}
.wrap{max-width:360px;margin:30px auto;padding:16px;background:#fff;border-radius:6px;box-shadow:0 1px 3px rgba(0,0,0,0.06);}
h2{margin:0 0 8px;font-size:18px;color:#111;}
p{font-size:13px;margin:0 0 12px;color:#333;}
input[type=text],input[type=password]{width:100%;box-sizing:border-box;padding:8px;margin:6px 0 12px;border:1px solid #ccc;border-radius:4px;}
input[type=submit]{background:#0078d7;color:#fff;padding:8px 12px;border:0;border-radius:4px;cursor:pointer;}
.hint{color:#666;font-size:12px;margin-top:8px;}
)rawliteral";

#endif // SRC_RESOURCES_AP_WEB_H
