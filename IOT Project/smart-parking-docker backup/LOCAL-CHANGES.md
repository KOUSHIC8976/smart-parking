# Local Docker changes in this revision

This revision consolidates the fixes and local-only decisions made during setup.

## Changes included

1. **Firebase runtime:** retains the working `node:20-trixie-slim` image with OpenJDK 21 and the Firebase CLI.
2. **Functions timestamp compatibility:** imports `Timestamp` from `firebase-admin/firestore` and uses `Timestamp.now()` / `Timestamp.fromMillis()` throughout `cloud/functions/index.js`.
3. **Flutter local-only mode:** `EmulatorConfig.useEmulators` is now a constant `true`; it cannot silently switch to production because of a missing or false Dart define.
4. **Flutter Web emulator addresses:** Web uses `127.0.0.1`; Android emulator uses `10.0.2.2`; the physical-device LAN address can be enabled explicitly.
5. **Local Firebase client options:** replaces `replace-me` settings with demo-only options and keeps the project ID `smart-parking-demo` consistent. These are not production credentials.
6. **Startup diagnostics:** Flutter logs the local Auth, Firestore and Functions emulator addresses before rendering the app.
7. **Employee registration:** creates the Auth user, writes `employees/<uid>`, reads the profile back, displays detailed Firebase error codes, and attempts cleanup if the Firestore profile write fails.
8. **Hosting Emulator:** starts Hosting locally and publishes port 5000, making the visitor page and gate simulator available at the URLs documented in the project.
9. **Browser cache:** Nginx no longer caches Flutter's stable-named JavaScript bundle, preventing stale code from surviving a rebuild.
10. **Local-only documentation:** updates the run instructions, URLs, seed command, persistence notes and troubleshooting steps.

## Local run commands

```powershell
Copy-Item .env.docker.example .env
# Edit .env and set GATE_DEVICE_KEY

docker compose up --build -d
docker compose logs -f firebase

docker compose exec firebase node cloud/functions/scripts/seed.js
```

Applications:

- Employee: `http://localhost:8081`
- Visitor: `http://localhost:5000/`
- Gate simulator: `http://localhost:5000/sim.html`
- Emulator UI: `http://localhost:4000`

## Files intentionally not packaged

- `.env`: local secret; copy your existing one into the revised project rather than sharing it.
- `docker/emulator-data/`: local Auth/Firestore emulator export; copy it separately if you want to retain your existing local test data.
- Firebase debug logs, generated Flutter build output and `node_modules`: generated/runtime files; Docker recreates these.
