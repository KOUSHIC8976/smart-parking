import 'package:cloud_firestore/cloud_firestore.dart';
import 'package:firebase_auth/firebase_auth.dart';
import 'package:firebase_core/firebase_core.dart';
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

    User? createdUser;

    try {
      final email = _email.text.trim().toLowerCase();
      final password = _password.text;

      // 1. Create the local Firebase Authentication account.
      final credential = await FirebaseAuth.instance
          .createUserWithEmailAndPassword(
        email: email,
        password: password,
      );

      createdUser = credential.user;
      if (createdUser == null) {
        throw StateError('Firebase Authentication returned no user.');
      }

      // 2. Create the profile with the same UID as the Authentication user.
      final employeeRef = FirebaseFirestore.instance
          .collection('employees')
          .doc(createdUser.uid);

      try {
        await employeeRef.set({
          'name': _name.text.trim(),
          'employeeId': _employeeId.text.trim(),
          'vehicleNumber': _vehicle.text.trim().toUpperCase(),
          'email': createdUser.email,
          'status': 'none',
          'slotId': null,
        });

        // 3. Read the document back to verify profile creation.
        final profile = await employeeRef.get();
        if (!profile.exists) {
          throw StateError('The employee profile was not saved in Firestore.');
        }
      } catch (profileError) {
        debugPrint('EMPLOYEE PROFILE WRITE FAILED: $profileError');

        // Avoid leaving a newly-created Auth-only account behind. If deletion
        // fails, sign out so the app does not enter the dashboard without a
        // matching employee profile.
        try {
          await createdUser.delete();
        } catch (rollbackError) {
          debugPrint('AUTH ACCOUNT ROLLBACK FAILED: $rollbackError');
          try {
            await FirebaseAuth.instance.signOut();
          } catch (signOutError) {
            debugPrint('SIGN-OUT AFTER ROLLBACK FAILED: $signOutError');
          }
        }

        rethrow;
      }

      if (!mounted) return;

      ScaffoldMessenger.of(context).showSnackBar(
        const SnackBar(
          content: Text('Employee registered successfully.'),
        ),
      );

      // The new Firebase user is already signed in. Returning to the AuthGate
      // allows it to open the employee dashboard for this account.
      Navigator.of(context).pop();
    } on FirebaseAuthException catch (error) {
      debugPrint('AUTH REGISTRATION ERROR [${error.code}]: ${error.message}');

      const messages = <String, String>{
        'email-already-in-use':
            'This email is already registered. Log in or use another email.',
        'invalid-email': 'Enter a valid email address.',
        'weak-password': 'Use a stronger password (at least 6 characters).',
        'operation-not-allowed':
            'Email/password sign-in is not enabled in the Auth Emulator.',
        'network-request-failed':
            'Cannot reach the local Authentication Emulator on port 9099.',
      };

      if (mounted) {
        setState(() {
          _error = messages[error.code] ??
              'Authentication error (${error.code}): '
                  '${error.message ?? 'No additional details.'}';
        });
      }
    } on FirebaseException catch (error) {
      debugPrint('FIREBASE REGISTRATION ERROR '
          '[${error.plugin}/${error.code}]: ${error.message}');

      if (mounted) {
        setState(() {
          _error = 'Firebase ${error.plugin} error (${error.code}): '
              '${error.message ?? 'No additional details.'}';
        });
      }
    } catch (error, stackTrace) {
      debugPrint('REGISTRATION ERROR: $error');
      debugPrintStack(stackTrace: stackTrace);

      if (mounted) {
        setState(() {
          _error = 'Registration failed: $error';
        });
      }
    } finally {
      if (mounted) {
        setState(() => _busy = false);
      }
    }
  }

  String? _required(String? value) {
    if (value == null || value.trim().isEmpty) {
      return 'This field is required.';
    }
    return null;
  }

  String? _validateEmail(String? value) {
    final email = value?.trim() ?? '';
    if (email.isEmpty || !RegExp(r'^[^\s@]+@[^\s@]+\.[^\s@]+$').hasMatch(email)) {
      return 'Enter a valid email address.';
    }
    return null;
  }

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
                    TextFormField(
                      controller: _employeeId,
                      decoration: const InputDecoration(labelText: 'Employee ID'),
                      validator: _required,
                    ),
                    const SizedBox(height: 12),
                    TextFormField(
                      controller: _name,
                      textCapitalization: TextCapitalization.words,
                      decoration: const InputDecoration(labelText: 'Full name'),
                      validator: _required,
                    ),
                    const SizedBox(height: 12),
                    TextFormField(
                      controller: _vehicle,
                      textCapitalization: TextCapitalization.characters,
                      decoration: const InputDecoration(labelText: 'Vehicle number'),
                      validator: _required,
                    ),
                    const SizedBox(height: 12),
                    TextFormField(
                      controller: _email,
                      keyboardType: TextInputType.emailAddress,
                      autocorrect: false,
                      decoration: const InputDecoration(labelText: 'Email'),
                      validator: _validateEmail,
                    ),
                    const SizedBox(height: 12),
                    TextFormField(
                      controller: _password,
                      obscureText: true,
                      decoration: const InputDecoration(labelText: 'Password'),
                      validator: (value) => value == null || value.length < 6
                          ? 'Use at least 6 characters.'
                          : null,
                    ),
                    if (_error != null) ...[
                      const SizedBox(height: 12),
                      Text(
                        _error!,
                        style: TextStyle(
                          color: Theme.of(context).colorScheme.error,
                        ),
                      ),
                    ],
                    const SizedBox(height: 18),
                    FilledButton(
                      onPressed: _busy ? null : _register,
                      child: _busy
                          ? const SizedBox(
                              height: 20,
                              width: 20,
                              child: CircularProgressIndicator(strokeWidth: 2),
                            )
                          : const Text('Create account'),
                    ),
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
