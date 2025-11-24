# Access Point (AP) Provisioning — Troubleshooting Guide

This document explains how the AP provisioning flow works in this firmware and gives a detailed troubleshooting checklist for the most common problems when you cannot reach the configuration web page (http://192.168.4.1).

The project starts a simple access point named `Roometrix` when it cannot connect to saved Wi‑Fi credentials. The small web UI at `http://192.168.4.1/` lets you enter SSID and password and saves them to Preferences (NVS).

The credentials are saved and stored in non-volatile storage (NVS) using the `Preferences` library. On next boot the device attempts to connect to the provided Wi‑Fi network.

---

## Quick checklist — how provisioning works (summary)

1. If device cannot connect using saved credentials or `src/secrets.h`, it starts AP mode with SSID `Roometrix`.
2. In AP mode the firmware starts an HTTP server on the device at `192.168.4.1` and serves a simple form.
3. You must connect your laptop/phone directly to the AP SSID (`Roometrix`) and open http://192.168.4.1 in a web browser. The provisioning AP is protected by a default WPA2 password: `ConfigureME`.
4. On submit the credentials are saved to NVS and the device restarts and attempts to connect to the provided network.

---

## Step‑by‑step connection procedure (recommended)

1. Power the device and open Serial Monitor (115200) to watch logs. Look for lines:
   - `AP started: Roometrix` or `Configuration server started (http://192.168.4.1/)`.
   - Optionally, if you ESP32-WROOM32 with build-in LED diode on GPIO2 (D2), you should see it blinking slowly (500 ms on/off) indicating AP mode.
2. On your laptop/phone Wi‑Fi list, find and join `Roometrix`.
   - The provisioning AP uses default password `ConfigureME` unless you changed it in `src/main.cpp`.
   - If you see several networks, make sure you choose exactly `Roometrix`.
3. After connection, open a browser and navigate explicitly to:
   ```
   http://192.168.4.1/
   ```
   - Use `http://` (not `https://`).
   - Try with another browser or incognito/private mode to avoid cached redirects.
4. Fill SSID and password and submit. Wait for confirmation on the web page; device will restart.

---

## If you cannot open the configuration page — troubleshooting steps

Follow these steps in order, test after each step.

### 1) Verify the device actually started the AP
- Check the Serial output. The firmware prints the AP startup lines. If the Serial output does not show AP messages, the device may have connected to an existing Wi‑Fi instead, or crashed.
- If there's no Serial output at all, ensure device is powered and Serial is connected.

### 2) Ensure your laptop is connected to the device AP, not your home router
- Many users remain connected to their home Wi‑Fi and wonder why `http://192.168.4.1` doesn't load — you must join the AP network `Roometrix`.
- On Windows: open Network icon → click the SSID and connect to `Roometrix` (password `ConfigureME`).
- On macOS: use Wi‑Fi menu → choose `Roometrix`.
- On Linux: use network manager or `nmcli` to switch to the AP.

### 3) Check IP address and route on your laptop
- After connecting to AP, verify you actually got an IP in the 192.168.4.x range.

Windows:
```bat
ipconfig /all
# or
netsh wlan show interfaces
```
Look for `IPv4 Address` on the interface connected to `Roometrix` (should be `192.168.4.x`).

Linux / macOS:
```bash
ip addr show
# or
ifconfig
```
Look for the Wi‑Fi interface IP (should be `192.168.4.x`). If you see no IP or an APIPA `169.254.x.x`, DHCP from the device did not work.

### 4) Ping the device
- From your laptop while connected to AP:
```bash
ping 192.168.4.1
```
- If ping fails, check `arp -a` to see if the MAC of 192.168.4.1 is visible.

### 5) Disable other network interfaces temporarily
- If your laptop has an active Ethernet or another Wi‑Fi connection, the OS may keep using the other interface for default routing and DNS. Disable other interfaces (ethernet, corporate Wi‑Fi, VPN) and keep only the connection to `Roometrix`.
- On Windows you can disable adapters via Network Connections.

### 6) Disable VPN, proxies, firewall, or antivirus temporarily
- VPNs and proxies can cause all HTTP traffic to be routed via remote gateways, preventing direct access to local 192.168.4.1.
- Turn off VPN and test again.

### 7) Try a different device (phone/tablet)
- If your phone connects to `Roometrix` and opens `http://192.168.4.1` successfully, the problem is specific to the laptop (OS network settings, firewall, VPN).

### 8) Browser issues
- Use a fresh browser tab or incognito/private mode to avoid cached redirects.
- Try `http://192.168.4.1/` explicitly (some browsers auto-upgrade to HTTPS or append paths).

### 9) Check Access Point isolation / AP client isolation
- Some AP implementations isolate clients from accessing the AP's web service. Unlikely for this simple firmware, but if you modified code or router settings, check for client isolation.

### 10) Verify device log prints the server started
- Serial log should show `Configuration server started (http://192.168.4.1/)` — if it prints but you still cannot open, check step 3–5.

### 11) If DHCP failed: set a static IP on your laptop
- If the device's DHCP didn't give an IP, manually assign your Wi‑Fi interface a static address in the `192.168.4.x` range (e.g. `192.168.4.2` with gateway `192.168.4.1`) and try browsing again.

Windows example: set IPv4 manual on adapter to `192.168.4.2` / `255.255.255.0` / Gateway `192.168.4.1`.

### 12) ARP and MAC troubleshooting
- On your laptop, run `arp -a` to see if the MAC address for 192.168.4.1 appears. If the MAC is present, the link-layer works — the problem is likely HTTP/browser.

### 13) Power-cycle the device and retry
- Some transient errors (stuck DHCP or web server) are solved by a reboot.

### 14) Force AP mode in firmware (if needed)
- If your device always finds saved Wi‑Fi credentials and never starts AP, temporarily wipe stored preferences by editing `src/secrets.h` to be empty or add code to clear `Preferences` at boot.
- Alternatively, temporarily `prefs.putString("ssid","" )` in setup to force AP.

---

## LED status indicator (GPIO2 - D2)

This firmware uses the on-board LED on GPIO2 (referred to as `LED_D2`) to indicate provisioning and Wi‑Fi status. See `docs/LED_D2.md` for details on available modes, brightness and behavior.

- Continuous ON — device is connected to Wi‑Fi (steady operation).
- 500 ms blink (on/off) — device is not connected to its configured Wi‑Fi and is attempting reconnection.
- Provisioning failure pattern — after you submit credentials in the AP portal and the device fails to connect to the provided network, the device will restart the AP and signal a failure with a repeated pattern: 5 quick blinks within 1 second followed by a 2 second pause (repeats). This indicates that provisioning did not succeed and the AP is available again for re-provisioning.

These LED patterns help diagnosing whether the device successfully connected after provisioning or requires reconfiguration.

---

## Quick diagnostic commands and what to look for

- Windows:
```bat
netsh wlan show interfaces
ipconfig /all
arp -a
ping 192.168.4.1
```

- Linux / macOS:
```bash
nmcli device wifi list
ip addr show
arp -a
ping 192.168.4.1
curl -v http://192.168.4.1/
```

Look for:
- Your Wi‑Fi adapter IP in `192.168.4.x`
- Ping replies from 192.168.4.1
- HTTP status or HTML when fetching http://192.168.4.1/

---

## Common causes and fixes (short)

- You never switched your laptop to the AP — connect to `Roometrix` explicitly.
- Another network interface (Ethernet/VPN) steals routing — disable it or use static IP on Wi‑Fi adapter.
- Browser upgrade to HTTPS/proxy/VPN interferes — use plain HTTP and disable proxy/VPN.
- Device did not really start AP — check Serial logs and power/cable.
- DHCP failed — set a static IP on your laptop and retry.

---
