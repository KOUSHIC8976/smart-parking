class EmployeeProfile {
  const EmployeeProfile({
    required this.name,
    required this.employeeId,
    required this.vehicleNumber,
    required this.email,
    required this.status,
    this.slotId,
  });

  final String name;
  final String employeeId;
  final String vehicleNumber;
  final String email;
  final String status;
  final String? slotId;

  factory EmployeeProfile.fromMap(Map<String, dynamic> data) {
    return EmployeeProfile(
      name: data['name'] as String? ?? '',
      employeeId: data['employeeId'] as String? ?? '',
      vehicleNumber: data['vehicleNumber'] as String? ?? '',
      email: data['email'] as String? ?? '',
      status: data['status'] as String? ?? 'none',
      slotId: data['slotId'] as String?,
    );
  }
}
