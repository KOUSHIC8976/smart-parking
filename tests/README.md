# Test work package

Install dependencies:

```bash
python -m venv .venv
pip install -r requirements.txt
```

`run_tests.py` automatically runs all 12 integration test cases directly against the local Firebase Emulator Suite (Auth 9099, Firestore 8080, Functions 5001) without requiring manual `ENTRY_QR`/`EXIT_QR` environment variables. Set `GATE_DEVICE_KEY` if you changed it from the default `local-only-change-this-key`.

`generate_test_qr.py` generates a 24-character QR image for optical testing only. `qr_decode_test.py` opens a webcam, decodes the QR, and appends distance/brightness results to CSV. See `test_matrix.md` for the full 12-case integration checklist.

`generate_signboard_qr.py --url https://<your-project>.web.app/` creates the public visitor-page QR for printing and lamination after deployment.
