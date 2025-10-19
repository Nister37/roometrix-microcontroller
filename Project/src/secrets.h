// SPDX-License-Identifier: CC0-1.0
// src/secrets.h - safe, commit-able placeholder for compile-time configuration
//
// This file is intentionally safe to commit: it contains placeholder values
// and documentation only. Replace values locally if you need to provide real
// WiFi credentials, but avoid committing real secrets to version control.

#ifndef SECRETS_H
#define SECRETS_H

// Example compile-time WiFi credentials (secondary fallback).
// Leave empty to force provisioning AP to start (preferred for shared repos).
#define WIFI_SSID ""
#define WIFI_PASSWORD ""

// Provisioning AP defaults used when no runtime/caller-provided SSID/pass exist.
// It's safe to leave the default SSID here. Use empty string for open AP or
// set a short password if you want to protect provisioning.
#define PROV_AP_SSID "Roometrix"
#define PROV_AP_PASS "ConfigureME"

#endif // SECRETS_H

