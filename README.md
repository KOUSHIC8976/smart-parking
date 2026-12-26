# Smart Cloud-Based Parking Management System Using QR Authentication and Automated Slot Allocation


Conventional parking systems in most organizations depend on manual supervision, static identity cards, or
unmanaged first-come-first-served access, resulting in inefficient space utilization, congestion at entry points,
and no real-time visibility of parking availability. 

This project presents an intelligent, cloud-based parking
management system that automates the complete parking cycle for both employees and visitors through a
mobile application for employees, a lightweight web interface for visitors, two independently functioning
access units, and a centralized cloud platform that governs all decision-making. 

Employees register once in the mobile application using their credentials, which are securely stored on the cloud to form a verified digital
profile, while visitors need no application or account: they scan a static QR code displayed on a signboard
near the entrance, which opens a simple web interface with Entry and Exit buttons, and identify themselves
with only their name and an OTP-verified mobile number. 

Both user types draw from a single shared pool of parking slots, with the system checking real-time availability the moment a user requests entry; if no slot
remains, the user is immediately notified rather than making an unnecessary trip to the gate, and for the final
remaining slot a simple priority rule favors employees. 

Access at the entry and exit points is granted through a unique, time-limited QR code generated on demand, with a caution message displayed beneath every
entry code and again with the slot allotment, reminding the user to park only in their allotted slot. Upon
verification, the entry unit consults the cloud platform to determine the nearest available slot, marks it as
occupied, communicates this information to the user's device, and only then releases the physical barrier; an
IR sensor detects the vehicle passing and the barrier closes immediately behind it to prevent tailgating, with a
symmetrical process governing the exit sequence. 

Both units operate independently of one another, communicating exclusively through the centralized cloud system, which maintains real-time slot occupancy
across multiple parking levels. To maintain operation through network disruptions, the system retains recent
status data, reconnects automatically with increasing retry intervals, and clearly indicates offline status on the
units, while visitor data is deleted automatically after exit to protect privacy. 

Collectively, this approach
delivers a secure, efficient, and inclusive solution for organizational parking management, minimizing manual
intervention, optimizing space utilization, and extending quick, installation-free controlled access to visitors
alongside employees.

---

**Project Members**

M. Amruthadithya (24011P0407)

B. Manasa (24011P0408)

V. Pujith Sai Kumar (24011P0428)

B. Koushic (24011P0437)


---

## PC-centric ESP32-CAM gate integration (local Docker)

The laptop is the central decision-making host. Run Docker Compose with the local
Firebase Emulator Suite (Auth, Firestore, Functions and Hosting). Two ESP32-CAM
controllers join the same private Wi-Fi router as the laptop:

- GATE 01 / Entry: scans an entry QR and POSTs the decoded 24-character token.
- GATE 02 / Exit: scans an exit QR and POSTs the decoded 24-character token.
- The existing `gateScan` Cloud Function validates the token and performs the
  existing Firestore transaction for entry allocation or exit release.
- The ESP32 actuates its servo and updates its LCD only after a positive backend
  response. Failures and network loss keep the barrier closed.

### LAN setup

1. Copy `.env.docker.example` to `.env`.
2. Generate separate keys for `ENTRY_GATE_DEVICE_KEY` and
   `EXIT_GATE_DEVICE_KEY` with
   `python -c "import secrets; print(secrets.token_urlsafe(32))"`.
3. Run `ipconfig` and replace `192.168.1.20` in the selected gate config
   examples with the laptop Wi-Fi IPv4 address.
4. Recreate the emulator so it receives the new keys:
   `docker compose up --build -d`.
5. Allow TCP 5000, 5001, 8080, 8081 and 9099 through Windows Defender Firewall
   for the Private profile only. Emulator UI port 4000 remains laptop-only.
6. Open the employee app from a phone using
   `http://<laptop-lan-ip>:8081`; visitor portal is
   `http://<laptop-lan-ip>:5000`.

### Firmware configuration

Use the same `firmware/smart_parking.ino` for both boards:
- Copy `firmware/config.entry.example.h` to `firmware/config.h` before
  building the Entry controller.
- Copy `firmware/config.exit.example.h` to `firmware/config.h` before
  building the Exit controller.
- Keep the Entry key matched to `ENTRY_GATE_DEVICE_KEY` and the Exit key
  matched to `EXIT_GATE_DEVICE_KEY`.

The current pin proposal uses I2C GPIO13/14, servo GPIO2, buzzer transistor
GPIO4, PCF8574 P0 for IR and P2 for active-low status LED. GPIO2 is a boot strap
pin and GPIO4 is also the onboard flash LED. These are bench-verification
assumptions, not a verified wiring guarantee. Confirm the expander IC,
addresses, sensor polarity, I2C voltage and servo boot behavior before wiring.
See `docs/esp32-docker-integration.md` for the integration and safety checklist.

HTTP device-key traffic is plaintext on the LAN. Use only a trusted private
network and never port-forward the emulator ports to the public internet.
