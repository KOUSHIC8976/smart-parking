#!/usr/bin/env python3
"""Open a webcam and test phone-screen QR readability with OpenCV."""

from __future__ import annotations

import argparse
import csv
from datetime import datetime
from pathlib import Path

import cv2


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--camera', type=int, default=0)
    parser.add_argument('--output', default='qr_decode_results.csv')
    parser.add_argument('--distance-cm', type=int, default=10, choices=[10, 15, 20])
    parser.add_argument('--brightness', type=int, default=100, choices=[50, 100])
    args = parser.parse_args()

    camera = cv2.VideoCapture(args.camera)
    if not camera.isOpened():
        raise SystemExit('Could not open webcam. Check --camera index and permissions.')

    detector = cv2.QRCodeDetector()
    latched_decoded = ''
    print('Hold the QR on the phone screen in front of the camera.')
    print('Press q to finish this measurement.')

    while True:
        ok, frame = camera.read()
        if not ok:
            print('Camera frame unavailable.')
            break
        frame_decoded, points, _ = detector.detectAndDecode(frame)
        if frame_decoded:
            latched_decoded = frame_decoded
        if points is not None:
            points = points.astype(int).reshape(-1, 2)
            for index in range(len(points)):
                cv2.line(frame, tuple(points[index]), tuple(points[(index + 1) % len(points)]), (0, 200, 0), 2)
        label = 'DECODED' if latched_decoded else 'Scanning...'
        cv2.putText(frame, label, (15, 30), cv2.FONT_HERSHEY_SIMPLEX, 0.8,
                    (0, 180, 0) if latched_decoded else (0, 0, 220), 2)
        cv2.imshow('Smart Parking QR test', frame)
        if cv2.waitKey(1) & 0xFF == ord('q'):
            break

    camera.release()
    cv2.destroyAllWindows()

    output = Path(args.output)
    new_file = not output.exists()
    with output.open('a', newline='', encoding='utf-8') as file:
        writer = csv.writer(file)
        if new_file:
            writer.writerow(['timestamp', 'distance_cm', 'phone_brightness_percent', 'decoded', 'payload'])
        writer.writerow([datetime.now().isoformat(timespec='seconds'), args.distance_cm,
                         args.brightness, bool(latched_decoded), latched_decoded])
    print(f"Result: {'PASS' if latched_decoded else 'FAIL'}; appended to {output}")


if __name__ == '__main__':
    main()
