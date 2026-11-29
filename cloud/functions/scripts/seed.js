'use strict';

const admin = require('firebase-admin');

process.env.GCLOUD_PROJECT = process.env.GCLOUD_PROJECT || 'smart-parking-demo';
process.env.FIRESTORE_EMULATOR_HOST = process.env.FIRESTORE_EMULATOR_HOST || '127.0.0.1:8080';

admin.initializeApp({ projectId: process.env.GCLOUD_PROJECT });
const db = admin.firestore();
const SLOT_ORDER = ['A1', 'A2', 'A3', 'A4', 'A5', 'B1', 'B2', 'B3', 'B4', 'B5'];

async function seed() {
  const batch = db.batch();
  batch.set(db.collection('settings').doc('main'), {
    qrMinutes: 5,
    retentionDays: 30,
  }, { merge: true });

  for (const slotId of SLOT_ORDER) {
    batch.set(db.collection('slots').doc(slotId), {
      status: 'free',
      ownerType: null,
      ownerId: null,
    }, { merge: true });
  }

  await batch.commit();
  console.log('Seeded settings/main and slots A1 to B5 in the Firestore emulator.');
  console.log(`Project: ${process.env.GCLOUD_PROJECT}`);
}

seed()
  .then(() => process.exit(0))
  .catch((error) => {
    console.error(error);
    process.exit(1);
  });
