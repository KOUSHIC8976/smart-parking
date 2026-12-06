#!/usr/bin/env python3
"""Generate a local QR image for a 24-character token decode test.

This is for camera sizing/decoding only; a generated random token is not a
valid parking authorization unless the backend issued it.
"""

from __future__ import annotations

import argparse
import secrets
import string
from pathlib import Path

import qrcode
from qrcode.constants import ERROR_CORRECT_L


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--token', default=None, help='Use a 24-character token already issued by the backend')
    parser.add_argument('--output', default='test-qr.png')
    args = parser.parse_args()

    token = args.token or ''.join(secrets.choice(string.ascii_letters + string.digits) for _ in range(24))
    if len(token) != 24 or not token.isalnum():
        parser.error('Token must contain exactly 24 letters and digits.')

    qr = qrcode.QRCode(
        version=None,
        error_correction=ERROR_CORRECT_L,
        box_size=12,
        border=4,
    )
    qr.add_data(token)
    qr.make(fit=True)
    image = qr.make_image(fill_color='black', back_color='white')
    output = Path(args.output)
    image.save(output)
    print(f'Token: {token}')
    print(f'QR image: {output.resolve()}')
    print('Note: a random test token is not accepted by the parking backend.')


if __name__ == '__main__':
    main()
