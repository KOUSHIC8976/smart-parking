# Integration test matrix

Run against a clean Firebase Emulator Suite database after `npm run seed`. The Python `tests/run_tests.py` script automates all 12 integration test cases directly against the local Auth (`9099`), Firestore (`8080`), and Functions (`5001`) emulators.

| # | Scenario | Steps | Expected result |
|---:|---|---|---|
| 1 | Entry with free slots | Request an entry QR, scan it at Entry | QR is accepted; nearest free slot (`A1`) is assigned; owner status becomes `active` |
| 2 | All slots taken | Fill all ten slots, then request one more entry | Exact message: `All parking slots are full` |
| 3 | Competing last-slot requests | Occupy nine slots; test non-cancellation of held QR, same-type FCFS, and simultaneous employee vs. visitor tie priority | Only one request secures the last slot; employee wins exact simultaneous tie over visitor; same-type requests follow FCFS; once a valid QR secures the last slot, it is never cancelled; winner receives `B5` when scanned |
| 4 | Expired QR | Create/backdate an entry QR beyond five minutes, then scan | Exact message: `QR expired` |
| 5 | Reused QR | Scan a valid token successfully, then scan it again | Second scan returns `QR already used` |
| 6 | Random / malformed token | Scan a malformed token and a random 24-character token that was never issued | Exact message: `Invalid QR` (HTTP 400 for malformed, HTTP 200 with `ok: false` for unknown) |
| 7 | Wrong gate | Scan an entry token at Exit, and an exit token at Entry | Exact message: `Invalid QR`; token remains `unused` for its correct gate |
| 8 | Exit without an active visit | Request exit while the owner is not active | Callable rejects with `No active parking found` |
| 9 | Exit frees slot | Complete entry, request exit, and scan exit token | Slot becomes `free`; owner status returns to `none`; visit receives `exitTime`; visitor receives `deleteAfter` |
| 10 | Slot order | Repeatedly enter and occupy each free slot | Allocations follow `A1, A2, A3, A4, A5, B1, B2, B3, B4, B5` |
| 11 | Wrong device key | Call `gateScan` with an incorrect `X-Device-Key` | HTTP 401 and `Invalid device key`; barrier remains closed |
| 12 | Visitor retention cleanup | Set expired `deleteAfter` on an inactive visitor, keep an active visitor, and run cleanup | Expired inactive visitor document is deleted; active visitor is preserved |

## Recommended test reset

`tests/run_tests.py` resets emulator Auth and Firestore state cleanly between test cases and re-seeds `settings/main` and slots `A1`–`B5`. Do not run these tests against production Firebase.
