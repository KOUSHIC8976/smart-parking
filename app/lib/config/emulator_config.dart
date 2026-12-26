import 'package:flutter/foundation.dart';

/// Local Firebase Emulator Suite endpoints.
///
/// When Flutter Web is opened from a phone at http://<laptop-lan-ip>:8081,
/// Uri.base.host resolves to the laptop LAN IP so the browser connects back
/// to the Docker-published emulator ports on that same laptop.
class EmulatorConfig {
  EmulatorConfig._();

  static const bool useEmulators = true;

  /// Android Studio emulator -> host loopback alias.
  static const String androidEmulatorHost = '10.0.2.2';

  /// Set this to the laptop's LAN IPv4 address when running a native app on
  /// a physical Android phone (not required for Flutter Web).
  static const String physicalDeviceHost = '192.168.1.20';
  static const bool usePhysicalDeviceHost = false;

  static String get host {
    if (kIsWeb) {
      final browserHost = Uri.base.host;
      return browserHost.isNotEmpty ? browserHost : '127.0.0.1';
    }
    if (usePhysicalDeviceHost) return physicalDeviceHost;
    return androidEmulatorHost;
  }

  static const int authPort = 9099;
  static const int firestorePort = 8080;
  static const int functionsPort = 5001;
}
