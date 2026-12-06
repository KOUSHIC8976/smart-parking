# Smart Cloud-Based Parking Management System

A software-first implementation scaffold for the 4-person project plan. The repository is split by work package so the cloud, visitor website, employee app, and firmware can be developed independently and integrated through one Firebase contract.

## Repository structure

```text
smart-parking/
├── cloud/
│   ├── firestore.rules
│   ├── firestore.indexes.json
│   └── functions/
│       ├── index.js
│       ├── package.json
│       ├── .env.example
│       └── scripts/seed.js
├── web/
│   ├── index.html
│   ├── style.css
│   ├── app.js
│   ├── firebase-config.js
│   ├── sim.html
│   └── sim.js
├── app/                       # Flutter employee application
│   ├── pubspec.yaml
│   └── lib/
├── firmware/                  # ESP32-CAM gate firmware
│   ├── smart_parking.ino
│   ├── pins.h
│   └── config.h.example
├── tests/
│   ├── run_tests.py
│   ├── generate_test_qr.py
│   └── qr_decode_test.py
└── docs/
    ├── agreement.md
    ├── api-contract.md
    ├── demo.md
    └── viva.md
```

## Work-package ownership

| Folder | Owner | Responsibility |
|---|---|---|
| `/cloud` | Cloud lead | Firebase setup, Firestore schema/rules, callable and HTTPS functions, cleanup |
| `/web` | Visitor page and gate simulator | Visitor OTP flow, visitor QR, slot display, gate simulator |
| `/app` | Employee app | Flutter authentication, employee profile, entry/exit QR, live status |
| `/firmware` and `/tests` | Firmware/testing | ESP32-CAM QR decode, Wi-Fi, cloud gate client, hardware placeholders, tests/demo |
| `/docs` | All four | Shared agreement, API contract, demo and viva notes |

Keep one owner per code folder, use the matching branch (`cloud`, `web`, `app`, `firmware`), and merge through pull requests. The shared contract is in `docs/agreement.md` and `docs/api-contract.md`.

## Run the employee app and Firebase emulators with Docker (recommended)

This mode runs the Flutter employee app as a browser app behind Nginx and runs the Firebase Authentication, Firestore, and Cloud Functions emulators in a second container. You only need Docker Desktop with the WSL 2 backend on Windows; Flutter, Dart, Node.js, Java, and Firebase CLI are installed inside the images.

> This runs the Flutter app in a browser at `http://localhost:8081`. It does not run an Android emulator or produce a native APK. Native Android, ESP32 camera, and physical gate tests still require their respective target devices.

1. Install and start [Docker Desktop](https://www.docker.com/products/docker-desktop/).
2. Extract the repository and open PowerShell in the `smart-parking` root folder.
3. Create a local Docker environment file (optional for the employee app; needed for gate simulator authentication):

   ```powershell
   Copy-Item .env.docker.example .env
   notepad .env
   ```

   Change `GATE_DEVICE_KEY` to a long random local secret. Do not commit `.env`.

4. Build and start both containers:

   ```powershell
   docker compose up --build -d
   ```

   The first build downloads the Flutter image, Flutter packages, Firebase CLI, and emulator binaries; allow it to finish.

5. Seed the ten parking slots (run once after the emulators are ready):

   ```powershell
   docker compose exec firebase node cloud/functions/scripts/seed.js
   ```

6. Open the services:

   | Service | URL |
   |---|---|
   | Flutter employee app | `http://localhost:8081` |
   | Firebase Emulator UI | `http://localhost:4000` |
   | Authentication emulator | `http://localhost:9099` |
   | Firestore emulator | `http://localhost:8080` |
   | Functions emulator | `http://localhost:5001` |

Useful commands:

```powershell
docker compose logs -f                 # Follow logs from both containers
docker compose logs -f firebase       # Firebase / Functions logs
docker compose ps                     # Container status
docker compose down                   # Stop and remove containers; retain emulator data
docker compose down -v                # Also remove the named Node modules volume
```

The emulator data is persisted in `docker/emulator-data/`. The Firebase emulator ports are bound to localhost, not exposed to your LAN. The Flutter web app uses `127.0.0.1` to reach those published emulator ports from the browser.

If you change Flutter source files, rebuild the employee app container:

```powershell
docker compose up --build -d employee-app
```

## 1. Prerequisites

- Node.js 20 LTS and npm
- Firebase CLI: `npm install -g firebase-tools`
- Flutter SDK and Android Studio for `/app`
- Python 3.10+ for `/tests`
- Arduino IDE with ESP32 board support for `/firmware`

## 2. Configure Firebase emulators

From the repository root:

```bash
firebase login
```

Copy the project alias example and set the same project ID used by the web config:

```bash
cp .firebaserc.example .firebaserc
```

For the local demo, use `smart-parking-demo` as the Firebase project ID (the example client configuration already uses it). Install function dependencies and create a local device key:

```bash
cd cloud/functions
npm install
cp .env.example .env
```

Edit `cloud/functions/.env` and set `GATE_DEVICE_KEY` to a long random value. Do not commit `.env`.

In a terminal at the repository root, start all emulators:

```bash
firebase emulators:start --project smart-parking-demo
```

The expected ports match the project plan:

| Service | Port |
|---|---:|
| Authentication | 9099 |
| Firestore | 8080 |
| Functions | 5001 |
| Hosting | 5000 |
| Emulator UI | 4000 |

In a second terminal, seed the settings document and ten free slots:

```bash
cd cloud/functions
npm run seed
```

Open the Emulator UI at `http://localhost:4000`.

## 3. Configure the visitor website

Edit `web/firebase-config.js` with the Firebase Web App configuration. For emulator development leave `useEmulators = true` and set `projectId` to `smart-parking-demo`.

Open:

- Visitor page: `http://localhost:5000/`
- Gate simulator: `http://localhost:5000/sim.html`

To test on a phone connected to the same Wi-Fi, open `http://<cloud-lead-laptop-ip>:5000/`. Ensure the laptop firewall allows the emulator ports. In `firebase-config.js`, the page uses its current hostname to reach emulators.

Enable **Phone** sign-in in Firebase Authentication. In the emulator, use the test OTP shown in the Auth Emulator UI/terminal. Real SMS is a production setup and can require a Blaze billing plan; the project plan allows the emulator to be used for the demo.

For local gate-simulator tests, enter the same device key stored in `cloud/functions/.env`. Do not expose the simulator or device key to public users.

## 4. Configure the Flutter employee app

```bash
cd app
flutter create .
flutter doctor
flutter pub get
dart pub global activate flutterfire_cli
flutterfire configure
flutter run
```

`flutterfire configure` replaces the included placeholder `lib/firebase_options.dart` with your project-specific configuration.

The default Android emulator host is `10.0.2.2`. For a physical phone, change `physicalDeviceHost` in `app/lib/config/emulator_config.dart` to the cloud lead's laptop LAN IP, then set `host` to return it. The app connects to Auth 9099, Firestore 8080, and Functions 5001 in debug/emulator mode.

Use `--dart-define=USE_FIREBASE_EMULATORS=false` for a configured deployed Firebase project.

## 5. Configure ESP32-CAM firmware

Copy `firmware/config.h.example` to `firmware/config.h`, then set Wi-Fi credentials, the exact same device key, the gate endpoint, and `GATE_TYPE` (`entry` or `exit`). For a deployed HTTPS endpoint, also supply the trusted root CA PEM as `GATE_ROOT_CA_CERT`; the firmware fails closed rather than disabling certificate checks. `config.h` is ignored by Git.

Install the Arduino libraries:

- ESP32 board package by Espressif
- `ESP32QRCodeReader`
- `ArduinoJson`
- `LiquidCrystal_I2C`
- `ESP32Servo`

Select **AI Thinker ESP32-CAM** and confirm the module has PSRAM. The QR reader library documents the camera model and `QRCodeData` decoding API in its upstream example. See the project link in the implementation notes in `docs/firmware.md`.

Set actual GPIO values in `firmware/pins.h` only after checking the ESP32-CAM pinout and completing bench wiring. The sketch has placeholder behavior for the servo, sensor, buzzer, and LCD. With no vehicle sensor pin assigned, the barrier closes after the 10-second safety timeout.

Use an HTTP gate URL only against the local emulator on a trusted LAN. Use the HTTPS Cloud Functions URL after deployment.

## 6. Tests

Install Python dependencies:

```bash
cd tests
python -m venv .venv
# Windows: .venv\\Scripts\\activate
# macOS/Linux: source .venv/bin/activate
pip install -r requirements.txt
```

Run the basic gate endpoint tests:

```bash
# Windows PowerShell
$env:GATE_DEVICE_KEY="your-local-device-key"
python run_tests.py

# macOS/Linux
GATE_DEVICE_KEY="your-local-device-key" python run_tests.py
```

Set `GATE_SCAN_URL` if the emulator URL differs. The basic suite checks a wrong device key, invalid QR shape, and an unknown QR. To test a real issued QR token, set `ENTRY_QR` to a fresh unused entry QR generated by the visitor page/app; this test consumes it. Set `EXIT_QR` to a fresh exit token for an active visit.

For the QR camera experiment:

```bash
python generate_test_qr.py
python qr_decode_test.py --distance-cm 10 --brightness 100
python generate_signboard_qr.py --url https://<your-project>.web.app/
```

Record results at 10, 15, and 20 cm and at 50% and 100% phone brightness. A random test QR checks optical decoding only; it is not a parking authorization token.

## 7. Deployment

After emulator integration and tests:

1. Create the real Firebase project in `asia-south1`.
2. Enable Email/Password and Phone authentication.
3. Create Firestore and Hosting.
4. Set the production `GATE_DEVICE_KEY` as a Functions environment variable/secret and update the firmware endpoint to HTTPS.
5. Check Firestore rules and project billing/quotas.
6. Deploy:

```bash
firebase deploy --config firebase.production.json --only functions,firestore:rules,hosting
```

The production Hosting config excludes `sim.html` and `sim.js`, so the development gate simulator is not published. Do not deploy the placeholder Web or Flutter Firebase configuration. Replace it with the actual project configuration first.

## Important implementation boundaries

- The client applications never choose or write a parking slot.
- Only Cloud Functions can write `slots`, `qrTokens`, and `visits`, and update the operational fields on employee/visitor profiles.
- A QR token is random 24-character alphanumeric text, expires after five minutes, and is one-time use.
- If the cloud call fails or the device is offline, the firmware keeps the barrier closed.
- The ESP32 device key is a project-level shared secret. Physical access to the ESP32 may expose it; a production deployment should consider per-device credentials and key rotation.
