# API contract and state transitions

## Callable functions

Both callable functions identify the owner from Firebase Authentication; clients must not send an owner ID.

### `requestEntry`

1. Requires an authenticated employee or phone-authenticated visitor.
2. Rejects an owner with active parking.
3. Rejects a second still-valid unused entry token for the same owner.
4. Counts free slots and unexpired unused entry tokens so concurrent requests cannot reserve more entries than available slots.
5. Creates a random 24-character token with `type: entry`, `status: unused`, and a five-minute expiry.
6. Does not assign a slot yet; slot selection occurs at a successful entry gate scan.

Success:

```json
{"ok":true,"qr":"<24-character-token>","expiresAt":"<ISO-8601 timestamp>"}
```

### `requestExit`

1. Requires an authenticated owner with `status: active`.
2. Rejects a second still-valid unused exit token for the same owner.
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
- Set the owner's status to `active` and `slotId` to the selected slot.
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

Wrong gate, random token, missing token, or malformed token is denied. A second scan of a used token returns `QR already used`.

## Concurrency control

Entry reservation and gate allocation transactions both read and update `settings/main`. This creates a shared transaction conflict point so competing entry requests and scans serialize their capacity decisions. Slot assignment is still performed only by the gate transaction.

## Cleanup

A daily scheduled function:

- Deletes visitor documents whose `deleteAfter` timestamp has passed.
- Changes old unused QR tokens to `expired`.

For emulator-only testing, call cleanup manually through the Functions emulator or test the state transitions by setting timestamps in the emulator.
