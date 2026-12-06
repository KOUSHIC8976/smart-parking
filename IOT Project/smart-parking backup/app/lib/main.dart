import 'package:cloud_firestore/cloud_firestore.dart';
import 'package:cloud_functions/cloud_functions.dart';
import 'package:firebase_auth/firebase_auth.dart';
import 'package:firebase_core/firebase_core.dart';
import 'package:flutter/material.dart';

import 'config/emulator_config.dart';
import 'firebase_options.dart';
import 'screens/auth_gate.dart';

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();

  await Firebase.initializeApp(
    options: DefaultFirebaseOptions.currentPlatform,
  );

  // Always use local emulators for this project. This is configured before
  // runApp(), so no screen/service can make an accidental production request.
  final host = EmulatorConfig.host;
  await FirebaseAuth.instance.useAuthEmulator(
    host,
    EmulatorConfig.authPort,
  );
  FirebaseFirestore.instance.useFirestoreEmulator(
    host,
    EmulatorConfig.firestorePort,
  );
  FirebaseFunctions.instanceFor(region: 'asia-south1').useFunctionsEmulator(
    host,
    EmulatorConfig.functionsPort,
  );

  debugPrint('Smart Parking local Firebase emulators enabled:');
  debugPrint('  Auth:      http://$host:${EmulatorConfig.authPort}');
  debugPrint('  Firestore: $host:${EmulatorConfig.firestorePort}');
  debugPrint('  Functions: $host:${EmulatorConfig.functionsPort}');

  runApp(const SmartParkingEmployeeApp());
}

class SmartParkingEmployeeApp extends StatelessWidget {
  const SmartParkingEmployeeApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'Smart Parking Employee',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        colorScheme: ColorScheme.fromSeed(seedColor: const Color(0xFF1769AA)),
        scaffoldBackgroundColor: const Color(0xFFF0F4F8),
        useMaterial3: true,
        inputDecorationTheme: const InputDecorationTheme(
          border: OutlineInputBorder(),
        ),
      ),
      home: const AuthGate(),
    );
  }
}
