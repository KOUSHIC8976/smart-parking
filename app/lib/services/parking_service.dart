import 'package:cloud_firestore/cloud_firestore.dart';
import 'package:cloud_functions/cloud_functions.dart';
import 'package:firebase_auth/firebase_auth.dart';

class ParkingService {
  ParkingService._();

  static final FirebaseAuth _auth = FirebaseAuth.instance;
  static final FirebaseFirestore _firestore = FirebaseFirestore.instance;
  static final FirebaseFunctions _functions =
      FirebaseFunctions.instanceFor(region: 'asia-south1');

  static Stream<DocumentSnapshot<Map<String, dynamic>>> watchEmployee(String uid) {
    return _firestore.collection('employees').doc(uid).snapshots();
  }

  static Future<Map<String, dynamic>> requestEntry() async {
    return _callTokenFunction('requestEntry');
  }

  static Future<Map<String, dynamic>> requestExit() async {
    return _callTokenFunction('requestExit');
  }

  static Future<Map<String, dynamic>> _callTokenFunction(String name) async {
    final callable = _functions.httpsCallable(name);
    final result = await callable.call();
    final data = Map<String, dynamic>.from(result.data as Map);
    return data;
  }

  static Future<void> signOut() => _auth.signOut();
}
