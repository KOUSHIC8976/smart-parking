import 'package:cloud_firestore/cloud_firestore.dart';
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
    setState(() { _busy = true; _error = null; });
    try {
      final credential = await FirebaseAuth.instance.createUserWithEmailAndPassword(
        email: _email.text.trim(),
        password: _password.text,
      );
      final user = credential.user;
      if (user == null) throw StateError('Firebase did not return a user.');

      await FirebaseFirestore.instance.collection('employees').doc(user.uid).set({
        'name': _name.text.trim(),
        'employeeId': _employeeId.text.trim(),
        'vehicleNumber': _vehicle.text.trim().toUpperCase(),
        'email': user.email,
        'status': 'none',
        'slotId': null,
      });
      if (mounted) Navigator.of(context).pop();
    } on FirebaseAuthException catch (error) {
      setState(() => _error = error.message ?? 'Registration failed.');
    } catch (error) {
      setState(() => _error = 'Could not save employee profile: $error');
    } finally {
      if (mounted) setState(() => _busy = false);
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
