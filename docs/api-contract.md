# API contract and state transitions

## Callable functions

Both callable functions identify the owner from Firebase Authentication; clients must not send an owner ID.

### `requestEntry`

1. Requires an authenticated employee or phone-authenticated visitor.
2. Rejects an owner with active parking (`You already have active parking`).
3. Rejects a second still-valid unused entry token for the same owner (`An entry QR is already active. Use it or wait for it to expire.`).
4. Counts free slots and unexpired unused entry tokens (`effectiveFree = freeSlots - pendingReservations`) inside a Firestore transaction serialized via `settings/main` so concurrent requests cannot reserve more entries than available slots.
5. **Last-slot priority & non-cancellation**:
   - When `effectiveFree === 1`, if an employee and a visitor submit requests for the final slot within the same simultaneous tie window (the same 1-second window), the **employee** wins priority over the visitor.
   - If competing requests come from the same user type (`employee` vs. `employee` or `visitor` vs. `visitor`), **first-come-first-served (FCFS)** applies.
   - **Non-cancellation**: Once any valid unexpired QR token (employee or visitor) has secured the last slot, it is **never** cancelled or revoked by any subsequent request.
6. Creates a random 24-character token with `type: entry`, `status: unused`, and a five-minute expiry.
7. Does not assign a slot yet; slot selection occurs at a successful entry gate scan.

Success:

```json
{"ok":true,"qr":"<24-character-token>","expiresAt":"<ISO-8601 timestamp>"}
```

### `requestExit`

1. Requires an authenticated owner with `status: active`.
2. Rejects a second still-valid unused exit token for the same owner (`An exit QR is already active. Use it or wait for it to expire.`).
3. Creates a random 24-character token with `type: exit`, `status: unused`, and a five-minute expiry.

Failure for an inactive owner is exactly `No active parking found`.

## HTTPS function: `gateScan`

Method: `POST`

URL in the emulator:

```text
http://<host>:5001/<project-id>/asia-south1/gateScan
```

Required header:

```text
X-Device-Key: <shared-device-key>
```

Request body:

```json
{"gate":"entry","qr":"<24-character-token>"}
```

or

```json
{"gate":"exit","qr":"<24-character-token>"}
```

### Entry scan transaction

- Validate device key, token shape, token existence, expiry, unused state, and gate type.
- Find the first free slot in fixed order `A1` through `B5`.
- Mark the slot occupied and write `ownerType` / `ownerId`.
- Mark the token used.
- Set the owner's status to `active` and `slotId` to the selected slot (and clear `deleteAfter` to `null` for visitors).
- Create a `visits` record with `entryTime` and `exitTime: null`.
- Return `open: true`, selected slot, and the exact parking caution.

### Exit scan transaction

- Validate the token using the same validation sequence.
- Confirm the owner is active and the owner's slot is occupied by that exact owner.
- Mark the token used, free the slot, and clear its owner fields.
- Set owner status to `none` and `slotId` to null.
- Set the matching visit's `exitTime`.
- For visitors, set `deleteAfter` to now plus `retentionDays`.
- Return `open: true` and `Goodbye`.

## Token state machine

```text
unused --valid matching scan--> used
unused --expiry / cleanup-----> expired
used   -----------------------> terminal
expired ----------------------> terminal
```

Wrong gate, random token, missing token, or malformed token is denied (`Invalid QR`), and a wrong-gate scan leaves the token `unused` for its matching gate. A second scan of a used token returns `QR already used`.

## Concurrency control & last-slot priority

Entry reservation and gate allocation transactions both read and update `settings/main`. This creates a shared transaction conflict point so competing entry requests and scans serialize their capacity decisions. When only one effective slot remains (`freeSlots - pendingReservations === 1`), employee requests take priority over visitor requests arriving in the same simultaneous tie window (1 second), same-type requests resolve strictly first-come-first-served, and once a QR token is issued it is never cancelled. Slot assignment is still performed only by the gate transaction.

## Daily scheduled cleanup (`cleanup`)

A daily scheduled Pub/Sub function (`every 24 hours`, timezone `Asia/Kolkata`, region `asia-south1`):

- **Visitor retention deletion**: Deletes visitor documents whose `deleteAfter` timestamp has passed (`deleteAfter <= now`), with a defensive guard ensuring visitor records with `status === 'active'` are **never** deleted.
- **Abandoned post-OTP visitor cleanup**: Deletes inactive (`status !== 'active'`) visitor profiles where `deleteAfter` is `null` and the profile is older than `24 hours` (using Firestore document `updateTime` / `createTime` or explicit timestamp) so visitors who abandoned the flow after OTP verification without requesting entry do not remain indefinitely.
- **QR token expiration**: Transitions overdue `unused` QR tokens (`expiresAt <= now`) to `status: 'expired'`.
- Batches Firestore operations in chunks of 450 writes per commit.
