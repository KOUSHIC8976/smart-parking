# Visitor website and gate simulator

- `index.html` + `style.css` + `app.js`: visitor flow (details, phone OTP, QR, countdown, slot status).
- `firebase-config.js`: public Firebase Web App settings and emulator toggle.
- `sim.html` + `sim.js`: local Entry/Exit gate simulator.

Edit the Firebase Web App configuration in `firebase-config.js`. For local development, keep `useEmulators = true` and match `projectId` with the project used to start the emulator suite.

Serve using Firebase Hosting emulator at `http://localhost:5000/`. Simulator URL: `http://localhost:5000/sim.html`.

The device key is typed into the local simulator at runtime and is never bundled into the visitor website. Do not publish the simulator page as a production public interface.
