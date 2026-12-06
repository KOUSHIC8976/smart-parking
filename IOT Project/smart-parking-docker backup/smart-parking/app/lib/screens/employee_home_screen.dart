import 'package:cloud_firestore/cloud_firestore.dart';
import 'package:firebase_auth/firebase_auth.dart';
import 'package:flutter/material.dart';

import '../models/employee_profile.dart';
import '../services/parking_service.dart';
import 'qr_screen.dart';

class EmployeeHomeScreen extends StatefulWidget {
  const EmployeeHomeScreen({super.key, required this.user});
  final User user;

  @override
  State<EmployeeHomeScreen> createState() => _EmployeeHomeScreenState();
}

class _EmployeeHomeScreenState extends State<EmployeeHomeScreen> {
  bool _busy = false;

  Future<void> _requestQr(String action) async {
    setState(() => _busy = true);
    try {
      final result = action == 'entry'
          ? await ParkingService.requestEntry()
          : await ParkingService.requestExit();
      if (!mounted) return;
      if (result['ok'] != true) {
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(content: Text(result['message']?.toString() ?? 'Request failed.')),
        );
        return;
      }
      await Navigator.of(context).push(
        MaterialPageRoute(
          builder: (_) => QrScreen(
            user: widget.user,
            action: action,
            token: result['qr'] as String,
            expiresAt: DateTime.parse(result['expiresAt'] as String),
          ),
        ),
      );
    } catch (error) {
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(content: Text('Could not request QR: $error')),
        );
      }
    } finally {
      if (mounted) setState(() => _busy = false);
    }
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('Smart Parking'),
        actions: [
          IconButton(
            tooltip: 'Log out',
            onPressed: _busy ? null : ParkingService.signOut,
            icon: const Icon(Icons.logout),
          ),
        ],
      ),
      body: StreamBuilder<DocumentSnapshot<Map<String, dynamic>>>(
        stream: ParkingService.watchEmployee(widget.user.uid),
        builder: (context, snapshot) {
          if (snapshot.connectionState == ConnectionState.waiting) {
            return const Center(child: CircularProgressIndicator());
          }
          if (snapshot.hasError) {
            return Center(child: Text('Could not load employee profile: ${snapshot.error}'));
          }
          if (!snapshot.hasData || !snapshot.data!.exists) {
            return const Center(child: Text('Employee profile not found. Contact the project team.'));
          }

          final profile = EmployeeProfile.fromMap(snapshot.data!.data()!);
          final isActive = profile.status == 'active';
          return Center(
            child: SingleChildScrollView(
              padding: const EdgeInsets.all(22),
              child: ConstrainedBox(
                constraints: const BoxConstraints(maxWidth: 520),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  children: [
                    Card(
                      child: Padding(
                        padding: const EdgeInsets.all(22),
                        child: Column(
                          crossAxisAlignment: CrossAxisAlignment.start,
                          children: [
                            Text('Welcome, ${profile.name}', style: Theme.of(context).textTheme.headlineSmall),
                            const SizedBox(height: 8),
                            Text('Employee ID: ${profile.employeeId}'),
                            Text('Vehicle: ${profile.vehicleNumber}'),
                            const SizedBox(height: 16),
                            Row(
                              children: [
                                Icon(isActive ? Icons.local_parking : Icons.check_circle_outline,
                                    color: isActive ? Colors.orange.shade800 : Colors.green.shade700),
                                const SizedBox(width: 8),
                                Text(isActive ? 'Parking active' : 'No active parking',
                                    style: const TextStyle(fontWeight: FontWeight.w700)),
                              ],
                            ),
                            if (isActive && profile.slotId != null) ...[
                              const SizedBox(height: 10),
                              Text('Your slot: ${profile.slotId}',
                                  style: Theme.of(context).textTheme.titleLarge),
                              const SizedBox(height: 6),
                              Text('Park only in slot ${profile.slotId}. Parking elsewhere may result in a fine.'),
                            ],
                          ],
                        ),
                      ),
                    ),
                    const SizedBox(height: 18),
                    FilledButton.icon(
                      onPressed: _busy || isActive ? null : () => _requestQr('entry'),
                      icon: const Icon(Icons.login),
                      label: const Text('Request entry QR'),
                    ),
                    const SizedBox(height: 12),
                    OutlinedButton.icon(
                      onPressed: _busy || !isActive ? null : () => _requestQr('exit'),
                      icon: const Icon(Icons.logout),
                      label: const Text('Request exit QR'),
                    ),
                    if (_busy) ...[
                      const SizedBox(height: 18),
                      const Center(child: CircularProgressIndicator()),
                    ],
                    const SizedBox(height: 18),
                    const Text(
                      'Entry is enabled only when you have no active parking. Exit is enabled only when a slot is assigned.',
                      textAlign: TextAlign.center,
                      style: TextStyle(color: Colors.blueGrey, fontSize: 12),
                    ),
                  ],
                ),
              ),
            ),
          );
        },
      ),
    );
  }
}
