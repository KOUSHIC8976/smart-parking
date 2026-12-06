# Flutter employee app

The app supports employee registration/login, entry and exit requests, QR display,
5-minute expiry, and live slot-state updates.

## Setup

```bash
cd app
flutter create .
flutter doctor
flutter pub get
dart pub global activate flutterfire_cli
flutterfire configure
```

`flutterfire configure` replaces the temporary `lib/firebase_options.dart` placeholder.

For the Android emulator, `lib/config/emulator_config.dart` uses `10.0.2.2`.
For a physical phone on the same Wi-Fi, set `physicalDeviceHost` to the cloud
lead's laptop IPv4 address and change `host` to return that value.

Start the Firebase emulators from the repository root, seed Firestore, then run:

```bash
flutter run
```

To use a deployed Firebase project instead of emulators, run with
`--dart-define=USE_FIREBASE_EMULATORS=false`.
