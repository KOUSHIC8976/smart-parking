# Viva questions and short answers

**1. What problem does the project solve?**  
It automates visitor and employee vehicle entry/exit, assigns an available parking slot, and validates a QR token at the gate.

**2. Why use Firebase?**  
Firebase provides Authentication, Firestore, Cloud Functions, Hosting, and local emulators in one managed platform.

**3. Why use Cloud Functions for slot allocation?**  
The backend must be authoritative. If clients chose slots directly, two clients could select the same slot or manipulate parking state.

**4. What is the purpose of Firestore transactions?**  
Transactions keep related reads and writes consistent. Entry reservations and gate scans share a settings document so concurrent capacity operations retry rather than oversell slots.

**5. What information is stored in the QR code?**  
Only a random 24-character alphanumeric token. It does not contain personal details or the allocated slot.

**6. Why does the QR expire after five minutes?**  
A short expiry reduces the time window in which a copied or abandoned QR can be used.

**7. How is a QR token protected against replay?**  
The token has an `unused`, `used`, or `expired` status. A successful scan marks it used in the same transaction as the parking-state update.

**8. How is the nearest parking slot selected?**  
The backend checks the fixed order `A1`, `A2`, `A3`, `A4`, `A5`, `B1`, `B2`, `B3`, `B4`, `B5` and assigns the first free slot.

**9. How does the system identify a visitor?**  
The visitor verifies a mobile number with Firebase Phone Authentication. The backend reads the verified phone number from the authenticated token.

**10. How does the system identify an employee?**  
Employees register and log in with Firebase Email/Password Authentication. Their Firebase Auth UID identifies their employee profile.

**11. Why use a gate simulator?**  
It lets the team test the complete cloud request/response contract before ESP32-CAM hardware is available.

**12. What happens if Wi-Fi or the cloud is unavailable?**  
The firmware displays Offline and keeps the barrier closed. It must not open without a successful cloud response.

**13. What is the purpose of `visits`?**  
It stores each parking session with entry time, exit time, owner, and slot for traceability.

**14. Why are Firestore security rules needed if Cloud Functions validate requests?**  
Rules prevent clients from reading or changing operational records directly. Cloud Functions use the Admin SDK to perform trusted writes.

**15. How are visitor records retained?**  
On exit, `deleteAfter` is set to the current time plus 30 days. A scheduled cleanup function deletes the document after that deadline.

**16. Why use Firebase Emulator Suite?**  
It allows the team to develop and test authentication, Firestore, functions, and hosting locally without depending on a live deployment.

**17. What is the purpose of HMAC/device key header?**  
The `X-Device-Key` header authenticates the gate device to the HTTPS function. The current project uses a shared secret; production should use per-device credentials and key rotation.

**18. What is the role of the ESP32-CAM?**  
It reads the QR token, sends it to `gateScan`, and actuates the barrier only when the cloud returns `open: true`.

**19. Why use a state machine in firmware?**  
The states separate QR detection, cloud checking, barrier opening, vehicle passage, and closing so the control flow is explicit and testable.

**20. What are the current limitations?**  
GPIO mapping and physical sensor/servo integration remain bench tasks. Real SMS and production deployment require live Firebase configuration and billing checks. The device key is a shared-secret prototype, not a full hardware identity system.
