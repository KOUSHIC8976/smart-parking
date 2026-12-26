#!/usr/bin/env python3
"""Black-box gateScan tests for the Firebase Functions emulator.

Required:
  GATE_SCAN_URL             Full gateScan URL
  ENTRY_GATE_DEVICE_KEY     Entry key (or legacy GATE_DEVICE_KEY)
  EXIT_GATE_DEVICE_KEY      Exit key (or legacy GATE_DEVICE_KEY)

Optional:
  ENTRY_QR  Fresh entry token; this test consumes it.
  EXIT_QR   Fresh exit token after successful entry; this test consumes it.
"""

from __future__ import annotations

import os
import secrets
import string
import sys
from dataclasses import dataclass
from typing import Callable

import requests

GATE_SCAN_URL = os.getenv(
    "GATE_SCAN_URL",
    "http://127.0.0.1:5001/smart-parking-demo/asia-south1/gateScan",
)
SHARED_DEVICE_KEY = os.getenv("GATE_DEVICE_KEY", "")
ENTRY_DEVICE_KEY = os.getenv("ENTRY_GATE_DEVICE_KEY", SHARED_DEVICE_KEY)
EXIT_DEVICE_KEY = os.getenv("EXIT_GATE_DEVICE_KEY", SHARED_DEVICE_KEY)
TIMEOUT_SECONDS = 8


@dataclass
class TestResult:
    name: str
    passed: bool
    detail: str


def post_scan(gate: str, qr: str, key: str | None = None) -> requests.Response:
    headers = {"Content-Type": "application/json"}
    if key is not None:
        headers["X-Device-Key"] = key
    return requests.post(
        GATE_SCAN_URL,
        json={"gate": gate, "qr": qr},
        headers=headers,
        timeout=TIMEOUT_SECONDS,
    )


def make_random_token() -> str:
    alphabet = string.ascii_letters + string.digits
    return ''.join(secrets.choice(alphabet) for _ in range(24))


def test_wrong_device_key() -> None:
    response = post_scan("entry", make_random_token(), "definitely-wrong-device-key")
    assert response.status_code == 401, f"expected HTTP 401, got {response.status_code}"
    assert response.json().get("message") == "Invalid device key for this gate", response.text


def test_invalid_qr_shape() -> None:
    response = post_scan("entry", "too-short", ENTRY_DEVICE_KEY)
    assert response.status_code == 400, f"expected HTTP 400, got {response.status_code}"
    assert response.json().get("message") == "Invalid QR", response.text


def test_unknown_qr() -> None:
    response = post_scan("entry", make_random_token(), ENTRY_DEVICE_KEY)
    assert response.status_code == 200, f"expected HTTP 200, got {response.status_code}"
    data = response.json()
    assert data.get("ok") is False and data.get("open") is False, data
    assert data.get("message") == "Invalid QR", data


def test_entry_token() -> None:
    token = os.getenv("ENTRY_QR", "").strip()
    if not token:
        raise RuntimeError("Set ENTRY_QR to a fresh unused entry token to run this test.")
    response = post_scan("entry", token, ENTRY_DEVICE_KEY)
    assert response.status_code == 200, response.text
    data = response.json()
    assert data.get("ok") is True and data.get("open") is True, data
    assert data.get("slot") in {"A1", "A2", "A3", "A4", "A5", "B1", "B2", "B3", "B4", "B5"}, data
    assert data.get("message", "").startswith("Park only in slot "), data


def test_duplicate_entry_token() -> None:
    token = os.getenv("ENTRY_QR", "").strip()
    if not token:
        raise RuntimeError("Set ENTRY_QR to the entry token just consumed by test_entry_token.")
    response = post_scan("entry", token, ENTRY_DEVICE_KEY)
    assert response.status_code == 200, response.text
    assert response.json().get("message") == "QR already used", response.text


def test_exit_token() -> None:
    token = os.getenv("EXIT_QR", "").strip()
    if not token:
        raise RuntimeError("Set EXIT_QR to a fresh unused exit token for an active parking session.")
    response = post_scan("exit", token, EXIT_DEVICE_KEY)
    assert response.status_code == 200, response.text
    data = response.json()
    assert data.get("ok") is True and data.get("open") is True, data
    assert data.get("message") == "Goodbye", data


def main() -> int:
    if not ENTRY_DEVICE_KEY:
        print("ERROR: Set ENTRY_GATE_DEVICE_KEY or GATE_DEVICE_KEY.", file=sys.stderr)
        return 2
    if os.getenv("EXIT_QR") and not EXIT_DEVICE_KEY:
        print("ERROR: Set EXIT_GATE_DEVICE_KEY or GATE_DEVICE_KEY for exit tests.", file=sys.stderr)
        return 2

    tests: list[tuple[str, Callable[[], None]]] = [
        ("wrong device key rejected", test_wrong_device_key),
        ("invalid QR format rejected", test_invalid_qr_shape),
        ("unknown QR rejected", test_unknown_qr),
    ]
    if os.getenv("ENTRY_QR"):
        tests.extend([
            ("valid entry token opens gate and assigns slot", test_entry_token),
            ("entry token cannot be reused", test_duplicate_entry_token),
        ])
    if os.getenv("EXIT_QR"):
        tests.append(("valid exit token opens gate and ends visit", test_exit_token))

    results: list[TestResult] = []
    for name, test in tests:
        try:
            test()
            result = TestResult(name, True, "PASS")
        except Exception as error:
            result = TestResult(name, False, str(error))
        results.append(result)
        print(f"{'PASS' if result.passed else 'FAIL'}  {result.name}")
        if not result.passed:
            print(f"      {result.detail}")

    passed = sum(result.passed for result in results)
    print(f"\nResult: {passed}/{len(results)} passed")
    return 0 if passed == len(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
