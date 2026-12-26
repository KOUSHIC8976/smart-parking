#pragma once

// Copy to config.h for the ENTRY_01 ESP32-CAM. Do not commit config.h.
#define WIFI_SSID       "YOUR_ROUTER_SSID"
#define WIFI_PASSWORD   "YOUR_ROUTER_PASSWORD"
#define GATE_DEVICE_KEY "SAME_VALUE_AS_ENTRY_GATE_DEVICE_KEY_IN_DOCKER_ENV"
#define GATE_TYPE       "entry"

// Replace with the laptop's current IPv4 address from ipconfig.
// Docker must publish port 5001 to the LAN and Windows Firewall must allow it.
#define GATE_SCAN_URL "http://192.168.1.20:5001/smart-parking-demo/asia-south1/gateScan"

// Local LAN HTTP only. Use a trusted CA PEM if switching to HTTPS.
#define GATE_ROOT_CA_CERT nullptr
