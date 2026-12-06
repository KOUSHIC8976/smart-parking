# Demo script

## Before the demo

1. Start Firebase emulators and confirm Auth, Firestore, Functions, Hosting, and Emulator UI are healthy.
2. Run the seed script and confirm ten free slots (`A1`–`B5`) exist.
3. Start the visitor page and gate simulator. Open the employee app on an Android emulator or test phone.
4. Keep the ESP32 disconnected for the software-first demo, or power it with the bench setup after the pins are verified.
5. Make sure the gate device key is configured only in the local simulator / firmware.

## Visitor entry flow

1. Open the visitor page and choose **Request entry**.
2. Enter a name and 10-digit Indian mobile number.
3. Complete phone OTP using the emulator code.
4. Show the generated entry QR and five-minute countdown.
5. Copy the token into the Entry panel on `sim.html` and scan it.
6. Show `OPEN`, the nearest free slot, and the caution message on the simulator.
7. Return to the visitor page and show the live assigned slot.

## Visitor exit flow

1. Choose **Request exit** and verify the same mobile number.
2. Show the exit QR.
3. Scan it in the Exit panel.
4. Show the gate opening response and the slot returning to `free` in Firestore.

## Employee flow

1. Register an employee with employee ID, name, vehicle number, email, and password.
2. Log in and show the profile.
3. Request entry, scan the token at the Entry panel, and show the slot update in the app.
4. Request exit, scan it at the Exit panel, and show the app returning to no-active-parking state.

## Negative tests

- Scan a random 24-character token: `Invalid QR`.
- Scan a token at the wrong gate: `Invalid QR`.
- Scan the same token twice: `QR already used`.
- Wait more than five minutes before scanning: `QR expired`.
- Enter a wrong device key: request rejected.
- Enable Offline mode in the simulator: it must display Offline and never send a cloud request.

## Final explanation

Explain that the website, app, cloud functions, and gate firmware share one API contract. Slot allocation and token validation happen inside Firestore transactions, not in client code. The hardware can be connected later because the QR scan and cloud decision have already been tested with the simulator.
