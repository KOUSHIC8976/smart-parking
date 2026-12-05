# Firebase backend — local Emulator Suite

This package contains Firestore rules, indexes, Cloud Functions and the initial seed script. For this project, Firebase runs locally inside Docker; no Firebase Cloud deployment or billing plan is required.

## Local containers

The root `docker-compose.yml` starts Auth, Firestore, Functions and Hosting emulators. The Functions region is `asia-south1`.

## Seed the local Firestore emulator

After the Firebase container is ready, run from the repository root:

```powershell
docker compose exec firebase node cloud/functions/scripts/seed.js
```

This creates `settings/main` with `qrMinutes: 5` and `retentionDays: 30`, plus ten free slots from A1 through B5.

## Functions contract

- `requestEntry`: callable function; creates a five-minute entry QR token.
- `requestExit`: callable function; creates a five-minute exit QR token for an active parking session.
- `gateScan`: HTTPS function; validates the device key and QR, then allocates/releases a slot.
- `cleanup`: scheduled function; removes eligible visitor records and expires old QR tokens when the scheduler emulator is available.

The Functions source imports Firestore `Timestamp` from `firebase-admin/firestore` to use `Timestamp.now()` and `Timestamp.fromMillis()` consistently with the installed Admin SDK.
