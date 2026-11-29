# Test work package

Install dependencies:

```bash
python -m venv .venv
pip install -r requirements.txt
```

`run_tests.py` checks gate key rejection, malformed QR input, and random unknown tokens. Set `GATE_DEVICE_KEY` first. It can also consume a fresh `ENTRY_QR` and/or `EXIT_QR` supplied through environment variables.

`generate_test_qr.py` generates a 24-character QR image for optical testing only. `qr_decode_test.py` opens a webcam, decodes the QR, and appends distance/brightness results to CSV. See `test_matrix.md` for the full 12-case integration checklist.

`generate_signboard_qr.py --url https://<your-project>.web.app/` creates the public visitor-page QR for printing and lamination after deployment.
