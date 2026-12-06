# Cloud work package

The cloud package owns Firebase configuration, Firestore rules and indexes, Cloud Functions, and initial emulator data.

## Install and run

```bash
cd cloud/functions
npm install
cp .env.example .env
# Edit .env and set GATE_DEVICE_KEY
cd ../..
firebase emulators:start --project smart-parking-demo
```

In another terminal:

```bash
cd cloud/functions
npm run seed
```

Functions are deployed in `asia-south1`. The callable functions are `requestEntry` and `requestExit`; the gate endpoint is `gateScan`; the daily scheduled function is `cleanup`.

Do not commit `.env`. Review `firestore.rules` and `firestore.indexes.json` before deploying.
