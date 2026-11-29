import 'package:flutter/foundation.dart';

/// Emulator endpoints. Android Studio's standard Android emulator uses
/// 10.0.2.2 to reach the host computer. For a physical phone, replace this
/// with the cloud lead laptop's LAN IPv4 address (for example 192.168.1.20).
class EmulatorConfig {
  static const bool useEmulators = bool.fromEnvironment(
    'USE_FIREBASE_EMULATORS',
    defaultValue: true,
  );

  static const String androidEmulatorHost = '10.0.2.2';
  static const String physicalDeviceHost = '192.168.1.20'; // CHANGE if using a phone.

  static String get host {
    if (kIsWeb) return '127.0.0.1';
    // Change this to physicalDeviceHost when testing on a real Android phone.
    return androidEmulatorHost;
  }

  static const int authPort = 9099;
  static const int firestorePort = 8080;
  static const int functionsPort = 5001;
}
