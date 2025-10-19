#include "resources/ap_web.h"

String getHtmlPage(const String& apSSID, const String& apPass, const String& networksHtml) {
    // Return the embedded HTML page. Parameters are unused because the embedded page
    // uses client-side fetch('/nets') to populate networks.
    return String(ap_html);
}

const char* getCss() {
    return style_css;
}
