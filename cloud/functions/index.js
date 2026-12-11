'use strict';

const crypto = require('crypto');
const admin = require('firebase-admin');
const functions = require('firebase-functions');
const { Timestamp } = require('firebase-admin/firestore');

admin.initializeApp();
const db = admin.firestore();
const REGION = 'asia-south1';
const SLOT_ORDER = ['A1', 'A2', 'A3', 'A4', 'A5', 'B1', 'B2', 'B3', 'B4', 'B5'];
const DEFAULT_QR_MINUTES = 5;
const DEFAULT_RETENTION_DAYS = 30;
const LAST_SLOT_TIE_WINDOW_MS = 1000;
const ABANDONED_VISITOR_MAX_AGE_MS = 24 * 60 * 60 * 1000;
const CAUTION_TEMPLATE = (slot) =>
  `Park only in slot ${slot}. Parking elsewhere may result in a fine.`;

// Last-slot coordination state:
// - Employee and visitor chains preserve strict FIFO/FCFS among same-type requests.
// - When effective free capacity equals 1, visitors briefly yield for
//   LAST_SLOT_TIE_WINDOW_MS so a simultaneous employee request arriving in the
//   same second wins without ever cancelling an already-issued QR token.
let employeeLastSlotChain = Promise.resolve();
let visitorLastSlotChain = Promise.resolve();
let activeEmployeePriorityCount = 0;
const visitorPriorityWaiters = new Set();

function notifyVisitorWaiters() {
  for (const wake of visitorPriorityWaiters) wake();
  visitorPriorityWaiters.clear();
}

function waitForEmployeeTieWindow(ms) {
  if (ms <= 0) return Promise.resolve();
  return new Promise((resolve) => {
    let settled = false;
    const finish = () => {
      if (settled) return;
      settled = true;
      clearTimeout(timer);
      visitorPriorityWaiters.delete(finish);
      resolve();
    };
    const timer = setTimeout(finish, ms);
    visitorPriorityWaiters.add(finish);
  });
}

async function runSerializedEmployee(fn) {
  activeEmployeePriorityCount += 1;
  const prevTurn = employeeLastSlotChain;
  let releaseTurn;
  employeeLastSlotChain = new Promise((resolve) => { releaseTurn = resolve; });
  try {
    await prevTurn;
    return await fn();
  } finally {
    activeEmployeePriorityCount -= 1;
    releaseTurn();
    notifyVisitorWaiters();
  }
}

async function runSerializedVisitorLastSlot(arrivedAt, fn) {
  const prevTurn = visitorLastSlotChain;
  let releaseTurn;
  visitorLastSlotChain = new Promise((resolve) => { releaseTurn = resolve; });
  try {
    await prevTurn;
    const remainingWait = (arrivedAt + LAST_SLOT_TIE_WINDOW_MS) - Date.now();
    if (remainingWait > 0 && activeEmployeePriorityCount === 0) {
      await waitForEmployeeTieWindow(remainingWait);
    }
    if (activeEmployeePriorityCount > 0) {
      await employeeLastSlotChain;
    }
    return await fn();
  } finally {
    releaseTurn();
  }
}

function failure(message) {
  return { ok: false, open: false, message };
}

function timestampToIso(timestamp) {
  return timestamp.toDate().toISOString();
}

function ownerFromContext(context) {
  if (!context.auth) return null;

  const verifiedPhone = context.auth.token.phone_number;
  if (typeof verifiedPhone === 'string' && verifiedPhone.length > 0) {
    return {
      ownerType: 'visitor',
      ownerId: verifiedPhone,
      ref: db.collection('visitors').doc(verifiedPhone),
    };
  }

  return {
    ownerType: 'employee',
    ownerId: context.auth.uid,
    ref: db.collection('employees').doc(context.auth.uid),
  };
}

function ownerRef(ownerType, ownerId) {
  if (ownerType === 'employee') return db.collection('employees').doc(ownerId);
  if (ownerType === 'visitor') return db.collection('visitors').doc(ownerId);
  return null;
}

function validTokenText(token) {
  return typeof token === 'string' && /^[A-Za-z0-9]{24}$/.test(token);
}

function randomQrToken() {
  // 12 random bytes become exactly 24 hexadecimal letters/digits.
  return crypto.randomBytes(12).toString('hex');
}

function makeQrToken(owner, type, qrMinutes, now) {
  const token = randomQrToken();
  const expiresAt = Timestamp.fromMillis(
    now.toMillis() + qrMinutes * 60 * 1000,
  );
  return {
    ref: db.collection('qrTokens').doc(token),
    token,
    data: {
      type,
      ownerType: owner.ownerType,
      ownerId: owner.ownerId,
      status: 'unused',
      createdAt: now,
      expiresAt,
    },
    expiresAt,
  };
}

async function executeEntryTransaction(owner) {
  const now = Timestamp.now();
  const settingsRef = db.collection('settings').doc('main');

  return db.runTransaction(async (tx) => {
    // This shared settings document serializes capacity reservations. Every
    // entry reservation and gate allocation touches it to avoid overselling
    // the last available parking slot. Already-issued unexpired QR tokens are
    // never cancelled or revoked.
    const [settingsSnap, slotsSnap, tokensSnap, ownerSnap] = await Promise.all([
      tx.get(settingsRef),
      tx.get(db.collection('slots')),
      tx.get(db.collection('qrTokens').where('status', '==', 'unused')),
      tx.get(owner.ref),
    ]);

    if (!ownerSnap.exists) return failure('Profile not found');
    if (ownerSnap.get('status') === 'active') {
      return failure('You already have active parking');
    }

    const settings = settingsSnap.exists ? settingsSnap.data() : {};
    const qrMinutes = Number(settings.qrMinutes) || DEFAULT_QR_MINUTES;
    const retentionDays = Number(settings.retentionDays) || DEFAULT_RETENTION_DAYS;
    const pendingEntryTokens = tokensSnap.docs.filter((doc) => {
      const tokenData = doc.data();
      return tokenData.type === 'entry'
        && tokenData.status === 'unused'
        && tokenData.ownerType === owner.ownerType
        && tokenData.ownerId === owner.ownerId
        && tokenData.expiresAt
        && tokenData.expiresAt.toMillis() > now.toMillis();
    });
    if (pendingEntryTokens.length > 0) {
      return failure('An entry QR is already active. Use it or wait for it to expire.');
    }

    const freeSlots = slotsSnap.docs.filter((doc) => doc.get('status') === 'free').length;
    const pendingReservations = tokensSnap.docs.filter((doc) => {
      const tokenData = doc.data();
      return tokenData.type === 'entry'
        && tokenData.status === 'unused'
        && tokenData.expiresAt
        && tokenData.expiresAt.toMillis() > now.toMillis();
    }).length;
    const effectiveFree = freeSlots - pendingReservations;

    if (effectiveFree <= 0) {
      return failure('All parking slots are full');
    }

    const qr = makeQrToken(owner, 'entry', qrMinutes, now);
    tx.create(qr.ref, qr.data);
    if (owner.ownerType === 'visitor') {
      // Keep an uncompleted visitor request eligible for the retention cleanup,
      // but a successful entry scan clears this temporary deadline.
      tx.update(owner.ref, {
        deleteAfter: Timestamp.fromMillis(
          now.toMillis() + retentionDays * 24 * 60 * 60 * 1000,
        ),
      });
    }
    const settingsUpdate = {
      qrMinutes,
      retentionDays,
      lastReservationAt: now,
    };
    if (owner.ownerType === 'employee' && effectiveFree === 1) {
      settingsUpdate.lastEmployeePriorityAt = now;
    }
    tx.set(settingsRef, settingsUpdate, { merge: true });

    return {
      ok: true,
      qr: qr.token,
      expiresAt: timestampToIso(qr.expiresAt),
    };
  });
}

async function inspectVisitorPrecheck(owner) {
  const now = Timestamp.now();
  const [slotsSnap, tokensSnap, ownerSnap] = await Promise.all([
    db.collection('slots').get(),
    db.collection('qrTokens').where('status', '==', 'unused').get(),
    owner.ref.get(),
  ]);

  if (!ownerSnap.exists) return { immediateFailure: failure('Profile not found') };
  if (ownerSnap.get('status') === 'active') {
    return { immediateFailure: failure('You already have active parking') };
  }

  const hasPendingOwn = tokensSnap.docs.some((doc) => {
    const tokenData = doc.data();
    return tokenData.type === 'entry'
      && tokenData.status === 'unused'
      && tokenData.ownerType === owner.ownerType
      && tokenData.ownerId === owner.ownerId
      && tokenData.expiresAt
      && tokenData.expiresAt.toMillis() > now.toMillis();
  });
  if (hasPendingOwn) {
    return {
      immediateFailure: failure(
        'An entry QR is already active. Use it or wait for it to expire.',
      ),
    };
  }

  const freeSlots = slotsSnap.docs.filter((doc) => doc.get('status') === 'free').length;
  const pendingReservations = tokensSnap.docs.filter((doc) => {
    const tokenData = doc.data();
    return tokenData.type === 'entry'
      && tokenData.status === 'unused'
      && tokenData.expiresAt
      && tokenData.expiresAt.toMillis() > now.toMillis();
  }).length;
  const effectiveFree = freeSlots - pendingReservations;
  if (effectiveFree <= 0) {
    return { immediateFailure: failure('All parking slots are full') };
  }
  return { effectiveFree };
}

async function createEntryToken(data, context) {
  const owner = ownerFromContext(context);
  if (!owner) return failure('Authentication required');

  const arrivedAt = Date.now();
  try {
    if (owner.ownerType === 'employee') {
      // Employees never yield to visitors on the final slot, and concurrent
      // employee requests serialize in arrival order (FCFS).
      return await runSerializedEmployee(() => executeEntryTransaction(owner));
    }

    // Fast precheck for visitors: fail immediately on invalid/full/duplicate
    // states, and only enter the last-slot tie-break window when effectiveFree === 1.
    const precheck = await inspectVisitorPrecheck(owner);
    if (precheck.immediateFailure) return precheck.immediateFailure;

    if (precheck.effectiveFree === 1) {
      return await runSerializedVisitorLastSlot(
        arrivedAt,
        () => executeEntryTransaction(owner),
      );
    }

    return await executeEntryTransaction(owner);
  } catch (error) {
    console.error('requestEntry failed:', error);
    return failure('Unable to request entry. Please try again.');
  }
}

async function createExitToken(data, context) {
  const owner = ownerFromContext(context);
  if (!owner) return failure('Authentication required');

  const now = Timestamp.now();
  const settingsRef = db.collection('settings').doc('main');

  try {
    return await db.runTransaction(async (tx) => {
      const [settingsSnap, ownerSnap] = await Promise.all([
        tx.get(settingsRef),
        tx.get(owner.ref),
      ]);

      if (!ownerSnap.exists || ownerSnap.get('status') !== 'active') {
        return failure('No active parking found');
      }

      const settings = settingsSnap.exists ? settingsSnap.data() : {};
      const qrMinutes = Number(settings.qrMinutes) || DEFAULT_QR_MINUTES;
      const pendingExitSnap = await tx.get(
        db.collection('qrTokens').where('status', '==', 'unused'),
      );
      const hasPendingExit = pendingExitSnap.docs.some((doc) => {
        const token = doc.data();
        return token.type === 'exit'
          && token.status === 'unused'
          && token.ownerType === owner.ownerType
          && token.ownerId === owner.ownerId
          && token.expiresAt
          && token.expiresAt.toMillis() > now.toMillis();
      });
      if (hasPendingExit) {
        return failure('An exit QR is already active. Use it or wait for it to expire.');
      }
      const qr = makeQrToken(owner, 'exit', qrMinutes, now);

      tx.create(qr.ref, qr.data);
      tx.set(settingsRef, {
        qrMinutes,
        retentionDays: Number(settings.retentionDays) || DEFAULT_RETENTION_DAYS,
        lastReservationAt: now,
      }, { merge: true });

      return {
        ok: true,
        qr: qr.token,
        expiresAt: timestampToIso(qr.expiresAt),
      };
    });
  } catch (error) {
    console.error('requestExit failed:', error);
    return failure('Unable to request exit. Please try again.');
  }
}

exports.requestEntry = functions.region(REGION).https.onCall(createEntryToken);
exports.requestExit = functions.region(REGION).https.onCall(createExitToken);

function deviceKeyMatches(candidate, expected) {
  if (!candidate || !expected) return false;
  const left = Buffer.from(String(candidate));
  const right = Buffer.from(String(expected));
  return left.length === right.length && crypto.timingSafeEqual(left, right);
}

async function processGateScan(gate, tokenText) {
  const now = Timestamp.now();
  const settingsRef = db.collection('settings').doc('main');
  const tokenRef = db.collection('qrTokens').doc(tokenText);

  return db.runTransaction(async (tx) => {
    const [settingsSnap, tokenSnap] = await Promise.all([
      tx.get(settingsRef),
      tx.get(tokenRef),
    ]);

    if (!tokenSnap.exists) return failure('Invalid QR');
    const token = tokenSnap.data();

    if (token.status === 'used') return failure('QR already used');
    if (token.status === 'expired' || !token.expiresAt
      || token.expiresAt.toMillis() <= now.toMillis()) {
      return failure('QR expired');
    }
    if (token.status !== 'unused' || token.type !== gate) {
      return failure('Invalid QR');
    }

    const ref = ownerRef(token.ownerType, token.ownerId);
    if (!ref) return failure('Invalid QR');
    const ownerSnap = await tx.get(ref);
    if (!ownerSnap.exists) return failure('Invalid QR');

    const settings = settingsSnap.exists ? settingsSnap.data() : {};
    const retentionDays = Number(settings.retentionDays) || DEFAULT_RETENTION_DAYS;

    if (gate === 'entry') {
      if (ownerSnap.get('status') === 'active') {
        return failure('You already have active parking');
      }

      const slotsSnap = await tx.get(db.collection('slots'));
      const slotDocsById = new Map(slotsSnap.docs.map((doc) => [doc.id, doc]));
      let selectedSlot = null;
      for (const slotId of SLOT_ORDER) {
        const slotDoc = slotDocsById.get(slotId);
        if (slotDoc && slotDoc.get('status') === 'free') {
          selectedSlot = slotDoc;
          break;
        }
      }
      if (!selectedSlot) return failure('All parking slots are full');

      const visitRef = db.collection('visits').doc();
      const slotId = selectedSlot.id;
      tx.update(tokenRef, { status: 'used' });
      tx.update(selectedSlot.ref, {
        status: 'occupied',
        ownerType: token.ownerType,
        ownerId: token.ownerId,
      });
      const ownerUpdate = { status: 'active', slotId };
      if (token.ownerType === 'visitor') ownerUpdate.deleteAfter = null;
      tx.update(ref, ownerUpdate);
      tx.create(visitRef, {
        ownerType: token.ownerType,
        ownerId: token.ownerId,
        slotId,
        entryTime: now,
        exitTime: null,
      });
      tx.set(settingsRef, {
        qrMinutes: Number(settings.qrMinutes) || DEFAULT_QR_MINUTES,
        retentionDays,
        lastGateScanAt: now,
      }, { merge: true });

      return {
        ok: true,
        open: true,
        slot: slotId,
        message: CAUTION_TEMPLATE(slotId),
      };
    }

    if (gate === 'exit') {
      if (ownerSnap.get('status') !== 'active') {
        return failure('No active parking found');
      }
      const slotId = ownerSnap.get('slotId');
      if (typeof slotId !== 'string' || !SLOT_ORDER.includes(slotId)) {
        return failure('No active parking found');
      }

      const slotRef = db.collection('slots').doc(slotId);
      const openVisitsQuery = db.collection('visits')
        .where('ownerType', '==', token.ownerType)
        .where('ownerId', '==', token.ownerId)
        .where('exitTime', '==', null)
        .limit(1);
      const [slotSnap, visitsSnap] = await Promise.all([
        tx.get(slotRef),
        tx.get(openVisitsQuery),
      ]);
      if (!slotSnap.exists || slotSnap.get('status') !== 'occupied'
        || slotSnap.get('ownerType') !== token.ownerType
        || slotSnap.get('ownerId') !== token.ownerId) {
        return failure('No active parking found');
      }

      tx.update(tokenRef, { status: 'used' });
      tx.update(slotRef, {
        status: 'free',
        ownerType: null,
        ownerId: null,
      });
      const ownerUpdate = { status: 'none', slotId: null };
      if (token.ownerType === 'visitor') {
        ownerUpdate.deleteAfter = Timestamp.fromMillis(
          now.toMillis() + retentionDays * 24 * 60 * 60 * 1000,
        );
      }
      tx.update(ref, ownerUpdate);
      if (!visitsSnap.empty) {
        tx.update(visitsSnap.docs[0].ref, { exitTime: now });
      }
      tx.set(settingsRef, {
        qrMinutes: Number(settings.qrMinutes) || DEFAULT_QR_MINUTES,
        retentionDays,
        lastGateScanAt: now,
      }, { merge: true });

      return { ok: true, open: true, slot: slotId, message: 'Goodbye' };
    }

    return failure('Invalid gate');
  });
}

exports.gateScan = functions.region(REGION).https.onRequest(async (req, res) => {
  res.set('Cache-Control', 'no-store');
  res.set('Access-Control-Allow-Origin', '*');
  res.set('Access-Control-Allow-Methods', 'POST, OPTIONS');
  res.set('Access-Control-Allow-Headers', 'Content-Type, X-Device-Key');
  if (req.method === 'OPTIONS') {
    res.set('Access-Control-Allow-Origin', '*');
    res.set('Access-Control-Allow-Methods', 'POST, OPTIONS');
    res.set('Access-Control-Allow-Headers', 'Content-Type, X-Device-Key');
    return res.status(204).send('');
  }
  if (req.method !== 'POST') {
    return res.status(405).json(failure('Method not allowed'));
  }

  const expectedKey = process.env.GATE_DEVICE_KEY || '';
  const suppliedKey = req.get('X-Device-Key');
  if (!deviceKeyMatches(suppliedKey, expectedKey)) {
    return res.status(401).json(failure('Invalid device key'));
  }

  const body = req.body || {};
  const gate = body.gate;
  const qr = body.qr;
  if (!['entry', 'exit'].includes(gate) || !validTokenText(qr)) {
    return res.status(400).json(failure('Invalid QR'));
  }

  try {
    const result = await processGateScan(gate, qr);
    return res.status(200).json(result);
  } catch (error) {
    console.error('gateScan failed:', error);
    return res.status(500).json(failure('Gate service unavailable'));
  }
});

async function runCleanupNow() {
  const now = Timestamp.now();
  const [visitorsSnap, tokensSnap] = await Promise.all([
    db.collection('visitors').get(),
    db.collection('qrTokens').get(),
  ]);

  const operations = [];
  for (const visitorDoc of visitorsSnap.docs) {
    // Defensive guard: never delete a visitor with an active parking session.
    if (visitorDoc.get('status') === 'active') continue;

    const deleteAfter = visitorDoc.get('deleteAfter');
    if (deleteAfter && typeof deleteAfter.toMillis === 'function') {
      if (deleteAfter.toMillis() <= now.toMillis()) {
        operations.push({ type: 'delete', ref: visitorDoc.ref });
      }
      continue;
    }

    // Clean up abandoned post-OTP visitor profiles where deleteAfter is null
    // and the inactive profile is older than 24 hours.
    const explicitCreatedAt = visitorDoc.get('createdAt');
    const referenceTime = (explicitCreatedAt && typeof explicitCreatedAt.toMillis === 'function')
      ? explicitCreatedAt
      : (visitorDoc.updateTime || visitorDoc.createTime);
    if (referenceTime && now.toMillis() - referenceTime.toMillis() >= ABANDONED_VISITOR_MAX_AGE_MS) {
      operations.push({ type: 'delete', ref: visitorDoc.ref });
    }
  }
  for (const tokenDoc of tokensSnap.docs) {
    const token = tokenDoc.data();
    if (token.status === 'unused' && token.expiresAt
      && token.expiresAt.toMillis() <= now.toMillis()) {
      operations.push({ type: 'expire', ref: tokenDoc.ref });
    }
  }

  let processed = 0;
  for (let i = 0; i < operations.length; i += 450) {
    const batch = db.batch();
    for (const operation of operations.slice(i, i + 450)) {
      if (operation.type === 'delete') batch.delete(operation.ref);
      else batch.update(operation.ref, { status: 'expired' });
    }
    await batch.commit();
    processed += Math.min(450, operations.length - i);
  }
  console.log(`cleanup completed: ${processed} records processed`);
  return { processed };
}

exports.cleanup = functions.region(REGION).pubsub
  .schedule('every 24 hours')
  .timeZone('Asia/Kolkata')
  .onRun(async () => {
    await runCleanupNow();
    return null;
  });
