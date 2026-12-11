#!/usr/bin/env python3
"""Automated 12-case integration test suite against the Firebase Emulator Suite.

Connects to local emulators without requiring manual ENTRY_QR / EXIT_QR tokens:
  - Auth Emulator:      http://127.0.0.1:9099
  - Firestore Emulator: http://127.0.0.1:8080
  - Functions Emulator: http://127.0.0.1:5001

Optional environment variables:
  FIREBASE_PROJECT_ID   Defaults to smart-parking-demo
  AUTH_EMULATOR_HOST    Defaults to 127.0.0.1:9099
  FIRESTORE_EMULATOR_HOST Defaults to 127.0.0.1:8080
  FUNCTIONS_EMULATOR_HOST Defaults to 127.0.0.1:5001
  GATE_DEVICE_KEY       Defaults to local-only-change-this-key
"""

from __future__ import annotations

import concurrent.futures
import os
import secrets
import shutil
import string
import subprocess
import sys
import time
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
from pathlib import Path
from typing import Any, Callable
from urllib.parse import quote

import requests

PROJECT_ID = os.getenv("FIREBASE_PROJECT_ID", "smart-parking-demo")
REGION = os.getenv("FUNCTIONS_REGION", "asia-south1")
AUTH_HOST = os.getenv("AUTH_EMULATOR_HOST", "127.0.0.1:9099")
FIRESTORE_HOST = os.getenv("FIRESTORE_EMULATOR_HOST", "127.0.0.1:8080")
FUNCTIONS_HOST = os.getenv("FUNCTIONS_EMULATOR_HOST", "127.0.0.1:5001")
DEVICE_KEY = os.getenv("GATE_DEVICE_KEY", "local-only-change-this-key")
API_KEY = "demo-api-key"
TIMEOUT_SECONDS = 15

AUTH_BASE = f"http://{AUTH_HOST}"
FIRESTORE_DOCS_BASE = (
    f"http://{FIRESTORE_HOST}/v1/projects/{PROJECT_ID}/databases/(default)/documents"
)
FUNCTIONS_BASE = f"http://{FUNCTIONS_HOST}/{PROJECT_ID}/{REGION}"
GATE_SCAN_URL = os.getenv("GATE_SCAN_URL", f"{FUNCTIONS_BASE}/gateScan")

SLOT_ORDER = ["A1", "A2", "A3", "A4", "A5", "B1", "B2", "B3", "B4", "B5"]
OWNER_HEADERS = {"Authorization": "Bearer owner"}
REPO_ROOT = Path(__file__).resolve().parent.parent


@dataclass
class TestResult:
    number: int
    name: str
    passed: bool
    detail: str


# ---------------------------------------------------------------------------
# Firestore REST value helpers
# ---------------------------------------------------------------------------

def to_fs_value(value: Any) -> dict[str, Any]:
    if value is None:
        return {"nullValue": None}
    if isinstance(value, bool):
        return {"booleanValue": value}
    if isinstance(value, int):
        return {"integerValue": str(value)}
    if isinstance(value, float):
        return {"doubleValue": value}
    if isinstance(value, datetime):
        dt = value.astimezone(timezone.utc)
        return {"timestampValue": dt.strftime("%Y-%m-%dT%H:%M:%S.%fZ")}
    if isinstance(value, str):
        return {"stringValue": value}
    raise TypeError(f"Unsupported Firestore value type: {type(value)!r}")


def from_fs_value(raw: dict[str, Any]) -> Any:
    if "nullValue" in raw:
        return None
    if "stringValue" in raw:
        return raw["stringValue"]
    if "integerValue" in raw:
        return int(raw["integerValue"])
    if "doubleValue" in raw:
        return float(raw["doubleValue"])
    if "booleanValue" in raw:
        return bool(raw["booleanValue"])
    if "timestampValue" in raw:
        return raw["timestampValue"]
    return raw


def from_fs_doc(doc_json: dict[str, Any]) -> dict[str, Any]:
    fields = doc_json.get("fields", {})
    return {k: from_fs_value(v) for k, v in fields.items()}


def fs_doc_url(collection: str, doc_id: str) -> str:
    return f"{FIRESTORE_DOCS_BASE}/{collection}/{quote(doc_id, safe='')}"


def fs_set_doc(
    collection: str,
    doc_id: str,
    data: dict[str, Any],
    id_token: str | None = None,
) -> None:
    headers = (
        {"Authorization": f"Bearer {id_token}"} if id_token else dict(OWNER_HEADERS)
    )
    payload = {"fields": {k: to_fs_value(v) for k, v in data.items()}}
    response = requests.patch(
        fs_doc_url(collection, doc_id),
        json=payload,
        headers=headers,
        timeout=TIMEOUT_SECONDS,
    )
    assert response.status_code == 200, (
        f"fs_set_doc({collection}/{doc_id}) failed: {response.status_code} {response.text}"
    )


def fs_patch_fields(collection: str, doc_id: str, data: dict[str, Any]) -> None:
    params = [("updateMask.fieldPaths", key) for key in data.keys()]
    payload = {"fields": {k: to_fs_value(v) for k, v in data.items()}}
    response = requests.patch(
        fs_doc_url(collection, doc_id),
        params=params,
        json=payload,
        headers=OWNER_HEADERS,
        timeout=TIMEOUT_SECONDS,
    )
    assert response.status_code == 200, (
        f"fs_patch_fields({collection}/{doc_id}) failed: {response.status_code} {response.text}"
    )


def fs_get_doc(collection: str, doc_id: str) -> dict[str, Any] | None:
    response = requests.get(
        fs_doc_url(collection, doc_id),
        headers=OWNER_HEADERS,
        timeout=TIMEOUT_SECONDS,
    )
    if response.status_code == 404:
        return None
    assert response.status_code == 200, (
        f"fs_get_doc({collection}/{doc_id}) failed: {response.status_code} {response.text}"
    )
    return from_fs_doc(response.json())


def fs_list_docs(collection: str) -> list[dict[str, Any]]:
    response = requests.get(
        f"{FIRESTORE_DOCS_BASE}/{collection}",
        params={"pageSize": 200},
        headers=OWNER_HEADERS,
        timeout=TIMEOUT_SECONDS,
    )
    assert response.status_code == 200, (
        f"fs_list_docs({collection}) failed: {response.status_code} {response.text}"
    )
    docs = response.json().get("documents", [])
    return [from_fs_doc(doc) for doc in docs]


# ---------------------------------------------------------------------------
# Emulator reset, seeding, Auth, and Function helpers
# ---------------------------------------------------------------------------

def reset_and_seed() -> None:
    resp_fs = requests.delete(
        f"http://{FIRESTORE_HOST}/emulator/v1/projects/{PROJECT_ID}/databases/(default)/documents",
        headers=OWNER_HEADERS,
        timeout=TIMEOUT_SECONDS,
    )
    assert resp_fs.status_code == 200, f"Firestore clear failed: {resp_fs.text}"

    resp_auth = requests.delete(
        f"{AUTH_BASE}/emulator/v1/projects/{PROJECT_ID}/accounts",
        headers=OWNER_HEADERS,
        timeout=TIMEOUT_SECONDS,
    )
    assert resp_auth.status_code == 200, f"Auth clear failed: {resp_auth.text}"

    fs_set_doc("settings", "main", {"qrMinutes": 5, "retentionDays": 30})
    for slot_id in SLOT_ORDER:
        fs_set_doc(
            "slots",
            slot_id,
            {"status": "free", "ownerType": None, "ownerId": None},
        )


def create_employee(index: int) -> dict[str, str]:
    email = f"emp{index}@example.com"
    password = "Password123!"
    resp = requests.post(
        f"{AUTH_BASE}/identitytoolkit.googleapis.com/v1/accounts:signUp",
        params={"key": API_KEY},
        json={"email": email, "password": password, "returnSecureToken": True},
        timeout=TIMEOUT_SECONDS,
    )
    assert resp.status_code == 200, f"Employee signUp failed: {resp.text}"
    body = resp.json()
    uid = body["localId"]
    id_token = body["idToken"]

    # Create employee profile using the employee's own ID token (verifies rules too).
    fs_set_doc(
        "employees",
        uid,
        {
            "name": f"Employee {index}",
            "employeeId": f"EMP{index:03d}",
            "vehicleNumber": f"KA01AB{1000 + index}",
            "email": email,
            "status": "none",
            "slotId": None,
        },
        id_token=id_token,
    )
    return {"uid": uid, "email": email, "idToken": id_token}


def create_visitor(index: int) -> dict[str, str]:
    phone = f"+91987654{index:04d}"
    send_resp = requests.post(
        f"{AUTH_BASE}/identitytoolkit.googleapis.com/v1/accounts:sendVerificationCode",
        params={"key": API_KEY},
        json={"phoneNumber": phone, "recaptchaToken": "emulator-recaptcha-token"},
        timeout=TIMEOUT_SECONDS,
    )
    assert send_resp.status_code == 200, f"sendVerificationCode failed: {send_resp.text}"
    session_info = send_resp.json()["sessionInfo"]

    codes_resp = requests.get(
        f"{AUTH_BASE}/emulator/v1/projects/{PROJECT_ID}/verificationCodes",
        timeout=TIMEOUT_SECONDS,
    )
    assert codes_resp.status_code == 200, f"verificationCodes failed: {codes_resp.text}"
    matches = [
        item
        for item in codes_resp.json().get("verificationCodes", [])
        if item.get("sessionInfo") == session_info
    ]
    assert matches, f"No OTP code found for {phone}"
    code = matches[-1]["code"]

    verify_resp = requests.post(
        f"{AUTH_BASE}/identitytoolkit.googleapis.com/v1/accounts:signInWithPhoneNumber",
        params={"key": API_KEY},
        json={"sessionInfo": session_info, "code": code},
        timeout=TIMEOUT_SECONDS,
    )
    assert verify_resp.status_code == 200, f"signInWithPhoneNumber failed: {verify_resp.text}"
    body = verify_resp.json()
    id_token = body["idToken"]

    # Create visitor profile using the visitor's own phone-auth ID token.
    fs_set_doc(
        "visitors",
        phone,
        {
            "name": f"Visitor {index}",
            "mobile": phone,
            "status": "none",
            "slotId": None,
            "deleteAfter": None,
        },
        id_token=id_token,
    )
    return {"phone": phone, "uid": body["localId"], "idToken": id_token}


def call_function(name: str, id_token: str) -> dict[str, Any]:
    resp = requests.post(
        f"{FUNCTIONS_BASE}/{name}",
        json={"data": {}},
        headers={
            "Content-Type": "application/json",
            "Authorization": f"Bearer {id_token}",
        },
        timeout=TIMEOUT_SECONDS,
    )
    assert resp.status_code == 200, f"{name} HTTP {resp.status_code}: {resp.text}"
    return resp.json()["result"]


def post_scan(gate: str, qr: str, key: str | None = DEVICE_KEY) -> requests.Response:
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
    return "".join(secrets.choice(alphabet) for _ in range(24))


def occupy_slots(count: int, start_emp_index: int = 100) -> list[dict[str, str]]:
    """Occupy `count` slots sequentially through the real requestEntry + gateScan flow."""
    owners = []
    for i in range(count):
        emp = create_employee(start_emp_index + i)
        entry_res = call_function("requestEntry", emp["idToken"])
        assert entry_res.get("ok") is True, f"occupy_slots requestEntry failed: {entry_res}"
        scan_res = post_scan("entry", entry_res["qr"]).json()
        assert scan_res.get("ok") is True and scan_res.get("open") is True, scan_res
        emp["slot"] = scan_res["slot"]
        owners.append(emp)
    return owners


def trigger_cleanup() -> None:
    """Invoke the scheduled `cleanup` Cloud Function against the local Firestore emulator."""
    # First try invoking the Functions emulator HTTP/PubSub route if exposed.
    for url in (
        f"{FUNCTIONS_BASE}/cleanup",
        f"http://{FUNCTIONS_HOST}/projects/{PROJECT_ID}/locations/{REGION}/functions/cleanup",
    ):
        try:
            resp = requests.post(url, json={"data": {}}, timeout=5)
            if resp.status_code == 200:
                return
        except requests.RequestException:
            pass

    # Fallback: execute the exported `cleanup.run({})` directly with Node against
    # the live Firestore emulator (covers setups where Pub/Sub emulator is omitted).
    node_script = (
        "const fn = require('./cloud/functions/index.js');"
        "Promise.resolve(fn.cleanup.run({})).then(() => process.exit(0))"
        ".catch((e) => { console.error(e); process.exit(1); });"
    )
    env = os.environ.copy()
    env["GCLOUD_PROJECT"] = PROJECT_ID
    env["GCP_PROJECT"] = PROJECT_ID
    env["FIRESTORE_EMULATOR_HOST"] = FIRESTORE_HOST
    env["FIREBASE_CONFIG"] = f'{{"projectId":"{PROJECT_ID}"}}'

    node_modules = REPO_ROOT / "cloud" / "functions" / "node_modules"
    if node_modules.exists() and shutil.which("node"):
        proc = subprocess.run(
            ["node", "-e", node_script],
            cwd=str(REPO_ROOT),
            env=env,
            capture_output=True,
            text=True,
            timeout=20,
        )
        assert proc.returncode == 0, (
            f"Local node cleanup failed: stdout={proc.stdout} stderr={proc.stderr}"
        )
        return

    if shutil.which("docker"):
        proc = subprocess.run(
            [
                "docker",
                "compose",
                "exec",
                "-T",
                "firebase",
                "node",
                "-e",
                node_script,
            ],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            timeout=20,
        )
        assert proc.returncode == 0, (
            f"Docker cleanup failed: stdout={proc.stdout} stderr={proc.stderr}"
        )
        return

    raise RuntimeError(
        "Unable to trigger scheduled `cleanup`: neither Functions emulator endpoint, "
        "local node with cloud/functions/node_modules, nor docker compose firebase container is available."
    )


# ---------------------------------------------------------------------------
# All 12 Required Integration Test Cases
# ---------------------------------------------------------------------------

def test_01_entry_with_free_slots() -> None:
    reset_and_seed()
    emp = create_employee(1)
    res = call_function("requestEntry", emp["idToken"])
    assert res.get("ok") is True and len(res.get("qr", "")) == 24, res

    scan = post_scan("entry", res["qr"])
    assert scan.status_code == 200, scan.text
    data = scan.json()
    assert data.get("ok") is True and data.get("open") is True, data
    assert data.get("slot") == "A1", f"expected nearest slot A1, got {data}"
    assert data.get("message") == (
        "Park only in slot A1. Parking elsewhere may result in a fine."
    ), data

    owner_doc = fs_get_doc("employees", emp["uid"])
    assert owner_doc is not None and owner_doc["status"] == "active", owner_doc
    assert owner_doc["slotId"] == "A1", owner_doc
    slot_doc = fs_get_doc("slots", "A1")
    assert slot_doc is not None and slot_doc["status"] == "occupied", slot_doc
    assert slot_doc["ownerId"] == emp["uid"], slot_doc


def test_02_all_slots_taken() -> None:
    reset_and_seed()
    occupy_slots(10, start_emp_index=200)
    extra = create_employee(299)
    res = call_function("requestEntry", extra["idToken"])
    assert res.get("ok") is False and res.get("open") is False, res
    assert res.get("message") == "All parking slots are full", res


def test_03_competing_last_slot_priority_and_non_cancellation() -> None:
    # 3a. Non-cancellation: once a visitor secures a valid QR for the last slot,
    # a later employee request MUST NOT cancel or revoke the visitor's QR.
    reset_and_seed()
    occupy_slots(9, start_emp_index=300)
    visitor_holder = create_visitor(311)
    late_employee = create_employee(312)

    holder_res = call_function("requestEntry", visitor_holder["idToken"])
    assert holder_res.get("ok") is True, f"Visitor should secure last slot when alone: {holder_res}"

    late_res = call_function("requestEntry", late_employee["idToken"])
    assert late_res.get("ok") is False, f"Late employee must not override issued QR: {late_res}"
    assert late_res.get("message") == "All parking slots are full", late_res

    token_doc = fs_get_doc("qrTokens", holder_res["qr"])
    assert token_doc is not None and token_doc["status"] == "unused", token_doc
    holder_scan = post_scan("entry", holder_res["qr"]).json()
    assert holder_scan.get("ok") is True and holder_scan.get("slot") == "B5", holder_scan

    # 3b. Same-type FCFS: two employees competing for last slot -> first caller wins.
    reset_and_seed()
    occupy_slots(9, start_emp_index=320)
    emp_first = create_employee(331)
    emp_second = create_employee(332)

    def delayed_entry(token: str, delay_s: float) -> dict[str, Any]:
        if delay_s > 0:
            time.sleep(delay_s)
        return call_function("requestEntry", token)

    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        f1 = pool.submit(delayed_entry, emp_first["idToken"], 0.0)
        f2 = pool.submit(delayed_entry, emp_second["idToken"], 0.04)
        res1, res2 = f1.result(), f2.result()

    assert res1.get("ok") is True, f"First employee should win FCFS: res1={res1}, res2={res2}"
    assert res2.get("ok") is False and res2.get("message") == "All parking slots are full", res2
    fcfs_scan = post_scan("entry", res1["qr"]).json()
    assert fcfs_scan.get("ok") is True and fcfs_scan.get("slot") == "B5", fcfs_scan

    # 3c. Employee priority on simultaneous tie: visitor and employee arrive within
    # the same second for the final slot -> employee wins over visitor, zero cancellation.
    reset_and_seed()
    occupy_slots(9, start_emp_index=350)
    tie_visitor = create_visitor(361)
    tie_employee = create_employee(362)

    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        # Launch visitor slightly ahead (50ms) inside the same 1s tie window.
        fv = pool.submit(delayed_entry, tie_visitor["idToken"], 0.0)
        fe = pool.submit(delayed_entry, tie_employee["idToken"], 0.05)
        res_v, res_e = fv.result(), fe.result()

    assert res_e.get("ok") is True, (
        f"Employee must win simultaneous last-slot tie: res_e={res_e}, res_v={res_v}"
    )
    assert res_v.get("ok") is False and res_v.get("message") == "All parking slots are full", res_v
    tie_scan = post_scan("entry", res_e["qr"]).json()
    assert tie_scan.get("ok") is True and tie_scan.get("slot") == "B5", tie_scan


def test_04_expired_qr() -> None:
    reset_and_seed()
    emp = create_employee(4)
    res = call_function("requestEntry", emp["idToken"])
    assert res.get("ok") is True, res
    token = res["qr"]

    past = datetime.now(timezone.utc) - timedelta(minutes=6)
    fs_patch_fields("qrTokens", token, {"expiresAt": past})

    scan = post_scan("entry", token).json()
    assert scan.get("ok") is False and scan.get("open") is False, scan
    assert scan.get("message") == "QR expired", scan


def test_05_reused_qr() -> None:
    reset_and_seed()
    emp = create_employee(5)
    res = call_function("requestEntry", emp["idToken"])
    assert res.get("ok") is True, res
    token = res["qr"]

    first = post_scan("entry", token).json()
    assert first.get("ok") is True and first.get("open") is True, first

    second = post_scan("entry", token).json()
    assert second.get("ok") is False and second.get("open") is False, second
    assert second.get("message") == "QR already used", second


def test_06_random_and_malformed_tokens() -> None:
    reset_and_seed()
    bad_shape = post_scan("entry", "too-short")
    assert bad_shape.status_code == 400, bad_shape.text
    assert bad_shape.json().get("message") == "Invalid QR", bad_shape.text

    unknown = post_scan("entry", make_random_token())
    assert unknown.status_code == 200, unknown.text
    data = unknown.json()
    assert data.get("ok") is False and data.get("open") is False, data
    assert data.get("message") == "Invalid QR", data


def test_07_wrong_gate_keeps_token_unused() -> None:
    reset_and_seed()
    emp = create_employee(7)

    # Entry QR scanned at exit gate -> Invalid QR, remains unused, works at entry gate.
    entry_res = call_function("requestEntry", emp["idToken"])
    assert entry_res.get("ok") is True, entry_res
    entry_token = entry_res["qr"]

    wrong_exit = post_scan("exit", entry_token).json()
    assert wrong_exit.get("ok") is False and wrong_exit.get("open") is False, wrong_exit
    assert wrong_exit.get("message") == "Invalid QR", wrong_exit
    token_doc = fs_get_doc("qrTokens", entry_token)
    assert token_doc is not None and token_doc["status"] == "unused", token_doc

    ok_entry = post_scan("entry", entry_token).json()
    assert ok_entry.get("ok") is True and ok_entry.get("open") is True, ok_entry

    # Exit QR scanned at entry gate -> Invalid QR, remains unused, works at exit gate.
    exit_res = call_function("requestExit", emp["idToken"])
    assert exit_res.get("ok") is True, exit_res
    exit_token = exit_res["qr"]

    wrong_entry = post_scan("entry", exit_token).json()
    assert wrong_entry.get("ok") is False and wrong_entry.get("open") is False, wrong_entry
    assert wrong_entry.get("message") == "Invalid QR", wrong_entry
    exit_token_doc = fs_get_doc("qrTokens", exit_token)
    assert exit_token_doc is not None and exit_token_doc["status"] == "unused", exit_token_doc

    ok_exit = post_scan("exit", exit_token).json()
    assert ok_exit.get("ok") is True and ok_exit.get("message") == "Goodbye", ok_exit


def test_08_exit_without_active_visit() -> None:
    reset_and_seed()
    emp = create_employee(8)
    res = call_function("requestExit", emp["idToken"])
    assert res.get("ok") is False and res.get("open") is False, res
    assert res.get("message") == "No active parking found", res


def test_09_exit_frees_slot_records_visit_and_visitor_retention() -> None:
    reset_and_seed()
    visitor = create_visitor(9)

    entry_res = call_function("requestEntry", visitor["idToken"])
    assert entry_res.get("ok") is True, entry_res
    entry_scan = post_scan("entry", entry_res["qr"]).json()
    assert entry_scan.get("ok") is True and entry_scan.get("slot") == "A1", entry_scan

    active_visitor = fs_get_doc("visitors", visitor["phone"])
    assert active_visitor is not None and active_visitor["status"] == "active", active_visitor
    assert active_visitor["deleteAfter"] is None, active_visitor

    exit_res = call_function("requestExit", visitor["idToken"])
    assert exit_res.get("ok") is True, exit_res
    exit_scan = post_scan("exit", exit_res["qr"]).json()
    assert exit_scan.get("ok") is True and exit_scan.get("open") is True, exit_scan
    assert exit_scan.get("message") == "Goodbye", exit_scan

    slot_doc = fs_get_doc("slots", "A1")
    assert slot_doc is not None and slot_doc["status"] == "free", slot_doc
    assert slot_doc["ownerType"] is None and slot_doc["ownerId"] is None, slot_doc

    after_visitor = fs_get_doc("visitors", visitor["phone"])
    assert after_visitor is not None and after_visitor["status"] == "none", after_visitor
    assert after_visitor["slotId"] is None, after_visitor
    assert after_visitor["deleteAfter"] is not None, after_visitor

    visits = [
        v for v in fs_list_docs("visits") if v.get("ownerId") == visitor["phone"]
    ]
    assert len(visits) == 1, visits
    assert visits[0].get("exitTime") is not None, visits[0]


def test_10_slot_allocation_order() -> None:
    reset_and_seed()
    owners = occupy_slots(10, start_emp_index=1000)
    allocated = [owner["slot"] for owner in owners]
    assert allocated == SLOT_ORDER, f"expected {SLOT_ORDER}, got {allocated}"


def test_11_wrong_device_key() -> None:
    resp = post_scan("entry", make_random_token(), key="definitely-wrong-device-key")
    assert resp.status_code == 401, f"expected HTTP 401, got {resp.status_code}: {resp.text}"
    data = resp.json()
    assert data.get("ok") is False and data.get("open") is False, data
    assert data.get("message") == "Invalid device key", data


def test_12_visitor_retention_cleanup() -> None:
    reset_and_seed()
    now = datetime.now(timezone.utc)
    past_delete = now - timedelta(days=1)
    past_abandoned = now - timedelta(hours=25)
    past_token_expiry = now - timedelta(minutes=10)

    # 1) Inactive visitor past deleteAfter -> MUST be deleted.
    expired_phone = "+919800000001"
    fs_set_doc(
        "visitors",
        expired_phone,
        {
            "name": "Expired Visitor",
            "mobile": expired_phone,
            "status": "none",
            "slotId": None,
            "deleteAfter": past_delete,
        },
    )

    # 2) Active visitor (even with stale past deleteAfter) -> MUST be preserved.
    active_phone = "+919800000002"
    fs_set_doc(
        "visitors",
        active_phone,
        {
            "name": "Active Visitor",
            "mobile": active_phone,
            "status": "active",
            "slotId": "A1",
            "deleteAfter": past_delete,
        },
    )

    # 3) Abandoned post-OTP visitor (deleteAfter == null, >24h old) -> MUST be deleted.
    abandoned_phone = "+919800000003"
    fs_set_doc(
        "visitors",
        abandoned_phone,
        {
            "name": "Abandoned Visitor",
            "mobile": abandoned_phone,
            "status": "none",
            "slotId": None,
            "deleteAfter": None,
            "createdAt": past_abandoned,
        },
    )

    # 4) Overdue unused QR token -> MUST be marked expired.
    old_token = make_random_token()
    fs_set_doc(
        "qrTokens",
        old_token,
        {
            "type": "entry",
            "ownerType": "visitor",
            "ownerId": expired_phone,
            "status": "unused",
            "createdAt": past_token_expiry - timedelta(minutes=5),
            "expiresAt": past_token_expiry,
        },
    )

    trigger_cleanup()

    assert fs_get_doc("visitors", expired_phone) is None, "Expired visitor was not deleted"
    assert fs_get_doc("visitors", abandoned_phone) is None, "Abandoned visitor was not deleted"

    preserved = fs_get_doc("visitors", active_phone)
    assert preserved is not None and preserved["status"] == "active", (
        f"Active visitor should never be deleted: {preserved}"
    )

    token_after = fs_get_doc("qrTokens", old_token)
    assert token_after is not None and token_after["status"] == "expired", token_after


def main() -> int:
    tests: list[tuple[int, str, Callable[[], None]]] = [
        (1, "Entry with free slots assigns A1 and activates owner", test_01_entry_with_free_slots),
        (2, "All 10 slots occupied returns 'All parking slots are full'", test_02_all_slots_taken),
        (
            3,
            "Competing last-slot requests (non-cancellation, FCFS, employee tie priority)",
            test_03_competing_last_slot_priority_and_non_cancellation,
        ),
        (4, "Expired QR (>5 min) returns 'QR expired'", test_04_expired_qr),
        (5, "Reused QR returns 'QR already used'", test_05_reused_qr),
        (6, "Random/malformed token returns 'Invalid QR'", test_06_random_and_malformed_tokens),
        (7, "Wrong gate returns 'Invalid QR' and keeps token unused", test_07_wrong_gate_keeps_token_unused),
        (8, "Exit without active visit returns 'No active parking found'", test_08_exit_without_active_visit),
        (9, "Exit frees slot, sets owner none, records exitTime & deleteAfter", test_09_exit_frees_slot_records_visit_and_visitor_retention),
        (10, "Sequential allocation follows exact order A1..A5, B1..B5", test_10_slot_allocation_order),
        (11, "Wrong X-Device-Key header returns HTTP 401 'Invalid device key'", test_11_wrong_device_key),
        (12, "Visitor retention cleanup deletes expired/abandoned and preserves active", test_12_visitor_retention_cleanup),
    ]

    results: list[TestResult] = []
    for number, name, fn in tests:
        try:
            fn()
            result = TestResult(number, name, True, "PASS")
        except Exception as error:
            result = TestResult(number, name, False, str(error))
        results.append(result)
        print(f"[{'PASS' if result.passed else 'FAIL'}] {number:02d}. {name}")
        if not result.passed:
            print(f"       {result.detail}")

    passed = sum(1 for r in results if r.passed)
    print(f"\nResult: {passed}/{len(results)} passed")
    return 0 if passed == len(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
