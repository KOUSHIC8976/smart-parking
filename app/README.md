# Flutter employee app — local emulator mode

The employee app runs as Flutter Web inside Docker and is served at `http://localhost:8081`.

- Firebase Auth Emulator: `127.0.0.1:9099`
- Firestore Emulator: `127.0.0.1:8080`
- Cloud Functions Emulator: `127.0.0.1:5001`, region `asia-south1`

The app is intentionally hard-wired to local emulators. `firebase_options.dart` contains demo-only local values; do not deploy this configuration to Firebase Cloud.

Registration creates an Auth user and a Firestore profile at `employees/<uid>`. The app logs detailed Auth/Firestore error codes to the browser console and displays the Firebase error message on the registration screen.

## Run

From the repository root:

```powershell
docker compose up --build -d employee-app
```

Open `http://localhost:8081`. For Flutter Web, the host is `127.0.0.1`. If later running a native Android emulator, `EmulatorConfig` uses `10.0.2.2`; for a physical phone set `usePhysicalDeviceHost = true` and update the LAN IP.
