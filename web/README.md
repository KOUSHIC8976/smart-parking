# Visitor website and gate simulator — local emulator mode

- `index.html`, `style.css`, `app.js`: visitor details, phone verification, QR, countdown and slot status.
- `firebase-config.js`: local-only demo Firebase options and emulator ports.
- `sim.html`, `sim.js`: local Entry/Exit gate simulator.

The visitor page and simulator are served by the Firebase Hosting Emulator:

- Visitor page: `http://localhost:5000/`
- Gate simulator: `http://localhost:5000/sim.html`

The site connects to local Auth, Firestore and Functions emulators on ports 9099, 8080 and 5001. The simulator asks for the local `GATE_DEVICE_KEY` at runtime; the key is not bundled into browser JavaScript.

The Firebase Web SDK and QR-code library are currently loaded from public CDNs. These are frontend library downloads; visitor authentication, data and parking operations use the local emulators.
