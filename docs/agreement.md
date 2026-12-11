# Shared agreement

All four team members review this document before implementation. Changes to the data model, QR rules, function names, or slot order must be communicated to the whole team.

## Parking slots

There are ten slots: `A1` to `A5` on floor 1 and `B1` to `B5` on floor 2. Allocation order is exactly:

`A1, A2, A3, A4, A5, B1, B2, B3, B4, B5`.

## Firestore collections

| Collection | Document ID | Fields |
|---|---|---|
| `employees` | Firebase Auth user ID | `name`, `employeeId`, `vehicleNumber`, `email`, `status` (`none` or `active`), `slotId` |
| `visitors` | Verified E.164 mobile number | `name`, `mobile`, `status` (`none` or `active`), `slotId`, `deleteAfter` |
| `slots` | Slot name, e.g. `A1` | `status` (`free` or `occupied`), `ownerType`, `ownerId` |
| `qrTokens` | Token text | `type` (`entry` or `exit`), `ownerType`, `ownerId`, `status` (`unused`, `used`, or `expired`), `createdAt`, `expiresAt` |
| `visits` | Auto ID | `ownerType`, `ownerId`, `slotId`, `entryTime`, `exitTime` |
| `settings` | `main` | `qrMinutes = 5`, `retentionDays = 30` |

`ownerType` is `employee` or `visitor`. `ownerId` is the employee UID or visitor's verified E.164 phone number.

## QR contract

- QR content is only a random token of exactly 24 letters/digits.
- It contains no name, mobile number, vehicle number, or slot.
- Validity is five minutes.
- Each token can be used once and only at the matching gate (`entry` or `exit`).

## Function contract

| Function | Type | Caller | Input | Successful response |
|---|---|---|---|---|
| `requestEntry` | Callable | Visitor website / employee app | No client identity fields; identity from Firebase login | `{ok:true, qr:"<token>", expiresAt:"<ISO time>"}` |
| `requestExit` | Callable | Visitor website / employee app | No client identity fields; identity from Firebase login | `{ok:true, qr:"<token>", expiresAt:"<ISO time>"}` |
| `gateScan` | HTTPS POST | ESP32-CAM / gate simulator | Header `X-Device-Key`; body `{gate:"entry"|"exit", qr:"<token>"}` | `{ok:true, open:true, slot:"A3", message:"Welcome/caution"}` |
| `cleanup` | Scheduled (`every 24 hours`, `Asia/Kolkata`) | Cloud Scheduler / Emulator | None | Deletes expired inactive visitors, prunes abandoned post-OTP visitors (`deleteAfter == null`, older than 24 hours), and marks overdue `unused` QR tokens `expired` |

Failure responses use `{ok:false, open:false, message:"<text>"}`. Callable function failures are returned in the same structured shape so clients can show the message.

### Last-slot priority & non-cancellation

- **Employee priority on simultaneous last-slot tie**: When effective free capacity equals `1` (`freeSlots - pendingReservations === 1`), an `employee` request wins over a `visitor` request arriving in the same simultaneous timestamp window (same second).
- **Same-type FCFS**: Competing requests from the same user type (`employee` vs. `employee` or `visitor` vs. `visitor`) follow strict first-come-first-served order.
- **Non-cancellation**: Once a valid unexpired QR token (entry or exit, employee or visitor) has been issued—including one securing the final slot—it is never cancelled or revoked by a later request.

### Daily scheduled cleanup

- Runs every 24 hours (`Asia/Kolkata`) in region `asia-south1`.
- Never deletes a visitor record whose `status === 'active'`.
- Deletes inactive visitor documents whose `deleteAfter <= now`.
- Deletes abandoned post-OTP inactive visitor profiles where `deleteAfter` is `null` and the document is older than 24 hours.
- Marks overdue `unused` `qrTokens` (`expiresAt <= now`) as `status: 'expired'`.

## Exact user-facing messages

- `All parking slots are full`
- `No active parking found`
- `QR expired`
- `QR already used`
- `Invalid QR`
- `Park only in slot <slot>. Parking elsewhere may result in a fine.`

The implementation also returns clear validation/authentication messages for non-contract conditions such as a missing profile, invalid device key, or an already-active reservation.

## Emulator endpoints

| Service | Address |
|---|---|
| Auth | `localhost:9099` |
| Firestore | `localhost:8080` |
| Functions | `localhost:5001` |
| Hosting | `localhost:5000` |
| Emulator UI | `localhost:4000` |

Cloud Functions region: `asia-south1`.

## Security agreement

- A client can read only its own employee/visitor profile.
- Clients cannot directly write slots, QR tokens, visits, or settings.
- The gate device key is never embedded in the visitor website or employee app.
- Visitor mobile numbers are not publicly listable.
