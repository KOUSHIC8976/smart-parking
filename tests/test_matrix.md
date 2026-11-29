# Integration test matrix

Run against a clean Firebase Emulator Suite database after `npm run seed`. Use the visitor page / employee app to obtain valid tokens, and use `sim.html` for gate scans. The Python `run_tests.py` script automates the device-key and malformed/random-token checks; the remaining cases below are end-to-end checks that use the emulator UI and clients.

| # | Scenario | Steps | Expected result |
|---:|---|---|---|
| 1 | Entry with free slots | Request an entry QR, scan it at Entry | QR is accepted; nearest free slot is assigned; owner status becomes active |
| 2 | All slots taken | Fill all ten slots, then request one more entry | Exact message: `All parking slots are full` |
| 3 | Competing last-slot requests | Occupy nine slots; request entry for two different owners at nearly the same time | Only one request receives a QR; the other gets `All parking slots are full`; the winner receives B5 when scanned |
| 4 | Expired QR | Wait more than five minutes after QR creation, then scan | Exact message: `QR expired` |
| 5 | Reused QR | Scan a valid token successfully, then scan it again | Second scan returns `QR already used` |
| 6 | Random token | Scan a random 24-character value that was never issued | Exact message: `Invalid QR` |
| 7 | Wrong gate | Scan an entry token at Exit, or an exit token at Entry | Exact message: `Invalid QR`; token remains unused for its correct gate |
| 8 | Exit without an active visit | Request exit while the owner is not active, or test a prepared inactive-owner exit token | Callable / gate rejects with `No active parking found` |
| 9 | Exit frees slot | Complete entry, request exit, and scan exit token | Slot becomes free; owner status returns to none; visit receives exitTime |
| 10 | Slot order | Repeatedly enter and occupy each free slot | Allocations follow A1, A2, A3, A4, A5, B1, B2, B3, B4, B5 |
| 11 | Wrong device key | Call gateScan with an incorrect `X-Device-Key` | HTTP 401 and `Invalid device key`; barrier remains closed |
| 12 | Visitor retention | Exit as a visitor, set `deleteAfter` into the past in emulator, then run the scheduled cleanup function | Visitor document is deleted |

## Recommended test reset

The tests mutate slots, QR tokens, visits, and profiles. For a clean repeat, stop the emulators, remove any exported emulator data directory if you configured one, restart the emulators, and run `npm run seed` again. Do not run these tests against production Firebase.
