import 'package:cloud_firestore/cloud_firestore.dart';
import 'package:firebase_core/firebase_core.dart';
import 'package:firebase_auth/firebase_auth.dart';
import 'package:flutter/material.dart';

class RegisterScreen extends StatefulWidget {
  const RegisterScreen({super.key});

  @override
  State<RegisterScreen> createState() => _RegisterScreenState();
}

class _RegisterScreenState extends State<RegisterScreen> {
  final _formKey = GlobalKey<FormState>();
  final _employeeId = TextEditingController();
  final _name = TextEditingController();
  final _vehicle = TextEditingController();
  final _email = TextEditingController();
  final _password = TextEditingController();
  bool _busy = false;
  String? _error;

  @override
  void dispose() {
    _employeeId.dispose();
    _name.dispose();
    _vehicle.dispose();
    _email.dispose();
    _password.dispose();
    super.dispose();
  }



Future<void> _register() async {
  if (!_formKey.currentState!.validate()) return;

  setState(() {
    _busy = true;
    _error = null;
  });

  User? newUser;

  try {
    final email = _email.text.trim().toLowerCase();

    // STEP 1: Create Firebase Authentication account.
    final credential = await FirebaseAuth.instance
        .createUserWithEmailAndPassword(
      email: email,
      password: _password.text,
    );

    newUser = credential.user;

    if (newUser == null) {
      throw Exception('Firebase Authentication returned no user.');
    }

    final uid = newUser.uid;

    // STEP 2: Create Firestore employee profile.
    final employeeRef = FirebaseFirestore.instance
        .collection('employees')
        .doc(uid);

    try {
      await employeeRef.set({
        'name': _name.text.trim(),
        'employeeId': _employeeId.text.trim(),
        'vehicleNumber': _vehicle.text.trim().toUpperCase(),
        'email': email,
        'status': 'none',
        'slotId': null,
      });

      // STEP 3: Verify Firestore write.
      final snapshot = await employeeRef.get();

      if (!snapshot.exists) {
        throw Exception('Employee profile verification failed.');
      }

    } catch (firestoreError) {
      debugPrint('FIRESTORE REGISTRATION ERROR: $firestoreError');

      // Roll back the newly created Auth account.
      try {
        await newUser.delete();
      } catch (rollbackError) {
        debugPrint('AUTH ROLLBACK ERROR: $rollbackError');
      }

      rethrow;
    }

    // STEP 4: Registration successful.
    if (!mounted) return;

    ScaffoldMessenger.of(context).showSnackBar(
      const SnackBar(
        content: Text('Employee registered successfully.'),
      ),
    );

    Navigator.of(context).pop();

  } on FirebaseAuthException catch (e) {
    debugPrint('AUTH ERROR CODE: ${e.code}');
    debugPrint('AUTH ERROR MESSAGE: ${e.message}');

    final messages = {
      'email-already-in-use':
          'This email is already registered. Use another email or log in.',
      'invalid-email':
          'Please enter a valid email address.',
      'weak-password':
          'Password is too weak. Use at least 6 characters.',
      'operation-not-allowed':
          'Email/password authentication is disabled in Firebase.',
      'network-request-failed':
          'Cannot connect to Firebase Authentication Emulator.',
    };

    if (mounted) {
      setState(() {
        _error = messages[e.code] ??
            'Authentication error (${e.code}): ${e.message}';
      });
    }

  } on FirebaseException catch (e) {
    debugPrint('FIREBASE ERROR CODE: ${e.code}');
    debugPrint('FIREBASE ERROR MESSAGE: ${e.message}');

    if (mounted) {
      setState(() {
        _error = 'Firebase error (${e.code}): ${e.message}';
      });
    }

  } catch (e, stackTrace) {
    debugPrint('REGISTRATION ERROR: $e');
    debugPrintStack(stackTrace: stackTrace);

    if (mounted) {
      setState(() {
        _error = 'Registration failed: $e';
      });
    }

  } finally {
    if (mounted) {
      setState(() {
        _busy = false;
      });
    }
  }
}


  String? _required(String? value) => value == null || value.trim().isEmpty ? 'This field is required.' : null;

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: const Text('Employee registration')),
      body: SafeArea(
        child: Center(
          child: SingleChildScrollView(
            padding: const EdgeInsets.all(24),
            child: ConstrainedBox(
              constraints: const BoxConstraints(maxWidth: 480),
              child: Form(
                key: _formKey,
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  children: [
                    TextFormField(controller: _employeeId, decoration: const InputDecoration(labelText: 'Employee ID'), validator: _required),
                    const SizedBox(height: 12),
                    TextFormField(controller: _name, decoration: const InputDecoration(labelText: 'Full name'), validator: _required),
                    const SizedBox(height: 12),
                    TextFormField(controller: _vehicle, decoration: const InputDecoration(labelText: 'Vehicle number'), validator: _required),
                    const SizedBox(height: 12),
                    TextFormField(controller: _email, keyboardType: TextInputType.emailAddress, decoration: const InputDecoration(labelText: 'Email'), validator: (value) => value == null || !value.contains('@') ? 'Enter a valid email.' : null),
                    const SizedBox(height: 12),
                    TextFormField(controller: _password, obscureText: true, decoration: const InputDecoration(labelText: 'Password'), validator: (value) => value == null || value.length < 6 ? 'Use at least 6 characters.' : null),
                    if (_error != null) ...[
                      const SizedBox(height: 12),
                      Text(_error!, style: TextStyle(color: Theme.of(context).colorScheme.error)),
                    ],
                    const SizedBox(height: 18),
                    FilledButton(onPressed: _busy ? null : _register, child: _busy ? const CircularProgressIndicator() : const Text('Create account')),
                  ],
                ),
              ),
            ),
          ),
        ),
      ),
    );
  }
}
