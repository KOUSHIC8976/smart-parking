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
