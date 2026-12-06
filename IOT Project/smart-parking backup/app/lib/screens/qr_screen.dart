import 'dart:async';

import 'package:cloud_firestore/cloud_firestore.dart';
import 'package:firebase_auth/firebase_auth.dart';
import 'package:flutter/material.dart';
import 'package:qr_flutter/qr_flutter.dart';

import '../services/parking_service.dart';

class QrScreen extends StatefulWidget {
  const QrScreen({
    super.key,
    required this.user,
    required this.action,
    required this.token,
    required this.expiresAt,
  });

  final User user;
  final String action;
  final String token;
  final DateTime expiresAt;

  @override
  State<QrScreen> createState() => _QrScreenState();
}

class _QrScreenState extends State<QrScreen> {
  Timer? _timer;
  late DateTime _expiry;
  int _remainingSeconds = 0;
  bool _expired = false;
  bool _assigned = false;
  bool _goodbye = false;
  bool _renewing = false;
  String? _slotId;
  String? _renewError;

  @override
  void initState() {
    super.initState();
    _expiry = widget.expiresAt;
    _updateCountdown();
    _timer = Timer.periodic(const Duration(seconds: 1), (_) => _updateCountdown());
  }

  @override
  void dispose() {
    _timer?.cancel();
    super.dispose();
  }

  void _updateCountdown() {
    final seconds = _expiry.difference(DateTime.now()).inSeconds;
    if (!mounted) return;
    setState(() {
      _remainingSeconds = seconds > 0 ? seconds : 0;
      _expired = seconds <= 0;
    });
    if (seconds <= 0) _timer?.cancel();
  }

  Future<void> _renew() async {
    setState(() { _renewing = true; _renewError = null; });
    try {
      final result = widget.action == 'entry'
          ? await ParkingService.requestEntry()
          : await ParkingService.requestExit();
      if (result['ok'] != true) {
        setState(() => _renewError = result['message']?.toString() ?? 'Could not create a new QR.');
        return;
      }
      // Replace the route so the newly returned token is rendered with a new timer.
      if (!mounted) return;
      Navigator.of(context).pushReplacement(
        MaterialPageRoute(
          builder: (_) => QrScreen(
            user: widget.user,
            action: widget.action,
            token: result['qr'] as String,
            expiresAt: DateTime.parse(result['expiresAt'] as String),
          ),
        ),
      );
    } catch (error) {
      setState(() => _renewError = 'Could not create a new QR: $error');
    } finally {
      if (mounted) setState(() => _renewing = false);
    }
  }

  @override
  Widget build(BuildContext context) {
    final minutes = (_remainingSeconds ~/ 60).toString().padLeft(2, '0');
    final seconds = (_remainingSeconds % 60).toString().padLeft(2, '0');
    final title = widget.action == 'entry' ? 'Entry QR' : 'Exit QR';

    return Scaffold(
      appBar: AppBar(title: Text(title)),
      body: StreamBuilder<DocumentSnapshot<Map<String, dynamic>>>(
        stream: ParkingService.watchEmployee(widget.user.uid),
        builder: (context, snapshot) {
          if (snapshot.hasData && snapshot.data!.exists) {
            final profile = snapshot.data!.data()!;
            final status = profile['status'];
            if (widget.action == 'entry' && status == 'active' && profile['slotId'] is String) {
              _assigned = true;
              _slotId = profile['slotId'] as String;
            }
            if (widget.action == 'exit' && status == 'none') {
              _goodbye = true;
            }
          }

          return Center(
            child: SingleChildScrollView(
              padding: const EdgeInsets.all(22),
              child: ConstrainedBox(
                constraints: const BoxConstraints(maxWidth: 420),
                child: Card(
                  child: Padding(
                    padding: const EdgeInsets.all(22),
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      children: [
                        if (_assigned) ...[
                          const Icon(Icons.check_circle, color: Colors.green, size: 54),
                          const SizedBox(height: 12),
                          Text('Your slot: $_slotId', textAlign: TextAlign.center,
                              style: Theme.of(context).textTheme.headlineSmall),
                          const SizedBox(height: 10),
                          Text('Park only in slot $_slotId. Parking elsewhere may result in a fine.', textAlign: TextAlign.center),
                        ] else if (_goodbye) ...[
                          const Icon(Icons.waving_hand, color: Colors.green, size: 54),
                          const SizedBox(height: 12),
                          Text('Goodbye', textAlign: TextAlign.center,
                              style: Theme.of(context).textTheme.headlineSmall),
                          const Text('Your parking session has ended.', textAlign: TextAlign.center),
                        ] else ...[
                          Text('Show this QR code at the ${widget.action} gate.', textAlign: TextAlign.center),
                          const SizedBox(height: 18),
                          Center(
                            child: Opacity(
                              opacity: _expired ? 0.22 : 1,
                              child: QrImageView(
                                data: widget.token,
                                version: QrVersions.auto,
                                size: 250,
                                errorCorrectionLevel: QrErrorCorrectLevel.L,
                                backgroundColor: Colors.white,
                              ),
                            ),
                          ),
                          const SizedBox(height: 14),
                          Text(_expired ? 'QR expired' : 'QR expires in $minutes:$seconds',
                              textAlign: TextAlign.center,
                              style: Theme.of(context).textTheme.titleLarge),
                          const SizedBox(height: 12),
                          if (widget.action == 'entry')
                            const Text('Park only in your allotted slot. Parking elsewhere may result in a fine.', textAlign: TextAlign.center),
                          if (_expired) ...[
                            const SizedBox(height: 16),
                            FilledButton(onPressed: _renewing ? null : _renew,
                                child: _renewing ? const CircularProgressIndicator() : const Text('Get a new QR')),
                          ],
                          if (_renewError != null) ...[
                            const SizedBox(height: 10),
                            Text(_renewError!, style: TextStyle(color: Theme.of(context).colorScheme.error), textAlign: TextAlign.center),
                          ],
                        ],
                        const SizedBox(height: 22),
                        OutlinedButton(
                          onPressed: () => Navigator.of(context).pop(),
                          child: const Text('Back to home'),
                        ),
                      ],
                    ),
                  ),
                ),
              ),
            ),
          );
        },
      ),
    );
  }
}
