import 'package:flutter/foundation.dart';

/// Local-only Firebase Emulator Suite endpoints.
///
/// The Docker/browser workflow uses 127.0.0.1 because the browser connects to
/// ports published by Docker on the host machine. The Android Studio emulator
/// uses 10.0.2.2. For a physical phone, set [usePhysicalDeviceHost] to true and
/// update [physicalDeviceHost] to the development computer's LAN IPv4 address.
class EmulatorConfig {
  EmulatorConfig._();

  /// This project is intentionally emulator-only. Do not add a production
  /// Firebase switch to this local demonstration build.
  static const bool useEmulators = true;

  static const bool usePhysicalDeviceHost = false;
  static const String androidEmulatorHost = '10.0.2.2';
  static const String physicalDeviceHost = '192.168.1.20';
  static const String webHost = '127.0.0.1';

  static String get host {
    if (kIsWeb) return webHost;
    if (usePhysicalDeviceHost) return physicalDeviceHost;
    return androidEmulatorHost;
  }

  static const int authPort = 9099;
  static const int firestorePort = 8080;
  static const int functionsPort = 5001;
}
