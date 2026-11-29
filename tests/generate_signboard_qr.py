#!/usr/bin/env python3
"""Create the laminated visitor signboard QR after Hosting is deployed."""

from __future__ import annotations

import argparse
from pathlib import Path
from urllib.parse import urlparse

import qrcode
from qrcode.constants import ERROR_CORRECT_M


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--url', required=True, help='Public HTTPS visitor-page URL')
    parser.add_argument('--output', default='visitor-signboard-qr.png')
    args = parser.parse_args()

    parsed = urlparse(args.url)
    if parsed.scheme != 'https' or not parsed.netloc:
        parser.error('Use the final public HTTPS URL, for example https://your-project.web.app/')

    qr = qrcode.QRCode(
        version=None,
        error_correction=ERROR_CORRECT_M,
        box_size=16,
        border=4,
    )
    qr.add_data(args.url)
    qr.make(fit=True)
    qr.make_image(fill_color='black', back_color='white').save(args.output)
    print(f'Signboard QR created: {Path(args.output).resolve()}')
    print(f'Destination: {args.url}')


if __name__ == '__main__':
    main()
