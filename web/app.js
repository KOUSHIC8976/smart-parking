import { initializeApp } from 'https://www.gstatic.com/firebasejs/10.12.5/firebase-app.js';
import {
  getAuth,
  connectAuthEmulator,
  RecaptchaVerifier,
  signInWithPhoneNumber,
  onAuthStateChanged,
  signOut,
} from 'https://www.gstatic.com/firebasejs/10.12.5/firebase-auth.js';
import {
  getFirestore,
  connectFirestoreEmulator,
  doc,
  setDoc,
  getDoc,
  onSnapshot,
} from 'https://www.gstatic.com/firebasejs/10.12.5/firebase-firestore.js';
import {
  getFunctions,
  connectFunctionsEmulator,
  httpsCallable,
} from 'https://www.gstatic.com/firebasejs/10.12.5/firebase-functions.js';
import QRCode from 'https://cdn.jsdelivr.net/npm/qrcode@1.5.3/+esm';
import { firebaseConfig, useEmulators, emulatorPorts } from './firebase-config.js';

const app = initializeApp(firebaseConfig);
const auth = getAuth(app);
const db = getFirestore(app);
const functions = getFunctions(app, 'asia-south1');

if (useEmulators) {
  const host = window.location.hostname || '127.0.0.1';
  connectAuthEmulator(auth, `http://${host}:${emulatorPorts.auth}`, { disableWarnings: true });
  connectFirestoreEmulator(db, host, emulatorPorts.firestore);
  connectFunctionsEmulator(functions, host, emulatorPorts.functions);
}

const requestEntry = httpsCallable(functions, 'requestEntry');
const requestExit = httpsCallable(functions, 'requestExit');
const screens = ['home-screen', 'details-screen', 'otp-screen', 'qr-screen', 'message-screen'];
const $ = (id) => document.getElementById(id);
const PENDING_QR_KEY = 'smartParkingPendingQr';

function clearPendingQr() {
  sessionStorage.removeItem(PENDING_QR_KEY);
}

function setQrFrameVisible(visible) {
  const frame = document.querySelector('.qr-frame');
  if (frame) frame.classList.toggle('hidden', !visible);
  $('visitor-qr').classList.toggle('hidden', !visible);
}

let selectedAction = 'entry';
let pendingPhone = '';
let visitorName = '';
let confirmation = null;
let recaptchaVerifier = null;
let currentUser = null;
let visitorUnsubscribe = null;
let countdownHandle = null;
let resendHandle = null;

function showScreen(id) {
  for (const screenId of screens) $(screenId).classList.toggle('hidden', screenId !== id);
}

function setError(id, message = '') { $(id).textContent = message; }

function disposeRecaptcha() {
  if (recaptchaVerifier) {
    recaptchaVerifier.clear();
    recaptchaVerifier = null;
  }
  $('recaptcha-container').replaceChildren();
}

function clearTimers() {
  if (countdownHandle) clearInterval(countdownHandle);
  if (resendHandle) clearInterval(resendHandle);
  countdownHandle = null;
  resendHandle = null;
}

function showMessage(title, message) {
  $('message-title').textContent = title;
  $('message-text').textContent = message;
  showScreen('message-screen');
}

function beginResendCooldown(seconds = 30) {
  const button = $('resend-otp');
  let remaining = seconds;
  button.disabled = true;
  button.textContent = `Resend OTP (${remaining}s)`;
  if (resendHandle) clearInterval(resendHandle);
  resendHandle = setInterval(() => {
    remaining -= 1;
    if (remaining <= 0) {
      clearInterval(resendHandle);
      resendHandle = null;
      button.disabled = false;
      button.textContent = 'Resend OTP';
    } else {
      button.textContent = `Resend OTP (${remaining}s)`;
    }
  }, 1000);
}

function createRecaptcha() {
  disposeRecaptcha();
  recaptchaVerifier = new RecaptchaVerifier(auth, 'recaptcha-container', {
    size: 'invisible',
    callback: () => {},
    'expired-callback': () => setError('otp-error', 'Verification expired. Please resend the OTP.'),
  });
}

async function sendOtp() {
  setError('otp-error');
  try {
    createRecaptcha();
    confirmation = await signInWithPhoneNumber(auth, pendingPhone, recaptchaVerifier);
    $('otp-phone-label').textContent = pendingPhone;
    $('otp-code').value = '';
    showScreen('otp-screen');
    beginResendCooldown(30);
  } catch (error) {
    console.error(error);
    setError('details-error', error.message || 'Could not send OTP. Check the emulator and try again.');
    disposeRecaptcha();
    showScreen('details-screen');
  }
}

async function saveVisitorProfile(user) {
  const mobile = user.phoneNumber;
  if (!mobile || mobile !== pendingPhone) {
    throw new Error('The verified phone number did not match the entered number.');
  }
  const profileRef = doc(db, 'visitors', mobile);
  const existingProfile = await getDoc(profileRef);
  if (existingProfile.exists()) {
    // Parking state and deleteAfter are server-managed. Existing visitors may
    // only refresh their display name through the client.
    await setDoc(profileRef, { name: visitorName }, { merge: true });
  } else {
    await setDoc(profileRef, {
      name: visitorName,
      mobile,
      status: 'none',
      slotId: null,
      deleteAfter: null,
    });
  }
}

function startVisitorListener(user) {
  if (visitorUnsubscribe) visitorUnsubscribe();
  visitorUnsubscribe = onSnapshot(doc(db, 'visitors', user.phoneNumber), (snapshot) => {
    if (!snapshot.exists()) return;
    const visitor = snapshot.data();
    if (selectedAction === 'entry' && visitor.status === 'active' && visitor.slotId) {
      clearTimers();
      clearPendingQr();
      $('qr-title').textContent = 'Parking assigned';
      $('qr-instructions').textContent = `Your slot is ${visitor.slotId}.`;
      setQrFrameVisible(false);
      $('countdown').classList.add('hidden');
      $('countdown').previousElementSibling?.classList.add('hidden');
      $('qr-status').textContent = `Your slot: ${visitor.slotId}`;
      $('caution').textContent = `Park only in slot ${visitor.slotId}. Parking elsewhere may result in a fine.`;
      $('new-qr').classList.add('hidden');
      $('home-from-qr').classList.remove('hidden');
      showScreen('qr-screen');
    } else if (visitor.status === 'none' && selectedAction === 'exit'
      && !$('qr-screen').classList.contains('hidden')) {
      clearTimers();
      clearPendingQr();
      showMessage('Goodbye', 'Your parking session has ended.');
    }
  }, (error) => console.error('Visitor listener error:', error));
}

async function requestParkingQr(action) {
  const method = action === 'entry' ? requestEntry : requestExit;
  const response = await method();
  const result = response.data || {};
  if (!result.ok) {
    showMessage('Request not completed', result.message || 'Please try again.');
    return;
  }
  selectedAction = action;
  sessionStorage.setItem(PENDING_QR_KEY, JSON.stringify({
    token: result.qr,
    expiresAt: result.expiresAt,
    action,
    phone: currentUser?.phoneNumber || pendingPhone,
  }));
  $('qr-title').textContent = action === 'entry' ? 'Entry QR code' : 'Exit QR code';
  $('qr-instructions').textContent = 'Show this QR code at the matching gate.';
  $('qr-status').textContent = '';
  setQrFrameVisible(true);
  $('visitor-qr').classList.remove('expired');
  $('countdown').classList.remove('hidden');
  $('countdown').previousElementSibling?.classList.remove('hidden');
  $('new-qr').classList.add('hidden');
  $('home-from-qr').classList.add('hidden');
  $('caution').textContent = 'Park only in your allotted slot. Parking elsewhere may result in a fine.';
  $('visitor-qr').style.opacity = '1';
  await QRCode.toCanvas($('visitor-qr'), result.qr, {
    width: 250,
    margin: 1,
    errorCorrectionLevel: 'L',
    color: { dark: '#102a43', light: '#ffffff' },
  });
  showScreen('qr-screen');
  runCountdown(result.expiresAt);
}

function runCountdown(expiresAt) {
  clearTimers();
  const expiry = new Date(expiresAt).getTime();
  const update = () => {
    const remaining = Math.max(0, Math.floor((expiry - Date.now()) / 1000));
    const minutes = String(Math.floor(remaining / 60)).padStart(2, '0');
    const seconds = String(remaining % 60).padStart(2, '0');
    $('countdown').textContent = `${minutes}:${seconds}`;
    if (remaining <= 0) {
      clearTimers();
      $('visitor-qr').classList.add('expired');
      $('visitor-qr').style.opacity = '0.25';
      $('qr-status').textContent = 'QR expired';
      $('new-qr').classList.remove('hidden');
      clearPendingQr();
    }
  };
  update();
  countdownHandle = setInterval(update, 1000);
}

$('entry-button').addEventListener('click', () => {
  selectedAction = 'entry';
  clearPendingQr();
  $('visitor-name').value = '';
  $('visitor-mobile').value = '';
  setError('details-error');
  showScreen('details-screen');
});
$('exit-button').addEventListener('click', () => {
  selectedAction = 'exit';
  clearPendingQr();
  $('visitor-name').value = '';
  $('visitor-mobile').value = '';
  setError('details-error');
  showScreen('details-screen');
});

document.querySelectorAll('[data-back]').forEach((button) => {
  button.addEventListener('click', () => showScreen(button.dataset.back));
});

$('details-form').addEventListener('submit', async (event) => {
  event.preventDefault();
  setError('details-error');
  visitorName = $('visitor-name').value.trim();
  const mobile = $('visitor-mobile').value.replace(/\D/g, '');
  if (visitorName.length < 2) {
    setError('details-error', 'Enter a valid name.');
    return;
  }
  if (!/^\d{10}$/.test(mobile)) {
    setError('details-error', 'Enter a valid 10-digit Indian mobile number.');
    return;
  }
  pendingPhone = `+91${mobile}`;
  await sendOtp();
});

$('otp-form').addEventListener('submit', async (event) => {
  event.preventDefault();
  setError('otp-error');
  const code = $('otp-code').value.trim();
  if (!/^\d{6}$/.test(code)) {
    setError('otp-error', 'Enter the six-digit OTP.');
    return;
  }
  try {
    const credential = await confirmation.confirm(code);
    currentUser = credential.user;
    await saveVisitorProfile(currentUser);
    startVisitorListener(currentUser);
    disposeRecaptcha();
    clearTimers();
    await requestParkingQr(selectedAction);
  } catch (error) {
    console.error(error);
    setError('otp-error', error.message || 'OTP verification failed.');
  }
});

$('resend-otp').addEventListener('click', sendOtp);
$('new-qr').addEventListener('click', async () => {
  try {
    await requestParkingQr(selectedAction);
  } catch (error) {
    console.error(error);
    showMessage('Request not completed', error.message || 'Please try again.');
  }
});
$('home-from-qr').addEventListener('click', () => {
  clearTimers();
  clearPendingQr();
  if (visitorUnsubscribe) visitorUnsubscribe();
  showScreen('home-screen');
});
$('message-home').addEventListener('click', async () => {
  clearTimers();
  if (visitorUnsubscribe) visitorUnsubscribe();
  if (currentUser) await signOut(auth);
  currentUser = null;
  clearPendingQr();
  showScreen('home-screen');
});

onAuthStateChanged(auth, async (user) => {
  currentUser = user;
  if (!user) return;
  const saved = sessionStorage.getItem(PENDING_QR_KEY);
  let pending = null;
  if (saved) {
    try {
      const parsed = JSON.parse(saved);
      if (parsed && parsed.phone && parsed.phone === user.phoneNumber) {
        pending = parsed;
        selectedAction = pending.action === 'exit' ? 'exit' : 'entry';
      } else {
        // Scope pending QR strictly to the signed-in visitor's phone number.
        clearPendingQr();
      }
    } catch (error) {
      console.warn('Could not parse pending QR session:', error);
      clearPendingQr();
    }
  }
  startVisitorListener(user);
  if (!pending) return;
  try {
    if (new Date(pending.expiresAt).getTime() > Date.now()) {
      $('qr-title').textContent = selectedAction === 'entry' ? 'Entry QR code' : 'Exit QR code';
      $('qr-instructions').textContent = 'Show this QR code at the matching gate.';
      $('qr-status').textContent = '';
      setQrFrameVisible(true);
      $('visitor-qr').classList.remove('expired');
      $('visitor-qr').style.opacity = '1';
      $('countdown').classList.remove('hidden');
      $('countdown').previousElementSibling?.classList.remove('hidden');
      $('new-qr').classList.add('hidden');
      $('home-from-qr').classList.add('hidden');
      await QRCode.toCanvas($('visitor-qr'), pending.token, {
        width: 250, margin: 1, errorCorrectionLevel: 'L',
      });
      showScreen('qr-screen');
      runCountdown(pending.expiresAt);
    } else {
      clearPendingQr();
    }
  } catch (error) {
    console.warn('Could not restore pending QR:', error);
    clearPendingQr();
  }
});
