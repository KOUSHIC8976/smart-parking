import { firebaseConfig, useEmulators, emulatorPorts } from './firebase-config.js';

const $ = (id) => document.getElementById(id);
const projectId = firebaseConfig.projectId;
const host = window.location.hostname || '127.0.0.1';
const endpoint = useEmulators
  ? `${window.location.protocol}//${host}:${emulatorPorts.functions}/${projectId}/asia-south1/gateScan`
  : `https://asia-south1-${projectId}.cloudfunctions.net/gateScan`;

function addLog(message) {
  const list = $('scan-log');
  if (list.children.length === 1 && list.children[0].textContent === 'No scans yet.') {
    list.replaceChildren();
  }
  const item = document.createElement('li');
  item.textContent = `${new Date().toLocaleTimeString()} — ${message}`;
  list.prepend(item);
}

async function scan(gate) {
  const token = $(`${gate}-token`).value.trim();
  const resultBox = $(`${gate}-result`);
  resultBox.className = 'scan-result';

  if ($('offline-mode').checked) {
    const message = 'OFFLINE — barrier remains closed';
    resultBox.textContent = message;
    resultBox.classList.add('denied');
    addLog(`${gate.toUpperCase()}: ${message}`);
    return;
  }
  if (!/^[A-Za-z0-9]{24}$/.test(token)) {
    resultBox.textContent = 'DENIED\nInvalid QR';
    resultBox.classList.add('denied');
    addLog(`${gate.toUpperCase()}: Invalid QR format`);
    return;
  }
  const key = $('device-key').value.trim();
  if (!key) {
    resultBox.textContent = 'DENIED\nEnter the device key';
    resultBox.classList.add('denied');
    addLog(`${gate.toUpperCase()}: Missing device key`);
    return;
  }

  resultBox.textContent = 'Checking with local parking service…';
  try {
    const response = await fetch(endpoint, {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
        'X-Device-Key': key,
      },
      body: JSON.stringify({ gate, qr: token }),
    });
    const data = await response.json();
    if (data.ok && data.open) {
      resultBox.textContent = `OPEN\n${data.slot ? `Slot: ${data.slot}\n` : ''}${data.message || ''}`;
      resultBox.classList.add('open');
      addLog(`${gate.toUpperCase()}: OPEN ${data.slot || ''} — ${data.message || ''}`);
      $(`${gate}-token`).value = '';
    } else {
      resultBox.textContent = `DENIED\n${data.message || 'Invalid QR'}`;
      resultBox.classList.add('denied');
      addLog(`${gate.toUpperCase()}: DENIED — ${data.message || 'Unknown error'}`);
    }
  } catch (error) {
    console.error(error);
    resultBox.textContent = 'OFFLINE\nCould not reach the local parking service. Barrier remains closed.';
    resultBox.classList.add('denied');
    addLog(`${gate.toUpperCase()}: Network error — ${error.message}`);
  }
}

$('entry-scan').addEventListener('click', () => scan('entry'));
$('exit-scan').addEventListener('click', () => scan('exit'));
$('clear-log').addEventListener('click', () => {
  const item = document.createElement('li');
  item.textContent = 'No scans yet.';
  $('scan-log').replaceChildren(item);
});
